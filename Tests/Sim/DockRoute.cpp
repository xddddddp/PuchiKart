#include "../../Source/PuchiKart/Sim/Race.h"
#include <cmath>
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <string>
#include <iterator>
#include <array>
// Continuous steering and throttle only, including both merges.
bool TryDock(double kmh,double throttle,bool verbose) {
    std::ifstream file("Content/Puchi/Tracks/Misty.csv");
    std::string route((std::istreambuf_iterator<char>(file)),{});
    pk::Race r;
    if (!r.LoadCsv(route.c_str()) || !r.Start({},1)) return false;
    r.countdown=0; r.autoShift=true;
    std::array<pk::Input,8> inputs{};
    auto& c=r.cars[0];
    c.distance=869; c.lateral=0.;
    r.StepPlayers(1./120,inputs,255);
    c.gear=4; c.speed=kmh/3.6;
    const double a=-.15707963267948966;
    int count=0;
    double prevAir=0;
    for(int k=0;k<1100;++k) {
        const auto p=r.CarPose(0);
        const double x=(p.x+124.105)*cos(a)+(p.y-177.09)*sin(a);
        const double y=(p.y-177.09)*cos(a)-(p.x+124.105)*sin(a);
        const double theta=c.heading-a;
        double target=0.;
        if (x< -94) target=.067;
        else if (x< -70) target=atan2(2.2-y,-54-x);
        else if(x< -34) target=atan2(.9-y,-23-x);
        else if (x<28) target=atan2(-.07-y,50-x);
        else if (x<74) target=atan2(10.-y,96-x);
        else target=atan2(11.2-y,119-x);
        inputs[0].steer=std::clamp(4.8*(target-theta),-1.,1.);
        inputs[0].throttle=throttle;
        if(verbose && k%30==0) std::printf("s%.1f (%.1f, %.1f, %.1f) head %.2f steer %.2f kind %d speed %.0f air %.3f\n",c.distance,x,y,p.z,theta,inputs[0].steer,c.surfaceKind,c.speed*3.6,c.airTime);
        if (c.recoveries) break;
        if (prevAir>.18 && c.grounded) ++count;
        if (x>100 && c.grounded && c.surfaceKind==1 && count>=3) return true;
        if(x>112) break;
        prevAir=c.airTime;
        r.StepPlayers(1./120,inputs,255);
    }
    return false;
}
int main(){
    int errors=0;
    for(double v:{120.,135.,150.,165.,180.}) for(double gas:{.35,.6,1.}) {
        const bool ok=TryDock(v,gas, false);
        if (!ok) ++errors;
        std::printf("%.0f %.2f: %s\n",v,gas,ok?"OK":"FAIL");
    }
    return errors?1:0;
}
