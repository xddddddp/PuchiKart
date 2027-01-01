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
constexpr double scale = 69.0/84.0;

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
Race Fixture(double radius=350.) {
    Race race;
    for (int i = 0; i < 1024; ++i) {
        const double theta = i * 6.283185307179586 / 1024;
        race.AddPoint(std::sin(theta) * radius, -std::cos(theta) * radius, 0, 10.0);
    }
    Require(race.Start(Fleet(), 17), "start");
    const auto before = race.cars[0].distance;
    // Start unit fixtures with no launch assistance, then release the bots.
    for (int k=0;k<360;++k) race.StepPlayers(dt,{},255);
    Require(Has(race,Cue::Go) && Near(race.cars[0].distance, before), "countdown holds grid");
    for (int i = 0; i < Drivers; ++i) {
        race.cars[i].distance = 400 - i * 50.0;
        race.cars[i].lateral = 0;
    }
    return race;
}
void Launch() {
    Race r=Fixture();
    Require(r.Start(Fleet(),10),"launch grid");
    std::array<Input,Drivers> in{};
    for (int tick=0;tick<360;++tick) {
        in[0].throttle=1.;                                // 3
        in[1].throttle=tick>=192?1.:0.;                  // 1.400 s remaining
        in[2].throttle=tick>=239?1.:0.;                  // 1.008 s remaining
        in[3].throttle=tick>=240?1.:0.;                  // 1.000 s remaining
        in[4].throttle=tick>=191?1.:0.;                  // 1.408 s remaining
        in[5].throttle=tick>=210 && tick<=270?1.:0.;     // released before go
        in[6].throttle=tick==10 || tick>=212?1.:0.;      // early pump
        in[7].throttle=.23;                              // trigger play
        r.StepPlayers(dt,in,255);
        if (tick<359) Require(r.events.empty(),"no start sound during 3 2 1");
    }
    Require(Has(r,Cue::Go) && r.countdown==0,"go once");
    for(int i=0;i<Drivers;++i) {
        const bool early=i==0||i==4||i==6;
        const bool perfect=i==1||i==2;
        Require(Has(r,Cue::StartStall,i)==early && Has(r,Cue::StartBoost,i)==perfect,"timed launches");
        Require(!Has(r,Cue::Hit,i) && !Has(r,Cue::Error,i) && !Has(r,Cue::Contact,i),"no impact or error sound for launch");
        Require((r.cars[i].stall>0)==early && (r.cars[i].startBoost>0)==perfect,"timing state");
        r.cars[i].distance=i*60.+100.;
    }
    for(int i=0;i<50;++i) r.StepPlayers(dt,in,255);
    Require(r.cars[0].speed==0 && r.cars[1].speed>r.cars[3].speed+5. && r.cars[3].speed>0,"start consequences");
    for(int i=0;i<75;++i) r.StepPlayers(dt,in,255);
    Require(!r.cars[0].stall && !r.cars[1].startBoost && r.cars[0].speed>0,"stall ends");
}
void Multiplayer() {
    Race r=Fixture();
    r.autopilot=true; // ignored by explicit StepPlayers masks
    std::array<Input,Drivers> in{};
    constexpr unsigned humans=(1u<<3)|(1u<<7);
    in[3].throttle=1; in[3].assisted=true;
    in[7].brake=1;
    for (int k=0;k<175;++k) r.StepPlayers(dt,in,humans);
    Require(r.cars[3].speed>12 && r.cars[3].gear>=2 && r.cars[0].speed>0 &&
        r.cars[7].reverse && r.cars[7].speed>0,"humans in nonzero slots and bot in slot zero");
    in[7]={}; in[7].recover=true;
    r.StepPlayers(dt*.4,in,humans);
    in[7].recover=false;
    r.StepPlayers(dt*.6,in,humans);
    Require(!r.cars[7].reverse && r.cars[7].invincible>1.39 && r.cars[3].invincible==0,
        "recovery edge delivered to correct driver");
    for(int k=0;k<10;++k) r.StepPlayers(dt,{},1u<<3);
    Require(r.cars[7].speed>0,"AI resumes disconnected driver");
    // The same timeline in 60 Hz packets and two 120 Hz steps. Check edges
    // and every race event, not only the final positions.
    for (int n=1;n<=Drivers;++n) {
        unsigned mask=255u<<(Drivers-n);
        Race server=Fixture(), peer=server;
        server.pickups=peer.pickups={{PickupKind::Box,50,0,0},{PickupKind::Coin,150,0,0}};
        for(int j=0;j<Drivers;++j) {
            server.Give(j,Item::Pina); peer.Give(j,Item::Pina);
        }
        for(int frame=0;frame<720;++frame) {
            std::array<Input,Drivers> moves{};
            for(int j=0;j<Drivers;++j) {
                Input& inSlot=moves[j];
                inSlot.throttle=1.; inSlot.assisted=(j%2==1);
                inSlot.steer=.3*std::sin(.04*frame+j);
                inSlot.shiftUp=frame==130||frame==245||frame==351;
                inSlot.drift=frame>=275&&frame<330;
                inSlot.use=frame==113; inSlot.back=(j%2==0);
                inSlot.recover=frame==487 && j==7;
            }
            if (frame==480 && n>=2) mask&=~(1u<<6);
            server.StepPlayers(dt*2,moves,mask);
            peer.StepPlayers(dt,moves,mask);
            auto events=peer.events;
            for(Input& x:moves) x.use=x.recover=x.shiftUp=false;
            peer.StepPlayers(dt,moves,mask);
            events.insert(events.end(),peer.events.begin(),peer.events.end());
            Require(events.size()==server.events.size(),"same event count");
            for(std::size_t k=0;k<events.size();++k) {
                const Event& a=server.events[k]; const Event& b=events[k];
                Require(a.cue==b.cue && a.item==b.item && a.car==b.car && a.other==b.other &&
                    a.distance==b.distance && a.lateral==b.lateral,"same event stream");
            }
            for(int j=0;j<Drivers;++j) {
                const Car& a=server.cars[j]; const Car& b=peer.cars[j];
                Require(a.distance==b.distance && a.lateral==b.lateral && a.yaw==b.yaw && a.speed==b.speed
                    && a.place==b.place && a.gear==b.gear && a.coins==b.coins && a.item==b.item &&
                    a.reserve==b.reserve && a.roulette==b.roulette,"same 60 Hz and 120 Hz state");
            }
        }
    }
}
void FinishDance() {
    Race r=Fixture();
    constexpr unsigned mask=(1u<<2)|(1u<<6);
    Car& first=r.cars[6]; Car& second=r.cars[2];
    first.distance=r.length*3-.02; first.speed=26;
    r.StepPlayers(dt,{},mask);
    Require(first.finished && !r.done && Has(r,Cue::Finish,6) && !first.dismounted,"first human crosses");
    const double stamp=first.finishTime, crossing=first.distance;
    for(int k=0;k<51;++k) r.StepPlayers(dt,{},mask);
    Require(first.drifting && first.driftCharge>=1. && std::abs(first.yaw)>.6,"finish slide");
    for(int k=51;k<101;++k) r.StepPlayers(dt,{},mask);
    Require(!first.dismounted && first.distance>crossing+10 && first.finishTime==stamp && first.place==1,"stop in under one second");
    r.StepPlayers(dt,{},mask);
    Require(first.dismounted && Has(r,Cue::Dismount,6) && first.speed==0 && first.danceLateral!=first.lateral,
        "exit kart on driver side");
    for(int k=0;k<48;++k) r.StepPlayers(dt,{},mask);
    second.distance=first.danceDistance-2*r.length-.1;
    second.lateral=first.danceLateral; second.speed=14;
    r.StepPlayers(dt,{},mask);
    Require(Has(r,Cue::RunOver,6) && first.runOver==RunOverDuration && !r.done && first.place==1 &&
        first.finishTime==stamp && !Has(r,Cue::Hit,6),"run-over animation preserves classification");
    for(int k=0;k<280;++k) r.StepPlayers(dt,{},mask);
    Require(!r.done && !first.runOver,"wait for other humans");
    second.distance=r.length*3-.01; second.speed=15;
    r.StepPlayers(dt,{},mask);
    Require(second.finished && Has(r,Cue::Finish,2) && second.place==2 && !r.done,"second human arrives");
    for(int k=0;k<1600;++k) r.StepPlayers(dt,{},mask);
    Require(r.done && first.place==1 && second.place==2 && second.dismounted && second.finishAge>=DismountDelay+2.49,
        "all humans complete post-race sequence");
    r=Fixture();
    first.distance=r.length*3-.02; first.speed=26;
    for(int k=0;k<5390;++k) r.StepPlayers(dt,{},mask);
    Require(!r.done,"45 second grace period");
    for(int k=0;k<25;++k) r.StepPlayers(dt,{},mask);
    Require(r.done && second.dnf && !second.finished && !second.finishTime && !first.dnf,"multiplayer timeout marks non-finishers");
    r=Fixture();
    first.distance=second.distance=r.length*3;
    first.lateral=2.; second.lateral=-2.;
    r.StepPlayers(dt,{},mask);
    Require(first.finishTime==second.finishTime && second.place==1 && first.place==2,"exact tie decided by slot");
    for(int k=0;k<1200;++k) r.StepPlayers(dt,{},mask);
    Require(r.done && second.place==1 && first.place==2,"parking cannot reorder a tie");
}
void Blast() {
    Race r=Fixture();
    // Fuse expires in a single tick. Victims outside 3.2 world metres,
    // including on the far side of the start line, must stay unaffected.
    r.cars[1].distance=r.length-2.9;
    r.cars[2].distance=3.35;
    r.cars[3].distance=0; r.cars[3].lateral=3.65;
    r.shots.push_back({Item::Pina,0,0,0,dt,0,0,-1,1.3-dt});
    r.StepPlayers(dt,{},255);
    Require(Has(r,Cue::Explosion) && Has(r,Cue::Hit,1) && !Has(r,Cue::Hit,2) && !Has(r,Cue::Hit,3),
        "local blast radius with wrap");
    for(const Event& e:r.events) if(e.cue==Cue::Explosion)
        Require(e.distance==0 && e.lateral==0 && e.item==Item::Pina,"world effect origin");
    r=Fixture();
    r.shots.push_back({Item::Pina,0,410,9.67,1.,37.,6.,-1,.5});
    r.StepPlayers(dt,{},255);
    Require(r.shots.empty() && Has(r,Cue::Explosion),"thrown pineapple detonates at rail");
    r=Fixture();
    r.shots.push_back({Item::Pina,0,410,0,.01,37.,0.,-1,2.});
    r.StepPlayers(dt*2,{},255);
    Require(r.shots.empty() && !Has(r,Cue::Explosion),"unstruck forward throw does not explode on a timer");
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
    race.lapsToRun=1;
    Require(race.Start(Fleet(),2) && race.lapsToRun==1,"one-lap preview");
    StepFor(race,3);
    race.cars[0].distance=race.length-.02;
    race.cars[0].speed=11;
    race.Step(dt,{});
    Require(!race.done && race.cars[0].finished && Has(race,Cue::Finish) && !Has(race,Cue::Lap) && race.cars[0].lap==1,
        "one-lap finish instead of advance");
    race.Step(dt,{});
    Require(!Has(race,Cue::Finish),"no repeated finish on results screen");
    Require(race.Start(Fleet(),2) && !race.done && race.lapsToRun==1 && race.countdown==3,
        "one-lap restart clears the previous finish");
    race.lapsToRun=Laps;
    Require(race.Start(Fleet(),2) && race.lapsToRun==3,"restore normal race");
}
void Gears() {
    // A neutral stick on a 350 m radius now scrapes the outer wall. Isolate
    // the gearbox by staying on a nearly straight section for this run.
    Race race = Fixture(100000.);
    Input gas;
    gas.throttle = 1;
    Input up = gas;
    up.shiftUp = true;
    race.Step(dt, up);
    Require(Has(race, Cue::Error) && race.cars[0].gear == 1, "premature upshift");
    const double limits[] = {50,90,135,180};
    Car& c = race.cars[0];
    c.distance=900;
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
    Require(!Has(race,Cue::Error) && Has(race,Cue::EngineBrake) && c.gear == 3 && c.engineBrake>0,
        "driver may force fourth to third");
    for(int k=0;k<100;++k) {
        race.Step(dt,gas);
        Require(!Has(race,Cue::Error),"no erroneous shift alarm while braking");
    }
    Require(c.speed<=GearKmh[3]/3.6+.01 && !c.engineBrake,"engine brake slows to third");
    StepFor(race,.60,{});
    race.Step(dt,down);
    Require(c.gear==3 && Has(race,Cue::Error),"lower gear overrev guard");
    Input brake;
    brake.brake = 1;
    StepFor(race,0.9,brake);
    race.Step(dt,down);
    Require(c.gear == 2 && Has(race,Cue::Shift), "manual downshift");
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
    // A held steering angle now turns the whole trajectory, not just the mesh.
    in.steer = 0.26;
    in.drift = true;
    c.lateral = -6;
    StepFor(race,.15,in);
    Require(!c.drifting && Near(c.hop,.14) && c.yaw < .21 && c.stick==in.steer, "hop first, smooth yaw");
    StepFor(race,.15,in);
    Require(c.drifting && c.hop==0 && Has(race,Cue::Drift), "touchdown enters drift");
    StepFor(race,1.25,in);
    Require(c.drifting && c.driftCharge >= 1.0 && c.yaw > c.slip + 0.15, "drift separates yaw and slip");
    race.Step(dt,{});
    Require(!c.drifting && c.boost > 0 && Has(race,Cue::Boost), "mini turbo release");
    in.drift = false;
    in.throttle = 1;
    in.steer = 1;
    StepFor(race, 4,in);
    Require(c.lateral <= 10-.82*scale + 1e-6 && c.speed > 1, "outer guard");
    race.cars[1].distance = c.distance;
    race.cars[1].lateral = c.lateral;
    race.Step(dt,in);
    Require(c.lateral <= 10-.82*scale + 1e-6, "collision cannot push kart outside");
    race=Fixture();
    c.gear=3; c.speed=25;
    in.steer=.61; in.drift=true;
    StepFor(race,.71,in);
    Require(c.drifting && c.yaw>.35, "stick holds the slide");
    const double tightYaw=c.yaw;
    in.steer=-.56;
    StepFor(race,.32,in);
    Require(c.drifting && c.yaw<tightYaw-.12, "countersteer opens arc without ending drift");
    in.steer=0;
    StepFor(race,.17,in);
    Require(c.drifting, "neutral grace period");
    StepFor(race,.12,in);
    Require(!c.drifting && !c.driftCharge && !c.boost, "sustained neutral cancels drift");
    in.steer=.6;
    StepFor(race,.7,in);
    Require(!c.hop && !c.drifting, "a held button cannot repeatedly hop");
    race.Step(dt,{});
    StepFor(race,.09,in);
    Require(c.hop>0, "release rearms jump");
    StepFor(race,.22,{});
    Require(c.hop==0 && !c.drifting, "a tap lands without latching drift");
}
void ShiftSpam() {
    for (int gear : {1,3,4}) {
        Race race = Fixture();
        Car& c = race.cars[0];
        c.gear=gear;
        c.speed=GearKmh[gear]/3.6*.99;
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
            c.speed=33.0+1.2*std::sin(k*.1);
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
        a.lateral=0; b.lateral=.96;
        b.distance=a.distance;
        race.Step(dt,{});
        Require(!Has(race,Cue::Contact),"continuous rubbing cannot retrigger contact");
    }
    b.lateral=3.5;
    race.Step(dt,{});
    b.lateral=1.0;
    race.Step(dt,{});
    Require(Has(race,Cue::Contact),"contact rearms after separation");
    for(Item item : {Item::None,Item::Burrito,Item::CatBurger,Item::Pizza}) {
        race=Fixture();
        b.distance=a.distance; b.lateral=.94; b.speed=a.speed=24;
        b.gear=a.gear=3;
        race.Give(0,item);
        Input ram;
        ram.use=true;
        race.Step(dt,ram);
        Require(Has(race,Cue::Contact) && a.contactSide>0, "contact indicates side");
        Require(Has(race,Cue::Hit,1)==(item!=Item::None), "only speed items turn bumps into attacks");
        StepFor(race,.21);
        if(item==Item::None)
            Require(b.lateral>1.35 && !b.hitSpin && !a.confirm && !b.invincible, "normal bump");
        else {
            Require(b.lateral>2.25 && a.speed>b.speed && std::abs(b.hitSpin)>1.5 && a.confirm>0, "powered shove and spin");
            StepFor(race,.26);
            Require(b.hitSpin==0 && b.invincible>0, "quick recovery keeps immunity");
        }
    }
    race=Fixture();
    race.pickups={{PickupKind::Pad,a.distance,0,0}};
    race.Step(dt,{});
    Require(a.boost>0 && a.boostItem==Item::None,"track pad has no weapon effect");
    b.distance=a.distance; b.lateral=.94;
    race.Step(dt,{});
    Require(Has(race,Cue::Contact) && !Has(race,Cue::Hit,1) && b.invincible==0,
        "track boost contact stays a bumper impact");
    race=Fixture();
    b.distance=a.distance; b.lateral=.94; b.invincible=1.2;
    race.Give(0,Item::Burrito);
    Input useBoost;
    useBoost.use=true;
    race.Step(dt,useBoost);
    Require(Has(race,Cue::Contact) && !Has(race,Cue::Hit,1) && b.stun==0 && !a.confirm,
        "recovery protects from powered rams");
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
    {
        Race race=Fixture();
        Car& c=race.cars[0];
        c.distance+=500;
        Require(c.item==Item::None && !c.uses && c.reserve==Item::None && !c.reserveUses,"two empty slots");
        race.Give(0,Item::Escoba);
        race.Give(0,Item::Pesos);
        race.Give(0,Item::Gorra);
        race.pickups={{PickupKind::Box,c.distance,c.lateral,0}};
        race.Step(dt,{});
        Require(c.item==Item::Escoba && c.uses==2 && c.reserve==Item::Pesos && c.reserveUses==1
            && !Has(race,Cue::Pickup) && !race.pickups[0].cooldown,"full inventory does not consume a box");
        for(int n=1;n<=2;++n) {
            race.Step(dt,use);
            if(n<2) {
                Require(c.item==Item::Escoba && c.uses==2-n && c.reserve==Item::Pesos,"charges keep reserve");
            }
        }
        Require(c.item==Item::Pesos && c.uses==1 && c.reserve!=Item::None &&
            Has(race,Cue::Pickup),"promote reserve then collect another box");
        const Item second=c.reserve;
        const int uses=c.reserveUses;
        Require(c.roulette==RouletteDuration && c.rouletteSlot==1,"reserve slot roulette");
        StepFor(race,.24);
        race.Step(dt,use);
        Require(c.coins==0 && c.item==Item::Pesos && !Has(race,Cue::Launch),"roulette blocks use");
        StepFor(race,RouletteDuration-.24-2*dt);
        Require(c.roulette>0,"lock active through last tick");
        race.Step(dt,use);
        Require(!c.roulette && c.rouletteSlot==-1 && c.coins==3 && c.item==second && c.uses==uses && c.reserve==Item::None && !c.reserveUses,
            "FIFO order and count");
        race.Give(0,Item::None);
        Require(c.item==Item::None && c.reserve==Item::None && !c.uses && !c.reserveUses, "clear inventory");
    }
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
            if(i<20) Require(!race.shots.empty() && race.shots.front().item==item,"visible projectile in flight");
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
        Require(!race.cars[0].swap && race.cars[0].distance < race.cars[1].distance,
            "a missed wand may keep flying past a rival");
        StepFor(race,0.62);
        Require(race.shots.empty() && race.cars[0].partner==-1,"missed wand expires without swapping");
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
        for (int i = 1; i <= 2; ++i) {
            race.Step(dt,use);
            Require(race.cars[0].uses == 2-i && Has(race,Cue::Launch), "two sweeps without cooldown");
            if (i == 1) Require(Has(race,Cue::Hit,1), "close hit");
            if (i == 2) Require(!Has(race,Cue::Hit,1), "grace suppresses second hit");
        }
        Require(race.cars[0].item == Item::None, "slot emptied");
        race.cars[0].coins = 9;
        race.Give(0,Item::Pesos);
        race.Step(dt,use);
        Require(race.cars[0].coins == 10, "coin cap");
    }
}
void NewItems() {
    // Discard, use or fire every item even when no valid rival is ahead.
    std::array<Input,Drivers> in{};
    in[0].use=true;
    for (int k=1;k<ItemCount;++k) {
        Race r=Fixture();
        r.StepPlayers(dt,{},255);
        r.Give(0,Item(k));
        r.Give(0,Item::Pesos);
        r.StepPlayers(dt,in,255);
        Require(Has(r,Cue::Launch),"first can use all items");
        if (k==int(Item::Escoba)) r.StepPlayers(dt,in,255);
        Require(r.cars[0].item==Item::Pesos && r.cars[0].reserve==Item::None,"unclog inventory");
        for (int frame=0;frame<150;++frame) {
            r.StepPlayers(dt,{},255);
            Require(!Has(r,Cue::Hit,0),"no self hit for leader");
        }
    }
    // Cross two lanes while a leader-targeted projectile is flying.
    Race r=Fixture();
    r.cars[1].distance=450.;
    r.cars[2].distance=528.;
    r.cars[3].distance=518.;
    r.Give(0,Item::Torta);
    bool high=false,diving=false,hit=false;
    int bells=0,alertTick=0;
    for (int k=0;k<600 && !hit;++k) {
        if (k==92) { r.cars[3].distance=544.; r.cars[3].lateral=3.; }
        r.StepPlayers(dt,k==0?in:std::array<Input,Drivers>{},255);
        if (!r.shots.empty()) {
            const Shot& s=r.shots[0];
            high|=TortaHeight(s)>3.;
            diving|=high && TortaHeight(s)<1.;
            if (k>92) Require(s.target==3,"torta switches to current leader");
        }
        for (const auto& e:r.events) {
            if(e.cue==Cue::Warning) {
                Require(e.car==3 && e.other==0 && e.item==Item::Torta,"alert only for recipient");
                ++bells; alertTick=k;
            }
            if(e.cue==Cue::Hit) {
                Require(e.car==3 && e.other==0 && k-alertTick>40,"only current leader struck after alert");
                hit=true;
            }
        }
    }
    Require(hit && bells==1 && high && diving && r.shots.empty(),"flying sandwich arc");
    r=Fixture();
    r.cars[1].distance=425.;
    r.cars[1].lateral=2.55;
    r.Give(0,Item::Gorra);
    for (int k=0;k<150;++k) {
        r.StepPlayers(dt,k==0?in:std::array<Input,Drivers>{},255);
        Require(!Has(r,Cue::Hit,1) && r.shots.size()==1 && !r.shots[0].lateralSpeed &&
            r.shots[0].target<0,"Ramon never adjusts to enemy lane");
    }
    r=Fixture();
    for(Car& c:r.cars) { c.gear=4; c.speed=44; c.boost=2; }
    r.Give(0,Item::Pill);
    r.StepPlayers(dt,in,255);
    Require(r.cars[0].gear==4 && r.cars[0].mini==0. && r.cars[0].speed>43.,"pill exempts caster");
    for(int i=1;i<Drivers;++i) {
        in[i].assisted=i%2==0;
        in[i].throttle=1.;
        in[i].shiftUp=true;
        Require(r.cars[i].mini==MiniDuration && r.DrawState(i).pillLocked,"global shrink and lock");
    }
    for(int k=1;k<int(MiniDuration*120);++k) {
        r.StepPlayers(dt,in,255);
        for(int i=1;i<Drivers;++i) {
            const Car& c=r.cars[i];
            Require(c.gear==1 && c.speed<=50./3.6+.001 && !c.penalty && c.mini>0,"manual and auto forced to first");
            if(k==90) Require(Near(MiniScale(c),.52),"mini scale");
        }
    }
    r.StepPlayers(dt,{},255);
    Require(!r.cars[1].mini && MiniScale(r.cars[1])==1.,"size restored");
    for (int k=int(MiniDuration*120)+2;k<int(PillCooldown*120);++k)
        r.StepPlayers(dt,{},255);
    Require(r.DrawState(3).pillLocked,"27s lock includes final tick");
    r.StepPlayers(dt,{},255);
    Require(!r.DrawState(3).pillLocked,"draw available exactly after 27s");
    Require(!ItemWeights({8,2,8,8,0,Item::None,true})[int(Item::Pill)],"no second draw during lock");
    // Real random draws from the tails, including cars in a tight pack.
    r=Fixture();
    int pizza=0,pill=0,torta=0;
    for (unsigned seed=0;seed<400;++seed) {
        Require(r.Start(Fleet(),seed),"draw grid");
        r.countdown=0;
        for (int i=0;i<Drivers;++i) r.cars[i].distance+=100.;
        r.pickups={{PickupKind::Box,r.cars[4].distance,r.cars[4].lateral,0}};
        r.StepPlayers(dt,{},255);
        Require(r.cars[4].place==8 && Has(r,Cue::Pickup,4),"tail draw");
        pizza+=r.cars[4].item==Item::Pizza;
        pill+=r.cars[4].item==Item::Pill;
        torta+=r.cars[4].item==Item::Torta;
    }
    Require(pizza>40 && pill>0 && torta>0,"all tail rewards appear in live draws");
    std::printf("400 eighth-place draws in close pack: Torta de Jamon %d, Viagra %d, Torta %d.\n",pizza,pill,torta);
}
void Fairness() {
    const Weights first = ItemWeights({1,2,8,8,0,Item::None});
    for (int idx : {1,2,4,5,7,10,11}) Require(first[idx] == 0,"leader restricted");
    const Weights late = ItemWeights({8,3,8,7,0,Item::None});
    const Weights distant = ItemWeights({8,2,8,7,0,Item::None});
    const Weights pack = ItemWeights({8,2,8,0.3,0,Item::None});
    const Weights sandbag = ItemWeights({8,2,8,7,1,Item::None});
    const Weights recent = ItemWeights({8,2,2,7,0,Item::None});
    for (int idx : {2,4,7,10,11}) {
        Require(distant[idx] > late[idx] && late[idx] > 0, "recovery tapers on final lap");
        Require(!sandbag[idx] && !recent[idx], "anti-bagging and gap rules");
        Require((pack[idx]>0)==(idx==4||idx>=10), "tail rewards in close races");

    }
    Race race = Fixture();
    race.pickups.push_back({PickupKind::Box,400,0,0});
    race.pickups.push_back({PickupKind::Coin,400,0,0});
    race.pickups.push_back({PickupKind::Pad,400,0,0});
    race.Step(dt,{});
    Require(race.cars[0].item != Item::None && race.cars[0].coins == 1 && race.cars[0].boost > 0 &&
        race.cars[0].rouletteSlot==0 && race.cars[0].roulette==RouletteDuration,"pickups and slot zero roulette");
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
    // A transformed racer has no kart footprint. ItemPhysics.cpp checks its
    // sweep, contacts and exit separately. Test both karts again on expiry.
    if (a.buddha>0. || b.buddha>0.) return false;
    if (std::abs(a.bodyZ+a.hop-b.bodyZ-b.hop)>1.05 || a.finished || b.finished || std::abs(std::remainder(a.distance-b.distance,r.length))>8.0) return false;
    const Pose pa=r.CarPose(static_cast<int>(&a-r.cars.data())),pb=r.CarPose(static_cast<int>(&b-r.cars.data()));
    const double ha=pa.yaw+a.hitSpin,hb=pb.yaw+b.hitSpin;
    for (double angle : {ha,hb,ha+1.5707963268,hb+1.5707963268}) {
        const double gap=std::abs((pa.x-pb.x)*std::cos(angle)+(pa.y-pb.y)*std::sin(angle));
        const double ra=std::abs(std::cos(ha-angle))*a.build.length+std::abs(std::sin(ha-angle))*a.build.width;
        const double rb=std::abs(std::cos(hb-angle))*b.build.length+std::abs(std::sin(hb-angle))*b.build.width;
        if (gap>=.5*(ra*MiniScale(a)+rb*MiniScale(b))) return false;
    }
    return true;
}
constexpr Build Vehicles[VehicleCount] = {
    {false,8,6,5,7,5,7,2.226,1.282}, {false,6,8,7,6,6,6,2.352,1.24},
    {false,5,9,6,5,7,7,2.478,1.3}, {true,9,7,3,6,4,9,1.785,.885},
    {false,7,5,8,8,8,4,2.184,1.091}, {false,8,8,7,6,6,7,2.226,1.553},
    {true,9,9,4,8,6,9,1.865,.86}, {false,7,8,7,5,6,7,1.73,1.384},
    {true,8,7,3,8,6,8,1.89,1.003}
};
Build Setup(int pilot, int vehicle) {
    Build b=TuneBuild(Vehicles[vehicle],pilot,vehicle);
    b.length*=scale;
    b.width*=scale;
    return b;
}
void FreeHandling() {
    // The release, rather than steering or shifting, must trigger the turbo.
    Race r;
    for (int x=-100;x<=330;++x) {
        const double u=std::clamp(x,0,78);
        r.AddPoint(x,.0036*u*u+.5616*std::max(0,x-78),0,5.65);
    }
    r.AddPoint(400,500,0,8);
    r.AddPoint(-100,500,0,8);
    auto grid=Fleet();
    grid[0]=Setup(16,6);
    Require(r.Start(grid,31), "bend fixture");
    r.autoShift=true;
    r.countdown=0.;
    for (int i=1;i<Drivers;++i) r.cars[i].distance=-48+i*5.;
    Car& c=r.cars[0];
    c.distance=76.; c.lateral=0.;
    std::array<Input,Drivers> inputs{};
    r.StepPlayers(dt,inputs,255);
    c.speed=88./3.6; c.gear=3;
    auto& drive=inputs[0];
    drive.throttle=1.;
    Race straight=r;
    for(int k=0;k<193;++k) straight.StepPlayers(dt,inputs,255);
    Require(std::abs(straight.CarPose(0).y)<.001 && straight.cars[0].lateral< -2.,
        "neutral steering preserves world heading across a bend");
    double entry=0., release=0., top=0.;
    for(int k=0;k<480;++k) {
        const double t=k*dt;
        drive.steer=t>.85&&t<1.04?.215:t>=1.04&&t<2.56?.118:t>=2.56&&t<2.86?-.31:0.;
        drive.drift=t>.87&&t<2.76;
        const double previous=c.speed;
        r.StepPlayers(dt,inputs,255);
        Require(!Has(r,Cue::Contact) && !c.recoveries,"drift fixture remains on road");
        if (c.drifting) {
            if (!entry) entry=c.speed;
            Require(c.boost==0 && c.speed>=previous-1e-6,"full gas increases speed during drift before turbo");
            release=c.speed;
        }
        top=std::max(top,c.speed);
    }
    Require(entry>30. && release-entry>9. && top-release>8. && c.gear==4,
        "full-throttle drift upshifts and gains speed before miniturbo");
    std::printf("Derrape sin turbo %.2f -> %.2f km/h, pico con turbo %.2f km/h\n",entry*3.6,release*3.6,top*3.6);

    // A car can cross above another. An actual mid-air overlap still resolves.
    for (bool separated:{true,false}) {
        Race pair=Fixture();
        pair.StepPlayers(dt,{},255);
        auto& a=pair.cars[0]; auto& b=pair.cars[1];
        auto vehicle=pair.CarPose(0);
        b.distance=a.distance; b.lateral=2.;
        pair.StepPlayers(dt,{},255);
        a.bodyZ=vehicle.z+2.; a.grounded=false; a.gripBlend=0.;
        b.lateral=.55;
        // Position the two bodies without changing the station after takeoff.
        pair.StepPlayers(dt,{},255);
        if (!separated) { b.bodyZ=vehicle.z+2.; b.grounded=false; b.gripBlend=0.; }
        pair.StepPlayers(dt,{},255);
        Require(Has(pair,Cue::Contact)!=separated,"vertical clearance and air contact");
    }
}


void Combinations() {
    double best=0;
    int bestPilot=-1,bestVehicle=-1;
    for (int vehicle=0;vehicle<VehicleCount;++vehicle) {
        for (int pilot=0;pilot<PilotCount;++pilot) {
            const Build b=Setup(pilot,vehicle);
            Require(b.width==Vehicles[vehicle].width*scale && b.length==Vehicles[vehicle].length*scale,
                "stats do not change footprint");
            const auto stats={b.acceleration,b.speed,b.weight,b.grip,b.invincibility,b.miniTurbo};
            for (double value:stats) Require(value>=1 && value<=10, "valid pilot stats");
            const double index=b.acceleration+b.speed+b.grip+b.invincibility+b.miniTurbo;
            if (index>best) {best=index;bestPilot=pilot;bestVehicle=vehicle;}
            for (int prior=0;prior<pilot;++prior) {
                const Build other=Setup(prior,vehicle);
                Require(other.acceleration!=b.acceleration || other.speed!=b.speed ||
                    other.grip!=b.grip || other.weight!=b.weight || other.invincibility!=b.invincibility ||
                    other.miniTurbo!=b.miniTurbo,"distinct stats for every driver");
            }
        }
    }
    Require(bestPilot==16 && bestVehicle==6,"Nermal and new bike strongest pair");
    const Build special=Setup(16,6);
    Require(special.speed==10 && special.acceleration==10 && special.weight==5 && special.grip==10 &&
        special.invincibility==9.5 && special.miniTurbo==10,"special stats unchanged");
    for (int pilot=0;pilot<PilotCount;++pilot) {
        double lo=100,hi=0;
        for (int vehicle=0;vehicle<VehicleCount;++vehicle) {
            const Build b=Setup(pilot,vehicle);
            Require(b.glider==(vehicle==7),"Bala is the glider");
            if (pilot==16 && vehicle==6) continue;
            lo=std::min(lo,b.speed);
            hi=std::max(hi,b.speed);
        }
        Require(hi-lo<2.,"bounded top-speed spread");
    }
}
std::array<Build,Drivers> GridFor(unsigned seed) {
    std::array<Build,Drivers> grid{};
    for(int i=0;i<Drivers;++i) grid[i]=Setup((seed+8*i)%PilotCount,(seed+5*i)%VehicleCount);
    return grid;
}
void Impacts() {
    struct Case { Item item; double seconds; int gear; };
    const Case cases[]={
        {Item::Gorra,2.,2},{Item::Gorro,1.5,3},{Item::Burrito,.8,3},
        {Item::Pizza,1.2,2},{Item::Pina,1.2,2},{Item::Pill,2.25,1},
        {Item::Torta,1.5,3},{Item::CatBurger,1.,3},{Item::Escoba,.72,3}
    };
    Require(std::string(ItemName(Item::Pizza))=="Torta de Jam\xc3\xb3n","renamed item");
    for (const Case& test:cases) {
        Race r=Fixture();
        Car& victim=r.cars[1];
        const bool ram=test.item==Item::Burrito || test.item==Item::Pizza || test.item==Item::CatBurger;
        const bool sweep=test.item==Item::Escoba;
        victim.distance=r.cars[0].distance+(ram?0.:sweep?3.:10.);
        victim.lateral=ram?.92:0.;
        victim.speed=r.cars[0].speed=44.;
        victim.gear=r.cars[0].gear=4;
        r.Give(0,test.item);
        std::array<Input,Drivers> in{};
        in[0].use=true;
        for (int n=0;n<240 && victim.stun<=0.;++n) {
            r.StepPlayers(dt,in,255);
            in[0].use=false;
        }
        Require(Near(victim.stun,test.seconds) && victim.gear==test.gear && victim.speed<30.,ItemName(test.item));
        in[1].throttle=1.;
        in[1].shiftUp=in[1].recover=true;
        for (int n=1;n<static_cast<int>(std::ceil(test.seconds/dt));++n) {
            r.StepPlayers(dt,in,255);
            Require(victim.stun>0. && victim.gear==test.gear && !victim.penalty,
                "stun persists through shift/recovery input");
        }
        in[1].recover=false;
        r.StepPlayers(dt,in,255);
        Require(!victim.stun && victim.gear==test.gear && victim.invincible>0.,"stun expiry, no immediate upshift");
    }
}
void NoStunChain() {
    Race r=Fixture();
    Car& victim=r.cars[1];
    victim.gear=3;
    victim.speed=32.;
    victim.distance=r.cars[0].distance+2.5;
    r.cars[0].speed=32.; r.cars[0].gear=3;
    victim.lateral=0.;
    r.Give(0,Item::Pina);
    r.Give(2,Item::Pill);
    std::array<Input,Drivers> in{};
    in[0].use=true;
    r.StepPlayers(dt,in,255);
    for (int tick=0;tick<300 && !victim.stun;++tick) r.StepPlayers(dt,{},255);
    Require(Near(victim.stun,1.2) && victim.gear==2,"hard shot from third reaches second");
    in[0].use=false;
    in[2].use=true;
    r.cars[3].shield=1.;
    r.StepPlayers(dt,in,255);
    Require(Near(victim.stun,1.2-dt) && !victim.mini && !r.cars[3].mini && r.cars[4].mini>0,
        "pill respects hit immunity and shield");
}
void RoadTraffic() {
    Race r=Fixture();
    r.trafficEnabled=true;
    Require(r.Start(GridFor(0),2019),"traffic grid");
    const auto expected=r.traffic;
    Require(!expected.empty() && r.Start(GridFor(0),2019) && expected.size()==r.traffic.size(),"traffic reset");
    unsigned models=0;
    for (std::size_t j=0;j<r.traffic.size();++j) {
        const Traffic& t=r.traffic[j];
        models|=1u<<t.model;
        Require(t.distance==expected[j].distance && t.lateral==expected[j].lateral &&
            t.model==expected[j].model && t.speed==expected[j].speed,"reproducible traffic");
        Require(std::abs(t.lateral)+.5*t.width<=r.Sample(t.distance).halfWidth &&
            t.length>0 && t.width>0 && (t.model?t.speed>=10 && t.speed<=18:t.speed==0),"traffic envelope");
    }
    Require(models==15,"all traffic models");
    r.trafficEnabled=false;
    Require(r.Start(GridFor(0),2020) && r.traffic.empty(),"empty traffic after restart");
    for (int model=0;model<4;++model) {
        r=Fixture();
        Car& c=r.cars[0];
        c.distance=r.length-.9;
        c.lateral=-2.;
        c.speed=52.;
        c.gear=4;
        const double roadSpeed=model?13.:0.;
        r.traffic.push_back({model,.4,-2.,roadSpeed,model?5.:.56,model?1.9:.56});
        std::array<Input,Drivers> in{};
        in[0].throttle=1.;
        r.StepPlayers(dt,in,255);
        Require(Has(r,Cue::Contact) && c.impact>0. && c.contactSide!=0.,"contact across finish line");
        Require(Near(r.traffic.front().distance,.4+roadSpeed*dt),"traffic step");
        if (!model) {
            Require(!c.stun && c.gear==4 && c.speed<50. && r.traffic.front().cooldown>0.,"displaced cone");
            for (int tick=0;tick<600;++tick) r.StepPlayers(dt,in,255);
            Require(!r.traffic.front().cooldown,"cone respawn");
            continue;
        }
        Require(c.gear==2 && c.stun==2. && !c.speed && !c.boost,"traffic second gear stop");
        for (int tick=0;tick<239;++tick) {
            r.StepPlayers(dt,in,255);
            Require(c.stun>0 && c.gear==2 && !c.speed,"traffic stun duration");
        }
        r.StepPlayers(dt,in,255);
        Require(c.gear==2 && c.speed>0. && !c.stun,"traffic reacceleration");
    }
}
void WakeAndGlide() {
    std::array<Input,Drivers> in{};
    in[0].throttle=in[1].throttle=1.;
    for (int offset:{0,4}) {
        // Keep two unsteered vehicles parallel for the entire wake run.
        Race r=Fixture(3600.);
        Car& a=r.cars[0];
        Car& b=r.cars[1];
        a.gear=b.gear=4;
        a.speed=b.speed=50.;
        b.build=a.build;
        b.distance=a.distance+11.;
        b.lateral=offset;
        for (int tick=0;tick<192;++tick) r.StepPlayers(dt,in,255);
        Require(offset?(a.draft==0. && a.speed<=50.):(a.draft>.8 && a.speed>52.),
            "aerodynamic advantage requires alignment");
        Require(!b.draft && b.speed<=50.,"no advantage for leader");
        b.lateral=6.;
        for (int tick=0;tick<180;++tick) r.StepPlayers(dt,in,255);
        Require(a.draft<.1,"wake decays after pass");
    }
    Race r=Fixture();
    Car& ai=r.cars[1];
    r.cars[0].distance=ai.distance+9.;
    ai.speed=r.cars[0].speed=39.;
    ai.gear=r.cars[0].gear=4;
    for (int tick=0;tick<48;++tick) r.StepPlayers(dt,in,253);
    Require(ai.draft>.25,"AI in slipstream");
    // Identical AI commands on an open road. Only the reference human moves.
    double speeds[2]{};
    for (int trailing:{0,1}) {
        r=Fixture(100000.); // Stay off barriers when measuring unassisted engine speed.
        // Keep the six parked test cars out of the 150 m measurement corridor.
        for(int parked=2;parked<Drivers;++parked) r.cars[parked].distance=150.-20.*parked;
        r.cars[0].distance=ai.distance+(trailing?270.:-210.);
        r.cars[0].speed=ai.speed=50.;
        r.cars[0].gear=ai.gear=4;
        for (int tick=0;tick<360;++tick) r.StepPlayers(dt,in,253);
        speeds[trailing]=ai.speed;
        Require(Near(r.cars[0].speed,50.),"human pace unaffected");
    }
    Require(speeds[1]>speeds[0] && speeds[1]<53.,"bounded dynamic AI pace");
    Race ground=Fixture(),hover=ground;
    Car& glider=hover.cars[0];
    Car& ordinary=ground.cars[0];
    glider.build=Setup(20,7);
    ordinary.build=glider.build;
    ordinary.build.glider=false;
    ordinary.gear=glider.gear=3;
    ordinary.speed=glider.speed=32.;
    in[0].steer=.8;
    for (int tick=0;tick<40;++tick) {
        ground.StepPlayers(dt,in,255);
        hover.StepPlayers(dt,in,255);
    }
    Require(glider.yaw>ordinary.yaw && glider.slip<ordinary.slip &&
        glider.springZ>.15 && !ordinary.springZ,"glider nose turns before velocity");
    Race slope;
    for (int k=0;k<512;++k) {
        const double angle=k*6.283185307179586/512;
        slope.AddPoint(std::sin(angle)*80.,-std::cos(angle)*80.,std::sin(angle*23.)*.65,8.);
    }
    auto builds=GridFor(0);
    builds[0]=Setup(20,7);
    Require(slope.Start(builds,333),"undulating road");
    slope.countdown=0.;
    slope.cars[0].distance=80.;
    slope.cars[0].speed=25.;
    slope.cars[0].gear=3;
    double tilt=0.,pitch=0.;
    for (int tick=0;tick<100;++tick) {
        slope.StepPlayers(dt,in,255);
        tilt=std::max(tilt,std::abs(slope.cars[0].springRoll));
        pitch=std::max(pitch,std::abs(slope.cars[0].springPitch));
    }
    Require(tilt>.002 && pitch>.002,"four road rays react to changes in slope");
}
void ReferenceLap(const std::string& folder, const std::string& route, unsigned seed) {
    const std::string base=folder+"/"+route;
    const auto grid=GridFor(0);
    Race r;
    r.autopilot=true;
    r.lapsToRun=1;
    Require(r.LoadCsv(ReadFile(base+".csv").c_str(),ReadFile(base+"_items.csv").c_str()) && r.Start(grid,seed),"reference grid");
    int overlaps=0,shifts=0,topShifts=0,contacts=0,hits=0,drifts=0,swaps=0;
    int longest=0,continuous=0,full=0,tosses=0,confirmed=0;
    bool emptied=false;
    const Car& c=r.cars[0];
    for(int k=0;k<16000 && !c.finished;++k) {
        const int before=c.gear;
        r.Step(dt,{});
        continuous=c.drifting?continuous+1:0;
        longest=std::max(longest,continuous);
        if (c.reserve!=Item::None) ++full;
        if (full && c.item==Item::None) emptied=true;
        if (before!=c.gear) {
            ++shifts;
            if (before+c.gear==7) ++topShifts;
        }
        for (const auto& e:r.events) {
            if (e.cue==Cue::Contact && (e.car==0||e.other==0)) ++contacts;
            if (e.cue==Cue::Hit && (e.car==0||e.other==0)) ++hits;
            if (e.cue==Cue::Drift && e.car==0) ++drifts;
            if (e.cue==Cue::Swap) ++swaps;
            if (e.cue==Cue::Launch && e.car==0) ++tosses;
            if (e.cue==Cue::Hit && e.other==0) ++confirmed;
        }
        for (int i=0;i<Drivers;++i) for (int j=i+1;j<Drivers;++j)
            if (Overlap(r,r.cars[i],r.cars[j])) ++overlaps;
    }
    std::printf("Seed %u %s: lap %.3f, P%d, shifts %d, 3-4 %d, contacts %d, hit interactions %d, drifts %d, swaps in race %d, overlaps %d\n",
        seed,route.c_str(),c.finishTime,c.place,shifts,topShifts,contacts,hits,drifts,swaps,overlaps);
    std::printf("Longest drift %.3f s, two slots occupied %.3f s, empty afterwards %s, items used %d, hits given %d\n",
        longest*dt,full*dt,emptied?"yes":"no",tosses,confirmed);
    Require(!r.done && c.lap==1 && c.finished && overlaps==0,"one-lap reference free of overlapping footprints");
    const double marked=c.finishTime;
    const int position=c.place;
    for (int k=0;k<1600 && !r.done;++k) r.Step(dt,{});
    Require(r.done && c.dismounted && c.finishAge>=DismountDelay+2.49 && c.finishTime==marked && c.place==position,
        "stable finish time and points after the run-out");
}
Summary Run(const std::string& routes, const std::string& pickups, int fps, unsigned seed,int laps,bool hasTraffic) {
    Race race;
    race.autopilot = true;
    race.lapsToRun=laps;
    Require(race.LoadCsv(routes.c_str(),pickups.c_str()),"load test data");
    race.trafficEnabled=hasTraffic;
    Require(race.Start(GridFor(seed),seed) && (!race.traffic.empty() || race.train.enabled)==hasTraffic,"initialize grid");
    Summary out{};
    std::array<double,Drivers> lastDistance{};
    std::array<int,Drivers> rescues{}, stalled{};
    const int n = fps * static_cast<int>(30 + race.length * 3.0 / 9.0);
    for (int frame = 0; frame < n && !race.done; ++frame) {
        race.Step(1.0/fps,{});
        unsigned positions = 0;
        for (const Car& c : race.cars) {
            if (frame % (fps * 6) == 0) {
                const auto slot = static_cast<std::size_t>(&c - race.cars.data());
                const int rescued=c.recoveries-rescues[slot];
                rescues[slot]=c.recoveries;
                const bool slow=frame>=fps*12 && !c.finished && c.distance<=lastDistance[slot]+5.;
                stalled[slot]=slow?stalled[slot]+1:0;
                // A legitimate rescue can rewind a full run-up. It must regain
                // forward progress on the following six-second window.
                if ((slow && !rescued) || stalled[slot]>=2 || rescued>2) {
                    std::fprintf(stderr,"seed %u at %.2fs, car %u, %.2f -> %.2f, lane %.1f, speed %.2f, gear %d, stun %.2f\n",
                        seed,race.time,unsigned(slot),lastDistance[slot],c.distance,c.lateral,c.speed,c.gear,c.stun);
                    Require(false,"AI stuck");
                }
                lastDistance[slot] = c.distance;
            }
            const Pose p = race.Sample(c.distance,c.lateral);
            Require(std::isfinite(p.x+p.y+p.z+c.speed+c.slip+c.distance+c.lateral), "finite simulation");
            const Pose body=race.CarPose(static_cast<int>(&c-race.cars.data()));
            Require(std::isfinite(body.x+body.y+body.z+c.verticalSpeed+c.heading)
                && std::abs(c.lateral)<p.halfWidth+48. && c.airTime<1.95, "bounded travel and automatic rescue");
            Require(c.draft>=0. && c.draft<=1. && std::isfinite(c.springZ+c.springRoll+c.springPitch),
                "slipstream and suspension finite");
            Require(c.build.glider?(c.springZ>=.12 && c.springZ<=.27):c.springZ==0.,"ground clearance");
            Require(c.speed >= 0 && c.speed < 70 && c.gear>=1 && c.gear<=4, "speed range");
            Require(c.place>=1 && c.place<=8 && c.lap>=1 && c.lap<=3, "rank/lap range");
            Require(c.coins>=0 && c.coins<=10, "coin range");
            Require(c.hop>=0 && c.hop<=.14+1.e-6 && !(c.drifting && c.hop>0), "hop then slide");
            Require(std::abs(c.hitSpin)<=1.91 && c.driftBlend>=0 && c.driftBlend<=1 && c.driftCharge>=0 && c.driftCharge<=3, "drift and spin range");
            Require((c.item==Item::None)==(c.uses==0) && (c.reserve==Item::None)==(c.reserveUses==0)
                && (c.reserve==Item::None || c.item!=Item::None),"inventory consistency");
            positions |= 1u << c.place;
            if (std::abs(c.lateral) + (c.build.bike?0.53:0.82)*scale*MiniScale(c) > p.halfWidth - 0.05) ++out.sides;
        }
        Require(positions == 510, "unique order");
        for (int i=0;i<Drivers;++i) for (int j=i+1;j<Drivers;++j)
            if(Overlap(race,race.cars[i],race.cars[j])) {
                for(int id:{i,j}){
                    const Car& oc=race.cars[id];
                    std::fprintf(stderr,"seed %u time %.4f pilot %d s %.4f y %.4f z %.4f falling %d heading %.3f yaw %.3f stun %.2f\n",
                        seed,race.time,id,oc.distance,oc.lateral,oc.bodyZ,int(oc.falling),oc.heading,oc.yaw,oc.stun);
                }
                Require(false,"active vehicle footprints overlap");
            }
        for (const Event& e : race.events) {
            if (e.cue == Cue::Pickup) ++out.boxes;
            if (e.cue == Cue::Hit) ++out.hits;
            if (e.cue == Cue::Boost && e.item == Item::None) ++out.pads;
            if (e.cue == Cue::Shift) ++out.shifts;
        }
    }
    Require(race.done && race.cars[0].finished && race.cars[0].lap == laps &&
        race.cars[0].dismounted && race.cars[0].finishAge>=DismountDelay+2.49, "finish and dismount");
    for (const Car& c : race.cars) {
        if(c.distance <= (laps-1)*race.length)
            std::fprintf(stderr,"seed %u: car %u distance %.2f / %.2f, race time %.2f, DNF %d\n",seed,
                unsigned(&c-race.cars.data()),c.distance,(laps-1)*race.length,race.time,int(c.dnf));
        Require(c.distance > (laps-1)*race.length, "no stranded opponents");
    }
    out.duration = race.cars[0].finishTime;
    out.place = race.cars[0].place;
    return out;
}
} // namespace

int main(int argc, char** argv) {
    Launch();
    Multiplayer();
    FinishDance();
    Blast();
    Routes();
    Gears();
    ShiftSpam();
    ContactsAndProtection();
    DriftAndWalls();
    FreeHandling();
    Reverse();
    Objects();
    Fairness();
    Combinations();
    NewItems();
    Impacts();
    NoStunChain();
    RoadTraffic();
    WakeAndGlide();
    std::printf("PASS: start, 1-8 players, deterministic steps, disconnect, finish, dismount, run-over, DNF, blast, 150cc, downshift, anti-spam, reverse, drift, contacts, FIFO, roulette, %d builds, 12 items, pre-hit alerts, forced first, pill draw lock, sandwich tracking, first-place throws, protection, fairness, traffic, stun timings, glider, wake and AI pace.\n",pk::PilotCount*pk::VehicleCount);
    if (argc > 1) {
        ReferenceLap(argv[1],"Chavoltepec",29);
        ReferenceLap(argv[1],"Canyon",29);
        ReferenceLap(argv[1],"Canyon",195);
        if(argc>3) ReferenceLap(argv[1],"Canyon",static_cast<unsigned>(std::strtoul(argv[3],nullptr,10)));
        for (const char* map : {"Castle","Chavoltepec","Canyon","Rocky","Galaxy","Misty","Meteoro","Banshee","Turnpike","Chorros","Kalimari","London"}) {
            if (argc>4 && std::string(argv[4])!=map) continue;
            const std::string base = std::string(argv[1]) + "/" + map;
            const std::string route = ReadFile(base + ".csv");
            const std::string objects = ReadFile(base + "_items.csv");
            Require(!route.empty(), "missing track");
            Require(!objects.empty(), "missing pickups");
            const bool hasTraffic=std::string(map)=="Turnpike" || std::string(map)=="Chorros" || std::string(map)=="Kalimari";
            const int laps=std::string(map)=="Rocky"?2:3;
            const Summary low = Run(route,objects,30,202701,laps,hasTraffic);
            const Summary high = Run(route,objects,144,202701,laps,hasTraffic);
            Require(Near(low.duration,high.duration) && low.place==high.place &&
                low.boxes==high.boxes && low.hits==high.hits && low.shifts==high.shifts,
                "fixed step consistent across 30 and 144 fps");
            std::printf("PASS %-12s %.3fs, P%d, boxes %d, hits %d, pad/drift %d, shifts %d, edge samples %d\n",
                map,low.duration,low.place,low.boxes,low.hits,low.pads,low.shifts,low.sides);
            if (argc > 2) {
                const int repeats = std::clamp(std::atoi(argv[2]), 0, 100);
                for (int k = 0; k < repeats; ++k) {
                    Run(route,objects,60, static_cast<unsigned>(k),laps,hasTraffic);
                }
                std::printf("PASS %-12s %d extra seeds at 60 fps\n",map,repeats);
            }
        }
    }
    return 0;
}
