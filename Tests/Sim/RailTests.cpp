#include "../../Source/PuchiKart/Sim/Race.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>

namespace {
using namespace pk;
void Check(bool pass,const char* where) {
    if(!pass){std::fprintf(stderr,"FAIL rail: %s\n",where);std::exit(1);}
}
constexpr double dt=1./120.;
using Keys=std::array<Input,Drivers>;
void Init(Race& r,unsigned seed) {
    static const std::string csv=[](){
        std::ifstream f("Content/Puchi/Tracks/Kalimari.csv");
        return std::string(std::istreambuf_iterator<char>(f),{});
    }();
    Check(r.LoadCsv(csv.c_str()),"CSV");
    r.trafficEnabled=true;
    Check(r.Start({},seed) && r.train.enabled && r.traffic.empty() && !r.surfaces.Rainy(),"train enabled and dry");
    r.countdown=0.;
}
void Crossing(int k,double lane,double speed) {
    Race r; Init(r,29);
    auto& c=r.cars[0];
    const double s=rail::Crossings[k][0];
    c.distance=s-30.;
    c.lateral=lane;
    c.gear=4;c.speed=speed;
    c.invincible=4.; // The gate remains solid even during protection.
    r.train.lead=rail::Crossings[k][1]-22.;
    Keys keys{};
    keys[0].assisted=true; keys[0].throttle=1.;
    bool stopped=false,reopened=false,contact=false;
    for(int tick=0;tick<1000;++tick) {
        r.StepPlayers(dt,keys,255);
        for(const auto& ev:r.events)if(ev.car==0 && ev.cue==Cue::Contact && ev.other==-4)contact=true;
        if(r.train.Closed(k)) {
            Check(c.distance<s-.3,"blocked throughout consist");
            if(c.speed==0.)stopped=true;
        } else if(stopped)reopened=true;
        if(c.recoveries||c.falling||c.stun)std::fprintf(stderr,"gate %d tick %d lane %.2f offset %.2f speed %.2f rescue %d fall %d stun %.2f\n",
            k,tick,lane,c.distance-s,c.speed,c.recoveries,int(c.falling),c.stun);
        Check(!c.recoveries && !c.falling && !c.stun,"no rescue or damage");
        if(c.distance>s+8.) break;
    }
    if(!stopped || !contact || !reopened || c.distance<=s+7.)
        std::fprintf(stderr,"gate %d lane %.1f v %.2f stop/contact/reopen %d%d%d final %.2f speed %.2f lateral %.2f\n",k,lane,speed,int(stopped),int(contact),int(reopened),c.distance-s,c.speed,c.lateral);
    Check(stopped && contact && reopened && c.distance>s+7.,"stop then pass");
}
}
int main(){
    Race r;
    for(unsigned seed=0;seed<24;++seed) {
        Init(r,seed);
        int blocks[2]{},warning[2]{};
        bool closed[2]{};
        for(int tick=0;tick<120*60;++tick) {
            r.StepPlayers(dt,{},255);
            for(int k=0;k<2;++k) {
                const auto& tr=r.train;
                if(tr.Warn(k)&&!tr.Closed(k))++warning[k];
                if(tr.Closed(k)&&!closed[k]) {
                    Check(warning[k]>300,"legible warning before train");
                    ++blocks[k];warning[k]=0;
                }
                closed[k]=tr.Closed(k);
                for(int j=0;j<Race::TrainState::Cars;++j) {
                    const auto v=rail::Sample(tr.lead-j*Race::TrainState::Spacing);
                    const auto p=rail::Sample(rail::Crossings[k][1]);
                    if(std::hypot(v.x-p.x,v.y-p.y)<18.)Check(tr.Closed(k),"crossing closed for every car");
                }
            }
        }
        Check(blocks[0]>=1 && blocks[1]>=1,"both crossings active");
    }
    for(int k:{0,1}) {
        const auto p=r.Sample(rail::Crossings[k][0]);
        const auto q=rail::Sample(rail::Crossings[k][1]);
        Check(std::hypot(p.x-q.x,p.y-q.y)<.4 && std::abs(p.z-q.z)<.45,"true road intersection");
        for(double lane:{-5.,0.,5.})for(double speed:{25.,50.,66.66})Crossing(k,lane,speed);
    }
    std::puts("PASS Kalimari: 24 seeds, 2 crossings, 4 units, synchronized warnings and 18 full stops with clean restart.");
}
