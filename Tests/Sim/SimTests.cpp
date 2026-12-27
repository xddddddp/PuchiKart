#include "../../Source/PuchiKart/Sim/Race.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>

namespace {
using namespace pk;
constexpr double dt = 1.0/120;

void Require(bool condition, const char* reason) {
    if (condition) return;
    std::fprintf(stderr, "FAIL: %s\n", reason);
    std::exit(1);
}
bool Near(double a, double b, double epsilon = 1e-6) { return std::abs(a-b) < epsilon; }
bool Has(const Race& race, Cue cue, int id = 0) {
    for (const Event& event : race.events) if (event.car == id && event.cue == cue) return true;
    return false;
}
void StepFor(Race& race, double seconds, const Input& input = {}) {
    const int steps = static_cast<int>(std::round(seconds * 120));
    for (int k = 0; k < steps; ++k) race.Step(dt, input);
}
std::array<Build,Drivers> Fleet() {
    std::array<Build,Drivers> result{};
    for (int i = 1; i < Drivers; ++i) {
        result[i].bike = i % 2 == 1;
        result[i].acceleration = 4 + (i % 3);
        result[i].speed = 4 + (i % 4);
        result[i].grip = 3 + (i % 5);
        result[i].weight = 3 + (i % 6);
    }
    return result;
}
// Synthetic wide track, minimal curvature and no pickups for unit tests.
Race Fixture() {
    Race race;
    for (int i = 0; i < 1024; ++i) {
        const double theta = i * 6.283185307179586 / 1024;
        race.AddPoint(std::sin(theta) * 350, -std::cos(theta) * 350, 0, 10.0);
    }
    Require(race.Start(Fleet(), 17), "start");
    const auto before = race.cars[0].distance;
    StepFor(race, 3);
    Require(Has(race,Cue::Go) && Near(race.cars[0].distance, before), "countdown holds grid");
    for (int i = 0; i < Drivers; ++i) {
        race.cars[i].distance = 400 - i * 50.0;
        race.cars[i].lateral = 0;
    }
    return race;
}
void Routes() {
    Race race;
    Require(!race.LoadCsv("0,10,20,5\n1,2,bad,4"), "reject broken row");
    Require(!race.Start(Fleet(), 0), "reject empty track");
    const char* path = "0,0,0,5\r\n100,0,0,5\r\n100,100,0,5\n0,100,0,5\n0,0,0,5\n";
    Require(!race.LoadCsv(path, "pad,1.2,0"), "reject invalid pickup");
    Require(race.LoadCsv(path, "box,0.1,0.5\npad,0.8,-0.2\ncoin,0.6,0"), "valid CSV");
    Require(race.Start(Fleet(), 1) && Near(race.length, 400), "closed course, repeated endpoint");
    Require(Near(race.Sample(-23).y, race.Sample(377).y), "negative wrap");
    Require(Near(race.Sample(0).x, race.Sample(1200).x), "multi lap wrap");
    Require(Near(race.pickups[0].distance,40) && Near(race.pickups[0].lateral,2.5), "pickup units");
    Require(race.Start(Fleet(), 2) && Near(race.pickups[0].distance,40), "restart positions");
}
void Gears() {
    Race race = Fixture();
    Input gas;
    gas.throttle = 1;
    Input up = gas;
    up.shiftUp = true;
    race.Step(dt, up);
    Require(Has(race, Cue::Error) && race.cars[0].gear == 1, "premature upshift");
    const double limits[] = {45,80,120,160};
    Car& c = race.cars[0];
    for (int i = 0; i < 4; ++i) {
        StepFor(race, 4, gas);
        Require(Near(c.speed*3.6,limits[i],0.05), "nominal gear speed cap");
        if (i == 3) break;
        Require(c.recommended == i+2, "recommended gear");
        race.Step(dt*0.4,up);
        race.Step(dt*0.6,gas);
        Require(c.gear == i+2 && Has(race,Cue::Shift), "input edge carried to tick");
    }
    Input down;
    down.shiftDown = true;
    race.Step(dt,down);
    Require(Has(race,Cue::Error) && c.gear == 4, "overrev guard");
    Input brake;
    brake.brake = 1;
    StepFor(race,0.9,brake);
    race.Step(dt,down);
    Require(c.gear == 3 && Has(race,Cue::Shift), "manual downshift");
    race.ResetCar(0);
    Require(c.speed == 0 && c.lateral == 0 && c.gear == 1, "recover car");
    race.autoShift = true;
    StepFor(race, 9,gas);
    Require(c.gear == 4, "automatic gears");
}
void DriftAndWalls() {
    Race race = Fixture();
    Car& c = race.cars[0];
    c.speed = 22;
    c.gear = 3;
    Input in;
    in.throttle = 0.5;
    in.steer = 0.72;
    in.drift = true;
    c.lateral = -6;
    StepFor(race,.1,in);
    Require(c.kick>.15 && c.yaw > c.slip + .35, "positive drift kick");
    StepFor(race,1.25,in);
    Require(c.drifting && c.driftCharge >= 1.0 && c.yaw > c.slip + 0.15, "drift separates yaw and slip");
    race.Step(dt,{});
    Require(!c.drifting && c.boost > 0 && Has(race,Cue::Boost), "mini turbo release");
    in.drift = false;
    in.throttle = 1;
    in.steer = 1;
    StepFor(race, 4,in);
    Require(c.lateral <= 9.18 + 1e-6 && c.speed > 1, "outer guard");
    race.cars[1].distance = c.distance;
    race.cars[1].lateral = c.lateral;
    race.Step(dt,in);
    Require(c.lateral <= 9.18 + 1e-6, "collision cannot push kart outside");
}
void ShiftSpam() {
    for (int gear : {1,3,4}) {
        Race race = Fixture();
        Car& c = race.cars[0];
        c.gear=gear;
        c.speed=gear==1?11.0:(gear==3?32.5:42.0);
        const double start=c.speed;
        Input gas;
        gas.throttle=1;
        Input edge=gas;
        int penalties=0;
        for (int k=0;k<4;++k) {
            edge.shiftUp=gear==4 || (gear==3 && k%2==0);
            edge.shiftDown=!edge.shiftUp;
            race.Step(dt,edge);
            if (Has(race,Cue::Penalty)) ++penalties;
            StepFor(race,.08,gas);
        }
        Require(c.penalty>.7 && c.speed<.96*start && penalties==1, "manual spam costs speed including at limits");
        StepFor(race,1.05,gas);
        Require(c.penalty<=0,"penalty expires");
    }
    Race race=Fixture();
    Car& c=race.cars[0];
    c.gear=4;
    c.speed=30.0;
    race.autoShift=true;
    for (int k=0;k<180;++k) {
        c.speed=29.0+1.2*std::sin(k*.1);
        race.Step(dt,{});
        Require(c.gear==4,"keep fourth for small speed variations");
    }
}
void ContactsAndProtection() {
    Race race=Fixture();
    Car& a=race.cars[0];
    Car& b=race.cars[1];
    a.build.weight=9; b.build.weight=2;
    b.distance=a.distance;
    b.lateral=1.0;
    const double initial=b.lateral;
    race.Step(dt,{});
    Require(Has(race,Cue::Contact) && a.impact>0 && b.impact>0,"contact cue");
    Require(b.lateral-initial > -a.lateral && b.lateral-a.lateral > .5*(a.build.width+b.build.width),"lighter kart displaced more");
    const auto hit=std::find_if(race.events.begin(),race.events.end(),[](const Event& e){return e.cue==Cue::Contact;});
    Require(hit!=race.events.end() && hit->other==1,"contact pair");
    // Keep bumpers touching, even after the per-pair debounce period.
    for (int tick=0;tick<100;++tick) {
        a.lateral=0; b.lateral=1.10;
        b.distance=a.distance;
        race.Step(dt,{});
        Require(!Has(race,Cue::Contact),"continuous rubbing cannot retrigger contact");
    }
    b.lateral=3.5;
    race.Step(dt,{});
    b.lateral=1.0;
    race.Step(dt,{});
    Require(Has(race,Cue::Contact),"contact rearms after separation");
    race=Fixture();
    race.cars[1].distance=403;
    Input use;
    use.use=true;
    race.Give(0,Item::Escoba);
    race.Step(dt,use);
    Require(race.cars[0].cast==.40 && race.cars[0].confirm==.55 && race.cars[0].thrown==Item::Escoba,"sweep animations");
    Require(race.cars[1].impact==.4 && race.cars[1].invincible==1.2, "exact 1.2 second protection");
    StepFor(race,1.2-dt);
    Require(race.cars[1].invincible>0,"protection maintained");
    race.Step(dt,{});
    Require(race.cars[1].invincible==0,"protection expires");
}
void Reverse() {
    Race race = Fixture();
    race.autoShift = true;
    Car& c = race.cars[0];
    c.distance = race.length + 4;
    race.Step(dt,{});
    Require(c.lap == 2 && Has(race,Cue::Lap),"reach second lap");
    race.pickups = {
        {PickupKind::Coin, race.length - 1,0,0},
        {PickupKind::Box, race.length - 1,0,0},
        {PickupKind::Pad, race.length - 1,0,0}
    };
    Input brake;
    brake.brake=1;
    StepFor(race,0.2,brake);
    Require(!c.reverse,"short brake never engages reverse");
    StepFor(race,2.3,brake);
    Require(c.reverse && c.speed > 0 && c.speed <= 6 && c.distance < race.length, "reverse over finish line");
    Require(c.lap == 2 && !c.finished && c.coins==0 && c.item == Item::None && c.boost==0, "no reverse rewards");
    Input gas;
    gas.throttle=1;
    for (int tick = 0; tick < 240; ++tick) {
        race.Step(dt,gas);
        Require(!Has(race,Cue::Lap) && !Has(race,Cue::Finish), "no repeated crossing credit");
        Require(c.coins==0 && c.item == Item::None && c.boost==0, "no reward for re-driving same segment");
    }
    Require(!c.reverse && c.lap == 2 && c.distance > race.length + 7, "back to first gear");
    race.pickups = {{PickupKind::Coin,c.distance-race.length,c.lateral,0}};
    race.Step(dt,gas);
    Require(c.coins==1, "pickups resume after recovery");
    for (int i = 1; i < Drivers; ++i) Require(!race.cars[i].reverse,"bots never reverse");
}
void Objects() {
    Input use;
    use.use = true;
    for (Item item : {Item::Burrito, Item::CatBurger, Item::Pizza}) {
        Race race = Fixture();
        race.Give(0,item);
        race.Step(dt,use);
        const double expected = item == Item::Burrito ? 1.45 : (item == Item::Pizza ? 4.0 : 6.0);
        Require(Near(race.cars[0].boost, expected) && Has(race,Cue::Boost), "boost duration");
        Require((race.cars[0].shield > 0) == (item == Item::Pizza), "shield");
        StepFor(race,expected + dt);
        Require(race.cars[0].boost <= 0, "expired boost");
    }
    for (Item item : {Item::Gorra, Item::Gorro, Item::Pina, Item::Varita}) {
        Race race = Fixture();
        race.cars[1].distance = 412;
        race.cars[2].distance = 428;
        race.cars[1].coins = 8;
        if (item == Item::Gorro) race.cars[1].lateral = -4;
        race.Give(0,item);
        bool impact = false;
        for (int i = 0; i < 120 && !impact; ++i) {
            race.Step(dt,i == 0 ? use : Input{});
            if (item == Item::Varita) {
                impact = Has(race,Cue::Swap);
                if (impact) {
                    Require(race.cars[0].distance > race.cars[1].distance &&
                        race.cars[0].speed < 0.0001 && race.cars[1].speed > 0.1, "swap keeps speed");
                    Require(race.cars[0].partner==1 && race.cars[1].partner==0 &&
                        race.cars[0].swap>0 && race.cars[1].swap>0, "swap effects for both players");
                }
            } else {
                impact = Has(race,Cue::Hit,1);
                if (impact) {
                    Require(race.cars[1].coins == 5 && race.cars[1].invincible > 0, "coin loss and grace");
                    if (item == Item::Pina) Require(Has(race,Cue::Explosion), "immediate detonation");
                }
            }
        }
        Require(impact && race.cars[0].confirm>0, ItemName(item));
        bool identified=false;
        for (const Event& e:race.events) {
            if (e.cue==Cue::Hit && e.car==1 && e.other==0) identified=true;
            if (e.cue==Cue::Swap && e.car==0 && e.other==1) identified=true;
        }
        Require(identified,"attacker and victim identified");
    }
    {
        Race race = Fixture();
        race.Give(0,Item::Pina);
        Input rear = use;
        rear.back = true;
        race.Step(dt,rear);
        StepFor(race,1.3 - 2 * dt);
        Require(race.shots.size() == 1, "fuse armed");
        race.Step(dt,{});
        Require(race.shots.empty() && Has(race,Cue::Explosion), "rear fuse 1.3 s");
    }
    {
        Race race = Fixture();
        race.cars[1].distance = 420;
        race.cars[1].lateral = 7;
        race.Give(0,Item::Varita);
        race.Step(dt,use);
        StepFor(race,0.48);
        Require(race.shots.empty() && race.cars[0].distance < race.cars[1].distance, "wand must hit");
    }
    {
        Race race = Fixture();
        race.cars[1].distance = 408;
        race.cars[1].shield = 2;
        race.cars[1].coins = 7;
        race.Give(0,Item::Gorro);
        race.Step(dt,use);
        StepFor(race,0.55);
        Require(race.shots.empty() && race.cars[1].coins == 7 && !race.cars[1].stun,"shield blocks hit");
    }
    {
        Race race = Fixture();
        race.cars[1].distance = 397;
        race.Give(0,Item::Escoba);
        for (int i = 1; i <= 5; ++i) {
            race.Step(dt,use);
            Require(race.cars[0].uses == 5-i, "five sweeps");
            if (i == 1) Require(Has(race,Cue::Hit,1), "close hit");
            if (i == 2) Require(!Has(race,Cue::Hit,1), "grace suppresses second hit");
            StepFor(race,0.25);
        }
        Require(race.cars[0].item == Item::None, "slot emptied");
        race.cars[0].coins = 9;
        race.Give(0,Item::Pesos);
        race.Step(dt,use);
        Require(race.cars[0].coins == 10, "coin cap");
    }
}
void Fairness() {
    const Weights first = ItemWeights({1,2,8,8,0,Item::None});
    for (int idx : {1,2,4,5,7}) Require(first[idx] == 0,"leader restricted");
    const Weights late = ItemWeights({8,3,8,7,0,Item::None});
    const Weights distant = ItemWeights({8,2,8,7,0,Item::None});
    const Weights pack = ItemWeights({8,2,8,0.3,0,Item::None});
    const Weights sandbag = ItemWeights({8,2,8,7,1,Item::None});
    const Weights recent = ItemWeights({8,2,2,7,0,Item::None});
    for (int idx : {2,4,7}) {
        Require(distant[idx] > late[idx] && late[idx] > 0, "recovery tapers on final lap");
        Require(!pack[idx] && !sandbag[idx] && !recent[idx], "anti-bagging and gap rules");
    }
    Race race = Fixture();
    race.pickups.push_back({PickupKind::Box,400,0,0});
    race.pickups.push_back({PickupKind::Coin,400,0,0});
    race.pickups.push_back({PickupKind::Pad,400,0,0});
    race.Step(dt,{});
    Require(race.cars[0].item != Item::None && race.cars[0].coins == 1 && race.cars[0].boost > 0,"pickups");
    Require(Has(race,Cue::Pickup) && Has(race,Cue::Coin) && Has(race,Cue::Boost), "events");
    race.Step(dt,{});
    Require(!Has(race,Cue::Boost) && !Has(race,Cue::Pickup), "no overlapping reroll");
    race.pickups.back().lateral = 2;
    race.cars[1].distance = race.length + 1;
    StepFor(race,0.1);
    Require(race.pickups.back().lateral == 2, "occupied pad remains in place");
    race.cars[0].distance += 30;
    race.cars[2].distance -= 100;
    StepFor(race,0.1);
    Require(race.pickups.back().lateral == -2, "clear pad changes lane on leader lap");
    Race idle = Fixture();
    StepFor(idle,5.0);
    Require(idle.DrawState(0).stalling > 0.9,"slow play accumulates penalty after grace period");
    Race moving = Fixture();
    Input throttle;
    throttle.throttle = 1;
    StepFor(moving,5.0,throttle);
    Require(moving.DrawState(0).stalling == 0,"normal play no penalty");
    // Extra AI decisions cannot alter the independent draw sequence.
    Race a = Fixture(), b = Fixture();
    // Isolate random draws from physical bumps by passing cars.
    for(int i=1;i<Drivers;++i) a.cars[i].finished=b.cars[i].finished=true;
    for (int trial = 0; trial < 32; ++trial) {
        b.Give(0,Item::Escoba);
        b.Give(0,Item::None);
        for (Race* simulation : {&a,&b}) {
            simulation->Give(0,Item::None);
            simulation->pickups = {{PickupKind::Box, simulation->cars[0].distance,0,0}};
            simulation->Step(dt,{});
            Require(Has(*simulation,Cue::Pickup),"fresh pickup");
            StepFor(*simulation,0.9);
        }
        Require(a.cars[0].item == b.cars[0].item, "independent draw streams");
    }
}
std::string ReadFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}
struct Summary {
    double duration;
    int place, boxes, hits, pads, shifts, sides;
};
bool Overlap(const Race& r, const Car& a,const Car& b) {
    if (a.finished || b.finished || std::abs(std::remainder(a.distance-b.distance,r.length))>8.0) return false;
    const Pose pa=r.Sample(a.distance,a.lateral),pb=r.Sample(b.distance,b.lateral);
    const double ha=pa.yaw+a.yaw,hb=pb.yaw+b.yaw;
    for (double angle : {ha,hb,ha+1.5707963268,hb+1.5707963268}) {
        const double gap=std::abs((pa.x-pb.x)*std::cos(angle)+(pa.y-pb.y)*std::sin(angle));
        const double ra=std::abs(std::cos(ha-angle))*a.build.length+std::abs(std::sin(ha-angle))*a.build.width;
        const double rb=std::abs(std::cos(hb-angle))*b.build.length+std::abs(std::sin(hb-angle))*b.build.width;
        if (gap>=.5*(ra+rb)) return false;
    }
    return true;
}
void ReferenceLap(const std::string& folder) {
    const std::string base=folder+"/Chavoltepec";
    const Build list[] = {
        {false,8,6,5,7,5,7,2.226,1.282}, {false,6,8,7,6,6,6,2.352,1.24},
        {false,5,9,6,5,7,7,2.478,1.3}, {true,9,7,3,6,4,9,2.1,1.041},
        {false,7,5,8,8,8,4,2.184,1.091}
    };
    const int bias[] = {0,5,3,1,4,2,4,2,1,5,3,0,3};
    std::array<Build,Drivers> grid{};
    for(int i=0;i<Drivers;++i) {
        Build& b=grid[i];
        b=list[(2*i)%5];
        double* stats[]={&b.acceleration,&b.speed,&b.weight,&b.grip,&b.invincibility,&b.miniTurbo};
        ++*stats[bias[(5*i)%13]];
    }
    Race r;
    r.autopilot=true;
    Require(r.LoadCsv(ReadFile(base+".csv").c_str(),ReadFile(base+"_items.csv").c_str()) && r.Start(grid,29),"seed 29 grid");
    int overlaps=0,shifts=0,topShifts=0,contacts=0,hits=0,drifts=0,swaps=0;
    const Car& c=r.cars[0];
    for(int k=0;k<9000 && c.lap==1;++k) {
        const int before=c.gear;
        r.Step(dt,{});
        if (before!=c.gear) {
            ++shifts;
            if (before+c.gear==7) ++topShifts;
        }
        for (const auto& e:r.events) {
            if (e.cue==Cue::Contact && (e.car==0||e.other==0)) ++contacts;
            if (e.cue==Cue::Hit && (e.car==0||e.other==0)) ++hits;
            if (e.cue==Cue::Drift && e.car==0) ++drifts;
            if (e.cue==Cue::Swap) ++swaps;
        }
        for (int i=0;i<Drivers;++i) for (int j=i+1;j<Drivers;++j)
            if (Overlap(r,r.cars[i],r.cars[j])) ++overlaps;
    }
    std::printf("Seed 29: lap %.3f, P%d, shifts %d, 3-4 %d, contacts %d, hit interactions %d, drifts %d, swaps in race %d, overlaps %d\n",
        r.time,c.place,shifts,topShifts,contacts,hits,drifts,swaps,overlaps);
    Require(c.lap==2 && overlaps==0,"reference lap free of overlapping footprints");
}
Summary Run(const std::string& routes, const std::string& pickups, int fps, unsigned seed) {
    Race race;
    race.autopilot = true;
    Require(race.LoadCsv(routes.c_str(),pickups.c_str()) && race.Start(Fleet(),seed), "load test data");
    Summary out{};
    std::array<double,Drivers> lastDistance{};
    const int n = fps * static_cast<int>(30 + race.length * 3.0 / 9.0);
    for (int frame = 0; frame < n && !race.done; ++frame) {
        race.Step(1.0/fps,{});
        unsigned positions = 0;
        for (const Car& c : race.cars) {
            if (frame % (fps * 6) == 0) {
                const auto slot = static_cast<std::size_t>(&c - race.cars.data());
                if (frame >= fps * 12 && !c.finished) Require(c.distance > lastDistance[slot] + 5.0,"AI stuck");
                lastDistance[slot] = c.distance;
            }
            const Pose p = race.Sample(c.distance,c.lateral);
            Require(std::isfinite(p.x+p.y+p.z+c.speed+c.slip+c.distance+c.lateral), "finite simulation");
            Require(std::abs(c.lateral) + (c.build.bike?0.53:0.82) <= p.halfWidth + 1e-5, "inside corridor");
            Require(c.speed >= 0 && c.speed < 70 && c.gear>=1 && c.gear<=4, "speed range");
            Require(c.place>=1 && c.place<=8 && c.lap>=1 && c.lap<=3, "rank/lap range");
            Require(c.coins>=0 && c.coins<=10, "coin range");
            positions |= 1u << c.place;
            if (std::abs(c.lateral) + (c.build.bike?0.53:0.82) > p.halfWidth - 0.05) ++out.sides;
        }
        Require(positions == 510, "unique order");
        for (int i=0;i<Drivers;++i) for (int j=i+1;j<Drivers;++j)
            Require(!Overlap(race,race.cars[i],race.cars[j]),"active vehicle footprints overlap");
        for (const Event& e : race.events) {
            if (e.cue == Cue::Pickup) ++out.boxes;
            if (e.cue == Cue::Hit) ++out.hits;
            if (e.cue == Cue::Boost && e.item == Item::None) ++out.pads;
            if (e.cue == Cue::Shift) ++out.shifts;
        }
    }
    Require(race.done && race.cars[0].finished && race.cars[0].lap == 3, "finish after three laps");
    for (const Car& c : race.cars) Require(c.distance > 2.0*race.length, "no stranded opponents");
    out.duration = race.time;
    out.place = race.cars[0].place;
    return out;
}
} // namespace

int main(int argc, char** argv) {
    Routes();
    Gears();
    ShiftSpam();
    ContactsAndProtection();
    DriftAndWalls();
    Reverse();
    Objects();
    Fairness();
    std::puts("PASS: routes, gears, spam penalty, reverse, drift, walls, contacts, 9 items, protection, fairness, pickup gates.");
    if (argc > 1) {
        ReferenceLap(argv[1]);
        for (const char* map : {"Castle","Chavoltepec","Canyon","Rocky","Galaxy"}) {
            const std::string base = std::string(argv[1]) + "/" + map;
            const std::string route = ReadFile(base + ".csv");
            const std::string objects = ReadFile(base + "_items.csv");
            Require(!route.empty(), "missing track");
            Require(!objects.empty(), "missing pickups");
            const Summary low = Run(route,objects,30,202701);
            const Summary high = Run(route,objects,144,202701);
            Require(Near(low.duration,high.duration) && low.place==high.place &&
                low.boxes==high.boxes && low.hits==high.hits && low.shifts==high.shifts,
                "fixed step consistent across 30 and 144 fps");
            std::printf("PASS %-12s %.3fs, P%d, boxes %d, hits %d, pad/drift %d, shifts %d, edge samples %d\n",
                map,low.duration,low.place,low.boxes,low.hits,low.pads,low.shifts,low.sides);
            if (argc > 2) {
                const int repeats = std::clamp(std::atoi(argv[2]), 0, 100);
                for (int k = 0; k < repeats; ++k) {
                    Run(route,objects,60, static_cast<unsigned>(k));
                }
                std::printf("PASS %-12s %d extra seeds at 60 fps\n",map,repeats);
            }
        }
    }
    return 0;
}
