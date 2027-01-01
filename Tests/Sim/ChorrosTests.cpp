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
    Check(event.lane>=4.38 && event.lane<=4.49 && std::abs(event.progress-.76*r.length)<6.,"Tadisa right lane");
    Check(event.trigger>r.length && event.trigger<r.length+event.progress-105.,"approach warning");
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
    Place(r,3,r.length+.5,0.);
    for(int tick=0;tick<3600;++tick)r.StepPlayers(step,{},255);
    for(const auto& vehicle:r.traffic)
        if(vehicle.model>0 && vehicle.model<4) Check(std::abs(vehicle.distance-event.progress)>140.,"traffic stopped outside diversion");
    Place(r,3,event.trigger+.1,0.);
    r.StepPlayers(step,{},255);
    Check(event.age==0. && !event.Active() && r.traffic.back().cooldown>0. && r.HazardAhead(event.trigger)>100.,
        "any leader triggers 106-119 m in advance on lap two");
    const auto& rock=r.traffic[r.traffic.size()-2];
    const auto& centre=r.traffic.back();
    for(int tick=0;tick<142;++tick) {
        Check(!event.Active() && rock.cooldown>0. && centre.cooldown>0.,"no contact before landing");
        r.StepPlayers(step,{},255);
    }
    Check(event.Active() && rock.cooldown==0. && centre.cooldown>0.,"right fragment lands first");
    for(int tick=0;tick<24;++tick)r.StepPlayers(step,{},255);
    Check(centre.cooldown==0. && rock.lateral-rock.width*.5<centre.lateral+centre.width*.5,"two contiguous boulders");
    Check(centre.lateral-centre.width*.5>=-2.32,"entire left lane stays clear");
    for(double lane:{4.6,0.,-4.6}) {
        auto copy=r;
        Place(copy,0,2.*copy.length+event.progress-8.,lane,46.);
        bool hit=false;
        const auto& c=copy.cars[0];
        double last=c.lateral;
        for(int k=0;k<240;++k) {
            copy.StepPlayers(step,{},255);
            for(const auto& e:copy.events) if(e.cue==pk::Cue::Contact && e.car==0 && e.other==-3) hit=true;
            Check(c.recoveries==0 && c.stun==0. && c.gear==4,"simple collision without stun or downshift");
            Check(std::abs(last-c.lateral)<.25,"no lateral teleport");
            if(std::abs(c.distance-2.*copy.length-event.progress-1.4)<2.41)
                Check(c.lateral< -2.2,"never pass through the middle fragment");
            last=c.lateral;
            if(c.distance>2.*copy.length+event.progress+8.)break;
        }
        Check(hit==(lane>=0.),"two blocked lanes, clear left");
        if(c.distance<=2.*copy.length+event.progress+7.)
            std::fprintf(stderr,"seed %u lane %.1f position %.4f side %.4f speed %.3f heading %.3f\n",seed,lane,c.distance-2.*copy.length-event.progress,c.lateral,c.speed,c.heading);
        Check(c.distance>2.*copy.length+event.progress+7.,"forward passage after impact");
    }
    const double old=event.trigger;
    Check(r.Start({},seed) && event.age<0. && event.trigger==old,"new heat clears the rock");
}
}
int main(){
    for(unsigned seed=0;seed<128;++seed) Hazards(seed);
    pk::Race a,b;
    Init(a,15);Init(b,16);
    Check(a.rockSlide.trigger!=b.rockSlide.trigger && a.rockSlide.lane!=b.rockSlide.lane,"variation between seeds");
    std::puts("PASS: Chorros, 128 seeds, rain, two-way traffic, cones, lap-two trigger, falling and persistent rock, impact without stun, two blocked lanes, clear left lane and restart.");
}
