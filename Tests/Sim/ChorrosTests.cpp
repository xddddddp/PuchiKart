// Run from the project folder. Compile together with Source/PuchiKart/Sim/Race.cpp.
#include "../../Source/PuchiKart/Sim/Race.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
namespace {
void Check(bool ok,const char* test) {
    if(!ok) { std::fprintf(stderr,"FAIL: %s\n",test); std::exit(1); }
}
constexpr double step=1./120.;
void Init(pk::Race& r,unsigned seed) {
    static const auto source=[] {
        std::ifstream f("Content/Puchi/Tracks/Chorros.csv");
        return std::string(std::istreambuf_iterator<char>(f),{});
    }();
    Check(r.LoadCsv(source.c_str()),"Chorros.csv");
    r.trafficEnabled=true;
    Check(r.Start({},seed) && r.chorros && r.surfaces.Rainy(),"circuit, rain and traffic");
    r.countdown=0.;
}
void Place(pk::Race& r,int slot,double d,double side,double speed=0.) {
    auto& c=r.cars[slot];
    c.distance=d;c.lateral=side;
    const auto p=r.Sample(d,side);
    c.heading=p.yaw;c.bodyPitch=p.pitch;
    c.bodyZ=c.groundZ=p.z;c.grounded=true;c.gear=4;c.speed=speed;
}
void Hazards(unsigned seed) {
    pk::Race r;
    Init(r,seed);
    const auto& event=r.rockSlide;
    Check(event.lane>=4.5 && event.lane<=5.1 && std::abs(event.progress-.76*r.length)<6.,"Tadisa right lane");
    Check(event.trigger>r.length && event.trigger<r.length+event.progress-124.,"approach warning");
    int cones=0,left=0,right=0;
    for(const auto& t:r.traffic) {
        if(!t.model) { ++cones; Check(std::abs(t.distance-event.progress)>90.,"clear escape at rock"); }
        if(t.speed<0. && t.lateral<0.)++left;
        if(t.speed>0. && t.lateral>0.)++right;
    }
    Check(left>=6 && left==right && cones==15,"two-way staggered traffic and cones");
    const double before=r.traffic.front().distance;
    Place(r,3,event.progress,0.);
    r.StepPlayers(step,{},255);
    Check(event.age<0. && r.traffic.front().distance<before,"first lap clear, oncoming traffic advances");
    Place(r,3,event.trigger+.1,0.);
    r.StepPlayers(step,{},255);
    Check(event.age==0. && !event.Active() && r.traffic.back().cooldown>0.,"any leader triggers on lap two");
    for(int tick=0;tick<142;++tick) {
        Check(!event.Active(),"no contact before landing");
        r.StepPlayers(step,{},255);
        for(const auto& t:r.traffic) if(t.speed>0. && std::abs(t.distance-event.progress)<5.)
            Check(t.lateral+t.width*.5<event.lane-1.65,"civilian bypass");
    }
    Check(event.Active() && r.traffic.back().cooldown==0.,"rock landed");
    // Isolate the direct impact and compare with the unobstructed middle lane.
    r.traffic.erase(r.traffic.begin(),r.traffic.end()-1);
    Place(r,0,2.*r.length+event.progress-2.5,event.lane,47.);
    bool hit=false;
    for(int k=0;k<24;++k) {
        r.StepPlayers(step,{},255);
        for(const auto& e:r.events) if(e.cue==pk::Cue::Contact && e.car==0 && e.other==-3) hit=true;
    }
    const auto& c=r.cars[0];
    Check(hit && c.gear==4 && c.speed>40. && c.stun==0. && c.recoveries==0 && c.lateral<3.,
        "lap three: deflection with no traffic penalty");
    Place(r,2,2.*r.length+event.progress-2.3,0.,45.);
    for(int k=0;k<24;++k) {
        r.StepPlayers(step,{},255);
        for (const auto& e:r.events) Check(e.car!=2 || e.other!=-3,"free centre lane");
    }
    Check(event.Active() && r.cars[2].recoveries==0,"stays in place");
    const double old=event.trigger;
    Check(r.Start({},seed) && event.age<0. && event.trigger==old,"new heat clears the rock");
}
}
int main(){
    for(unsigned seed=0;seed<128;++seed) Hazards(seed);
    pk::Race a,b;
    Init(a,15);Init(b,16);
    Check(a.rockSlide.trigger!=b.rockSlide.trigger && a.rockSlide.lane!=b.rockSlide.lane,"variation between seeds");
    std::puts("PASS: Chorros, 128 seeds, rain, two-way traffic, cones, lap-two trigger, falling and persistent rock, impact without stun, clear centre lane and restart.");
}
