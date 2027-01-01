// Run from the root of the PuchiKart project. Link with Source/PuchiKart/Sim/Race.cpp.
#include "../../Source/PuchiKart/Sim/Race.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <numeric>
#include <string>

namespace {
using namespace pk;
constexpr double Step=1./120.;
using Keys=std::array<Input,Drivers>;
void Check(bool ok,const char* name) {
    if (!ok) { std::fprintf(stderr,"FAIL: %s\n",name);std::exit(1); }
}
bool Near(double a,double b) {return std::abs(a-b)<1.e-7;}

Race Loop(double radius=200.,double halfWidth=6.) {
    Race r;
    for(int k=0;k<768;++k) {
        const double a=k*6.283185307179586/768.;
        r.AddPoint(radius*std::sin(a),-radius*std::cos(a),0.,halfWidth);
    }
    Check(r.Start({},17),"start");
    r.countdown=0.;
    for (int i=0;i<Drivers;++i) {
        r.cars[i].distance=200.-15.*i;
        r.cars[i].lateral=0.;
    }
    r.StepPlayers(Step,{},255);
    return r;
}
void Steps(Race& r,int ticks) {
    for(int k=0;k<ticks;++k) r.StepPlayers(Step,{},255);
}
void Use(Race& r,int slot=0,bool back=false) {
    Keys keys{};
    keys[slot].use=true;
    keys[slot].back=back;
    r.StepPlayers(Step,keys,255);
}


void RecoverPickups() {
    for(int mode=0;mode<5;++mode) {
        auto r=Loop();
        auto& c=r.cars[1];
        if(mode!=0)c.invincible=1.2;
        if(mode==1||mode==3)c.stun=.7;
        if(mode>=2)c.mini=1.8;
        if(mode==4)r.Give(1,Item::Gorra);
        // Just inside the normal footprint, outside a 52% scaled wheel footprint.
        r.pickups.push_back({PickupKind::Box,c.distance,1.27,0.});
        Steps(r,1);
        Check(c.roulette>0 && c.rouletteSlot==(mode==4?1:0),"full barrel reach including small, hit, blink and reserve");
    }
    for(int n=0;n<=10;++n) {
        auto r=Loop();
        r.cars[1].coins=n;
        r.cars[2].coins=n;
        r.cars[2].invincible=.8;
        r.pickups.push_back({PickupKind::Box,r.cars[1].distance,0.,0.});
        r.Give(0,Item::Pill);Use(r);
        Check(r.cars[1].coins==std::max(0,n-3) && r.cars[2].coins==n &&
            r.cars[1].stun>0 && r.cars[1].item!=Item::None,"same-tick shrinking pickup and coin deduction");
        r=Loop();r.cars[0].coins=n;r.Give(1,Item::Varita);Use(r,1);Steps(r,60);
        Check(r.cars[0].coins==std::max(0,n-3) && r.cars[0].swap>0.,"swap costs three down to zero");
    }
    for(int rank=1;rank<=8;++rank)for(int lap=1;lap<=3;++lap)for(double gap:{0.,9.}) {
        for(int kind=0;kind<3;++kind) {
            DrawContext ctx{rank,lap,double(rank),gap,0.};
            ctx.coins=kind==0?10:0;ctx.previous=kind==1?Item::Pesos:Item::None;
            const auto w=ItemWeights(ctx);
            if(rank==8 || kind!=2) Check(w[int(Item::Pesos)]==0.,"no capped, repeated or last-place coins");
            Check(std::accumulate(w.begin(),w.end(),0.)>0.,"always a valid draw");
        }
    }
    std::puts("PASS 5 pickup profiles, same-tick shrink + box, coins 0..10, protected opponents and 144 reward cases.");
}

void OddsAndTimers() {
    const double expected[8]={0.,0.,0.,0.,.03,.06,.10,.16};
    for(int rank=1;rank<=8;++rank) for(double gap:{.25,7.}) for(int lap:{1,2,3}) {
        const auto w=ItemWeights({rank,lap,double(rank),gap,0.});
        Check(Near(w[int(Item::Buddha)]/std::accumulate(w.begin(),w.end(),0.),expected[rank-1]),"rank odds");
    }
    auto r=Loop();
    unsigned seen=0;
    auto& c=r.cars[0];
    for(int k=0;k<96 && seen!=15;++k) {
        r.Give(0,Item::Buddha);
        const int face=c.face.face;
        Check(face>=0 && face<=3 && c.face.left==FaceSeconds[face],"uniform face range");
        if(seen&(1u<<face)) {r.Give(0,Item::None);continue;}
        seen|=1u<<face;
        r.Give(0,Item::Pesos);
        Steps(r,int(120*FaceSeconds[face])-1);
        Check(c.item==Item::Buddha && Near(c.face.left,Step),"last activation tick");
        Steps(r,1);
        Check(c.item==Item::Pesos && !c.face.left && c.reserve==Item::None && !c.buddha,"expiry promotes reserve");
        r.Give(0,Item::None);
    }
    Check(seen==15,"all four faces");
    r.Give(0,Item::Escoba); r.Give(0,Item::Buddha);
    Steps(r,int(120*c.reserveFace.left));
    Check(c.reserve==Item::None && c.uses==2 && c.item==Item::Escoba,"expiry in reserve");
    r.Give(0,Item::Buddha);
    const double window=c.reserveFace.left;
    Use(r);Use(r);
    Check(c.item==Item::Buddha && Near(c.face.left,window-2.*Step),"promoting does not reroll");
    c.roulette=RouletteDuration;c.rouletteSlot=1;
    r.Give(0,Item::Pesos);
    Use(r);
    Check(c.buddha==BuddhaDuration && c.item==Item::Pesos && c.rouletteSlot==0,"use during unrelated spin");
    int drawn=0;
    for(unsigned seed=0;seed<512;++seed) {
        Check(r.Start({},seed),"seed");
        r.countdown=0.;
        for(auto& kart:r.cars)kart.distance+=150.;
        auto& tail=r.cars[4];
        r.pickups={{PickupKind::Box,tail.distance,tail.lateral,0.}};
        Steps(r,1);
        if(tail.item!=Item::Buddha)continue;
        ++drawn;
        const double seconds=tail.face.left;
        Steps(r,102);
        Check(tail.roulette==0. && tail.face.left==seconds,"roulette does not consume time");
    }
    Check(drawn>45 && drawn<120,"actual eighth-place draws");
    std::printf("PASS four faces 5/4/3/1s, FIFO, independent timers and 48 probability scenarios. Last place drew %d/512.\n",drawn);
}

void Guided() {
    auto r=Loop();
    auto& c=r.cars[7];
    r.Give(7,Item::Buddha);
    const int face=c.face.face;
    r.Give(7,Item::Gorra);
    const double start=c.distance;
    Use(r,7);
    Check(c.buddha==BuddhaDuration && c.activeFace==face && c.item==Item::Gorra,"activation");
    int hits=0;
    Keys fight{};
    fight[7].brake=1.;fight[7].steer=-1.;fight[7].recover=fight[7].use=true;
    for(int k=1;k<480;++k){
        r.StepPlayers(Step,fight,255);
        for(const auto& ev:r.events)if(ev.cue==Cue::Hit && ev.item==Item::Buddha && ev.other==7)++hits;
        Check(c.buddha>0. && Near(c.speed,240./3.6) && !c.grounded && c.item==Item::Gorra && !c.recoveries,"controlled flight");
    }
    Check(hits==7 && c.place==1 && c.distance-start>=266.66,"pass the pack and make contact once per pilot");
    Steps(r,1);
    Check(c.buddha==0. && c.grounded && c.activeFace<0 && c.boostItem==Item::None,"timed return");
    std::printf("PASS 480 ticks, %d contacts, P8 to P1, grounded after 4s.\n",hits);
    for(int pilot:{0,7}) {
        r=Loop();
        auto& actor=r.cars[pilot];
        auto& other=r.cars[7-pilot];
        other.distance=actor.distance+240./3.6*BuddhaDuration;
        other.invincible=5.; // Cannot be knocked away to free up the landing spot.
        r.Give(pilot,Item::Buddha); Use(r,pilot); Steps(r,480);
        Check(!actor.buddha && actor.grounded && actor.invincible>0.,"protected exit");
        Check(std::abs(other.lateral-actor.lateral)>=.5*(actor.build.width+other.build.width) ||
              std::abs(other.distance-actor.distance)>=.5*(actor.build.length+other.build.length),"clear exit");
    }
    std::puts("PASS protected kart occupying exit lane, both slot orders.");
    for(int pilot:{0,7}) {
        r=Loop();
        auto& actor=r.cars[pilot];
        auto& other=r.cars[7-pilot];
        for(int round=0;round<2;++round) {
            actor.speed=other.speed=0.;
            other.distance=actor.distance+1.8;
            other.lateral=actor.lateral;
            Steps(r,1);
            Check(!other.stun && actor.impact>0.,"preexisting bumper collision");
            r.Give(pilot,Item::Buddha); Use(r,pilot);
            Check(other.stun>0.,"prior collision does not suppress a sweep in either order");
            Steps(r,480);
        }
    }
    std::puts("PASS independent hit mask after bumper contact in both slot orders, two activations.");
    for(double width:{3.,6.}) for(int pack:{2,4,8}) {
        r=Loop(200.,width);
        Keys burst{};
        for(int i=0;i<pack;++i){
            auto& actor=r.cars[i];
            actor.distance=210.;
            actor.lateral=std::clamp(1.22*(i-(pack-1)*.5),-width+.8,width-.8);
            burst[i].use=true;
            r.Give(i,Item::Buddha);
        }
        r.StepPlayers(Step,burst,255);
        Steps(r,480);
        for(int i=0;i<pack;++i) for(int j=0;j<i;++j) {
            const auto& a=r.cars[i];
            const auto& b=r.cars[j];
            if(std::abs(a.lateral-b.lateral)<.5*(a.build.width+b.build.width) &&
              std::abs(a.distance-b.distance)<.5*(a.build.length+b.build.length)) {
                std::fprintf(stderr,"%d x group (ids %d and %d) exit %.3fm lateral, %.3fm gap\n",
                    pack,i,j,std::abs(a.lateral-b.lateral),std::abs(a.distance-b.distance));
                Check(false,"simultaneous exit clearance");
            }
        }
    }
    std::puts("PASS separated on simultaneous exits of 2/4/8 transformations on narrow and wide roads.");
    r=Loop();
    r.Give(7,Item::Buddha); c.face={3,1.};
    for(int k=0;k<120;++k)r.StepPlayers(Step,{},127);
    Check(c.buddha>0.,"AI uses short face");
    r=Loop(); c.distance=r.lapsToRun*r.length-3.;
    r.Give(7,Item::Buddha); Use(r,7); Steps(r,12);
    Check(c.finished && !c.buddha && c.activeFace<0,"finish clears transformation");
}
void Straight(Item item,bool back) {
    auto r=Loop(70.);
    r.Give(0,item);
    auto& c=r.cars[0];
    c.heading+=.08;c.yaw=.08;
    const double yaw=r.CarPose(0).yaw;
    Use(r,0,back);
    int count=0;
    Pose start{};
    double lane=0.;
    for(int k=0;k<500 && !r.shots.empty();++k) {
        const Shot& s=r.shots[0];
        if(s.released) {
            const Pose p=r.ShotPose(s);
            if(!count) start=r.CarPose(0);
            const double x=p.x-start.x,y=p.y-start.y;
            Check(s.target<0 && Near(p.yaw,yaw) && Near(x*std::sin(yaw)-y*std::cos(yaw),0.),"world line from muzzle");
            Check((back?-1.:1.)*(x*std::cos(yaw)+y*std::sin(yaw))>=0.,"forward and rear direction");
            lane=std::max(lane,std::abs(s.lateral));++count;
        }
        r.StepPlayers(Step,{},255);
    }
    Check(count>15 && lane>4. && r.shots.empty(),"leaves lane and stops at barrier");
    std::printf("PASS %s %s: %d fixed-bearing samples, max offset %.2f m.\n",ItemName(item),back?"back":"front",count,lane);
}
void Airborne(Item item) {
    auto r=Loop(450.);
    auto& actor=r.cars[0];
    actor.grounded=false;
    actor.bodyZ=4.;
    actor.verticalSpeed=5.;
    auto& target=r.cars[1];
    target.distance=actor.distance+10.;
    r.Give(0,item);
    Use(r);
    int airborne=0;
    bool touchedDown=false;
    for(int k=0;k<120 && !r.shots.empty();++k) {
        const auto& shot=r.shots[0];
        const Pose p=r.ShotPose(shot);
        if (!shot.released) Check(Near(p.z,actor.bodyZ),"wind-up at hand height");
        else if(shot.airborne) {
            if(!airborne)Check(std::abs(p.z-actor.bodyZ)<.04 && p.z>3.,"air release keeps height");
            Check(p.z>0. && p.z<=4.45,"ballistic arc");
            ++airborne;
        } else {
            Check(Near(p.z,0.),"floor contact");
            touchedDown=true;
        }
        Check(!target.stun && target.partner<0,"no cross-height hits");
        Steps(r,1);
    }
    Check(airborne>30 && (item==Item::Varita || touchedDown),"gravity until touchdown or range");
    std::printf("PASS %s retains launch height, %d airborne ticks, clears grounded target.\n",ItemName(item),airborne);
}
void Tracks() {
    int visits=0;
    for (const std::string name:{"Canyon","Rocky","Turnpike","Misty","Banshee","Castle","Chavoltepec","Galaxy","Meteoro","Chorros","Kalimari","London"}) {
        std::ifstream file("Content/Puchi/Tracks/"+name+".csv");
        const std::string route((std::istreambuf_iterator<char>(file)),{});
        Race r;
        Check(r.LoadCsv(route.c_str()),"load track");
        Keys press{};
        for(auto& key:press) key.use=true;
        for(int phase=0;phase<16;++phase) {
            Check(r.Start({},83) && r.surfaces.Active(),"mapped surfaces");
            r.countdown=0.;
            for(int i=0;i<Drivers;++i) {
                auto& c=r.cars[i];
                c.build.speed=i==7?10.:1.+i;
                c.coins=i==7?10:i;
                c.distance=r.length*(16*i+phase)/(16.*Drivers);
                c.lateral=(i%2?1.:-1.)*(r.Sample(c.distance).halfWidth-1.);
                r.Give(i,Item::Buddha);
            }
            r.StepPlayers(Step,press,255);
            Steps(r,479);
            for(const auto& c:r.cars) {
                Check(c.buddha>0. && Near(c.speed,240./3.6) && std::abs(c.lateral)<.18 &&
                      std::isfinite(c.bodyZ+c.heading+c.distance),"apex to center");
            }
            // A car may leave the road for a few frames over a crest.
            // Demand a supported return after the natural jump, without a rescue.
            unsigned landed=0;
            for(int k=0;k<120;++k) {
                Steps(r,1);
                for(int i=0;i<Drivers;++i) {
                    const auto& c=r.cars[i];
                    Check(c.buddha==0. && !c.recoveries && std::isfinite(c.bodyZ+c.speed),"no forced recovery");
                    if(c.grounded) landed|=1u<<i;
                }
                if(landed==255) break;
            }
            if(landed!=255) for(int i=0;i<Drivers;++i) if(!(landed&(1u<<i))) {
                std::fprintf(stderr,"%s %.1fm: return to road failed\n",name.c_str(),r.cars[i].distance);
                Check(false,"exit");
            }
            visits+=Drivers;
        }
    }
    std::printf("PASS %d edge launches on 12 tracks: finite states, no rescue, every exit grounded.\n",visits);
}
void Deterministic() {
    auto r=Loop(),s=r;
    r.Give(6,Item::Buddha);s.Give(6,Item::Buddha);
    r.Give(2,Item::Gorra);s.Give(2,Item::Gorra);
    for(int k=0;k<530;++k) {
        Keys u{};u[2].use=k==7;u[6].use=k==2;
        r.StepPlayers(2.*Step,u,255);
        s.StepPlayers(Step,u,255);
        s.StepPlayers(Step,{},255);
        for(int i=0;i<Drivers;++i) {
            const auto& a=r.cars[i];const auto& b=s.cars[i];
            Check(a.distance==b.distance && a.activeFace==b.activeFace && a.buddha==b.buddha &&
                  a.speed==b.speed && a.stun==b.stun && a.face.left==b.face.left,"equal peers");
        }
        Check(r.shots.size()==s.shots.size(),"equal shots");
        for(std::size_t j=0;j<r.shots.size();++j)Check(r.shots[j].x==s.shots[j].x && r.shots[j].y==s.shots[j].y,"equal shot positions");
    }
    std::puts("PASS 60/120 Hz deterministic states, including shots and transformation.");
}
}
int main() {
    RecoverPickups(); OddsAndTimers(); Guided();
    Straight(Item::Gorra,false);Straight(Item::Gorra,true);
    Straight(Item::Varita,false);Straight(Item::Pina,false);
    Airborne(Item::Gorra);Airborne(Item::Varita);Airborne(Item::Pina);
    Deterministic(); Tracks();
}
