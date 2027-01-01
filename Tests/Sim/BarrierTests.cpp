// Compile with -I Source/PuchiKart/Sim, linking Race.cpp.
// Measure wall energy loss and real race progress with constant inputs.
#include "Race.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>

namespace {
constexpr double Dt=1./120.;
constexpr double Pi=3.141592653589793;
void Check(bool ok,const char* label) {
    if(!ok) {std::fprintf(stderr,"FAIL %s\n",label); std::exit(1);}
}
pk::Race Start(const std::string& name,double at,double side=0.) {
    pk::Race r;
    std::ifstream file("Content/Puchi/Tracks/"+name+".csv");
    std::string route((std::istreambuf_iterator<char>(file)),{});
    Check(r.LoadCsv(route.c_str()) && r.Start({},12) && r.surfaces.Active(),"circuit");
    r.autoShift=true;
    r.countdown=0.;
    for(int k=1;k<pk::Drivers;++k) r.cars[k].finished=true;
    auto& c=r.cars[0]; c.distance=at; c.lateral=side;
    r.StepPlayers(Dt,{},255);
    c.speed=50.; c.gear=4; c.verticalSpeed=c.speed*std::sin(c.bodyPitch);
    return r;
}
double Follow(const pk::Race& r) {
    const pk::Car& c=r.cars[0];
    const auto p=r.CarPose(0), aim=r.Sample(c.distance+std::clamp(.32*c.speed,6.,19.));
    return std::clamp(4.6*std::remainder(std::atan2(aim.y-p.y,aim.x-p.x)-c.heading,2.*Pi),-1.,1.);
}
double Progress(bool follow) {
    auto r=Start("Rocky",30.);
    auto& c=r.cars[0];
    std::array<pk::Input,pk::Drivers> in{};
    in[0].throttle=1.;
    int contacts=0;
    for(int j=0;j<120*120;++j) {
        if (follow) in[0].steer=Follow(r);
        r.StepPlayers(Dt,in,255);
        for(const auto& e:r.events) if (e.cue==pk::Cue::Contact && e.car==0) ++contacts;
    }
    std::printf("Rocky 120 s %-8s %.2f m, %.1f km/h mean, %d contacts, %d rescues\n",
        follow?"steer":"straight",c.distance-30.,(c.distance-30.)*.03,contacts,c.recoveries);
    return c.distance-30.;
}
double Impact(int angle) {
    auto r=Start("Rocky",2432.,4.35);
    auto& c=r.cars[0];
    c.heading+=angle*Pi/180.;
    std::array<pk::Input,pk::Drivers> in{};
    in[0].throttle=1.;
    for(int j=0;j<80;++j) {
        r.StepPlayers(Dt,in,255);
        if(c.impact<=0.)continue;
        const double contact=c.speed,entry=c.lateral;
        for(int k=0;k<24;++k) r.StepPlayers(Dt,in,255);
        std::printf("Rocky tunnel %2d deg, 180 km/h -> %.1f km/h at contact, %.3f m lateral retreat in 0.2 s\n",
                    angle,contact*3.6,entry-c.lateral);
        Check(contact<=50. && entry>=c.lateral, "no energy injection");
#ifndef PK11_REFERENCE
        Check(entry-c.lateral<.8,"bounded rebound");
#endif
        return contact;
    }
    std::fprintf(stderr,"No impact at %d degrees\n",angle);
    return -1.;
}
#ifndef PK11_REFERENCE
void FallAndRecover(const char* track,double s,int direction) {
    auto r=Start(track,s);
    auto& c=r.cars[0];
    Check(r.surfaces.Cliff(s,direction),"expected marked drop");
    c.heading+=direction*.75;
    r.Give(0,pk::Item::Gorra);
    r.Give(0,pk::Item::Buddha);
    std::array<pk::Input,pk::Drivers> in{};
    in[0].throttle=1.;
    in[0].use=true;
    double departure=s,low=0.;
    for(int j=0;j<140 && !c.recoveries;++j) {
        r.StepPlayers(Dt,in,255);
        if (!j) Check(!r.shots.empty(),"pre-fall projectile");
        in[0].use=c.falling;
        if (c.falling) {
            Check(r.shots.empty() && !c.buddha && !c.grounded && !c.finished,"no attacks during fall");
            low=std::max(low,c.groundZ-c.bodyZ);
        } else if (!c.recoveries) departure=c.distance;
    }
    std::printf("%s s=%.0f side %+d: drop %.2f m, exit %.2f m, return %.2f m\n",
                track,s,direction,low,departure,c.distance);
    Check(low>2. && c.recoveries==1 && c.grounded && !c.falling && c.distance<=departure,
          "recovery cannot award distance");
    in[0].use=false;
    const double reset=c.distance;
    for(int j=0;j<480;++j) {
        in[0].steer=Follow(r);
        r.StepPlayers(Dt,in,255);
    }
    Check(c.recoveries==1 && c.distance>reset+40.,"no repeat rescue");
}
void NoFreeProgress() {
    auto r=Start("Rocky",240.);
    auto& c=r.cars[0];
    c.distance=r.length*r.lapsToRun-.62;
    r.StepPlayers(Dt,{},255);
    Check(!c.finished,"stage before finish");
    c.grounded=false;c.gripBlend=0.; c.bodyZ+=2.5;c.verticalSpeed=-.2;
    r.StepPlayers(Dt,{},255);
    Check(!c.finished && c.distance>r.length*r.lapsToRun,"airborne finish awaits contact");
    r.ResetCar(0);
    Check(!c.finished && c.distance<r.length*r.lapsToRun,"no recovery through finish");
    auto b=Start("Canyon",1377.);
    auto& car=b.cars[0];
    car.grounded=false; car.gripBlend=0.;car.bodyZ-=1.5;car.verticalSpeed=-1.;
    b.StepPlayers(Dt,{},255);
    Check(car.falling && !car.grounded,"no upward snap when falling below road");
    b.ResetCar(0);
    Check(car.distance<1377. && car.grounded,"ground restore");
    std::puts("PASS airborne finish, manual recovery, failed landing");
}
#endif
}
int main() {
    const double drive=Progress(true),coast=Progress(false);
    const double glance=Impact(10),oblique=Impact(30),solid=Impact(60),square=Impact(90);
#ifdef PK11_REFERENCE
    Check(coast>drive*.8 && glance>oblique && oblique>solid && solid>square && square>10.,"legacy behaviour");
#else
    Check(drive>4400. && coast<drive*.77,"wall riding must be slower");
    NoFreeProgress();
    FallAndRecover("Canyon",2108.,1);
    FallAndRecover("Canyon",2852.,-1);
    FallAndRecover("Rocky",4222.,1);
    FallAndRecover("Rocky",5108.,-1);
    FallAndRecover("Rocky",1008.,-1);
    FallAndRecover("Castle",650.,-1);
    FallAndRecover("Castle",900.,1);
    FallAndRecover("Galaxy",484.,-1);
    FallAndRecover("Meteoro",632.,-1);
    FallAndRecover("Meteoro",532.,1);
    FallAndRecover("Banshee",806.,-1);
    FallAndRecover("Misty",1016.,1);
    Check(glance>oblique && oblique>solid && solid>square && square>=0. && square<3.,"progressive absorption");
#endif
    return 0;
}
