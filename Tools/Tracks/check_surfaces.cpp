// C++17 regression checks for world-facing suspension contacts. Run from the project root.
#include "../../Source/PuchiKart/Sim/Race.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>

using pk::Race;
using pk::SurfaceHit;

namespace {
void Check(bool ok,const char* what) {
    if (!ok) { std::fprintf(stderr,"FAILED: %s\n",what); std::exit(1); }
}
Race Start(const char* name) {
    std::ifstream file(std::string("Content/Puchi/Tracks/")+name+".csv");
    std::string csv((std::istreambuf_iterator<char>(file)),{});
    Race r;
    Check(r.LoadCsv(csv.c_str()) && r.Start({},37) && r.surfaces.Active(),name);
    r.countdown=0;
    return r;
}
SurfaceHit Lane(const Race& r, double s,double lateral) {
    const pk::Pose q=r.Sample(s,lateral);
    return r.surfaces.Query(q.x,q.y,q.z,s,lateral,q.z,q.halfWidth);
}
struct Sample {
    double s,side;
    SurfaceHit hit;
};
Sample At(const Race& r,double x,double y,double lo,double hi) {
    double best=1e12,station=0,lateral=0;
    for(double s=lo;s<hi;s+=.25) {
        const pk::Pose p=r.Sample(s);
        const double dx=x-p.x,dy=y-p.y;
        const double dist=dx*dx+dy*dy;
        if(dist<best) {
            station=s; best=dist;
            lateral=dy*std::cos(p.yaw)-dx*std::sin(p.yaw);
        }
    }
    const auto p=r.Sample(station);
    return {station,lateral,r.surfaces.Query(x,y,p.z,station,lateral,p.z,p.halfWidth)};
}
struct XY { double x,y; };
XY Dock(double x,double y) {
    const double a=-.15707963267948966;
    return {-124.105+x*std::cos(a)-y*std::sin(a),177.09+x*std::sin(a)+y*std::cos(a)};
}
template<int N>
void Span(const char* name,const XY(&coordinates)[N],double from,double to,int gaps=0) {
    Race r=Start(name);
    double largestStep=0,prior=0,gapLength=0;
    int cuts=0,probes=0;
    bool supported=true;
    for(int i=1;i<N;i++) {
        const auto a=coordinates[i-1],b=coordinates[i];
        const double len=std::hypot(b.x-a.x,b.y-a.y);
        for(double u=0;u<1;u+=.12/len) {
            const double x=a.x+(b.x-a.x)*u,y=a.y+(b.y-a.y)*u;
            const auto q=At(r,x,y,from,to);
            Check(!q.hit.wall,"guard across branch");
            if(q.hit.solid && supported && probes) largestStep=std::max(largestStep,std::abs(q.hit.z-prior));
            if(!q.hit.solid && supported) {
                std::printf("  %s gap at %.2f,%.2f s %.1f d %.1f\n",name,x,y,q.s,q.side);
                ++cuts;
            }
            if(!q.hit.solid) gapLength+=.12;
            supported=q.hit.solid;
            ++probes;
            prior=q.hit.z;
        }
    }
    std::printf("%s branch %d probes, gaps=%d, unsupported=%.2f m, highest seam %.3f m\n",name,probes,cuts,gapLength,largestStep);
    Check(cuts==gaps && supported,"unexpected gap");
    Check(largestStep<.36,"step too high");
}
void RunFlight(const char* name,double start,double lateral,double yaw,double speed,double duration,int minJumps) {
    Race r=Start(name);
    auto& c=r.cars[0];
    c.distance=start;
    c.lateral=lateral;
    c.gear=4;
    std::array<pk::Input, pk::Drivers> input{};
    r.StepPlayers(1./120,input,0xff);
    c.speed=speed/3.6;
    c.heading=yaw;
    input[0].throttle=.44;
    bool down=true;
    double flight=0,longest=0;
    int count=0;
    for(int tick=0; tick<int(120*duration); ++tick) {
        r.StepPlayers(1./120,input,0xff);
        if(!c.grounded) flight+=1./120;
        if(!down && c.grounded && flight>.10) {
            longest=std::max(longest,flight);
            ++count;
        }
        if(c.grounded) flight=0;
        down=c.grounded;
    }
    std::printf("%s %.0f km/h | jumps %d longest %.3f s, recovered %d, end %.2f d=%.2f, airborne %.3f\n",
        name,speed,count,longest,c.recoveries,c.distance,c.lateral,flight);
    Check(!c.recoveries && count>=minJumps && flight<.05,"failed landing");
}
// Single controlled kart. Launch from the main road and use steering only to
// reach the optional deck, cross both islands and rejoin the same lap.
void DockFromCenter(double speed) {
    auto r=Start("Misty");
    auto& c=r.cars[0];
    c.distance=868.;
    c.lateral=0;
    c.gear=4;
    c.speed=speed/3.6;
    std::array<pk::Input,pk::Drivers> inputs{};
    r.StepPlayers(1./120,inputs,0xff);
    const XY keys[]={{-110,5.2},{-89,8.},{-58,2.8},{-35,2.3},{0,.45},{26,-.9},{55,2.1},{76,6.},{102,13.},{133,8.}};
    constexpr double angle=-.15707963267948966;
    int jumps=0;
    double flight=0.;
    for(int tick=0;tick<1000;++tick) {
        const auto p=r.CarPose(0);
        const double x=std::cos(angle)*(p.x+124.105)+std::sin(angle)*(p.y-177.09);
        if (x>104 || c.recoveries) break;
        const double ahead=x+17. + (x>28. ? .10*c.speed : 0.);
        int i=0;
        while (i+2<int(std::size(keys)) && keys[i+1].x<ahead) ++i;
        const double t=(ahead-keys[i].x)/(keys[i+1].x-keys[i].x);
        const auto goal=Dock(ahead, keys[i].y+(keys[i+1].y-keys[i].y)*t);
        const double error=std::remainder(std::atan2(goal.y-p.y,goal.x-p.x)-c.heading,6.283185307179586);
        inputs[0].throttle=.46;
        inputs[0].steer=std::clamp(error*2.25-.56*c.steer,-1.,1.);
        r.StepPlayers(1./120,inputs,0xff);
        if (!c.grounded) flight+=1./120;
        else {
            if (flight>.2) ++jumps;
            flight=0.;
        }
    }
    std::printf("Dock entry %.0f km/h, jumps %d, s %.2f, side %.2f, recoveries %d\n",speed,jumps,c.distance,c.lateral,c.recoveries);
    Check(!c.recoveries && c.distance>1072. && std::abs(c.lateral)<6.4 && jumps==3 && flight<.05,"dock rejoin");
}
// Drive through the raised P6 branch and aim for its receiving lane using only
// the same throttle, brake and steering inputs a human pilot can send.
void BridgeFromCenter(double speed) {
    auto r=Start("Chavoltepec");
    auto& c=r.cars[0];
    c.distance=982.;
    c.lateral=0;
    c.gear=4;
    c.speed=speed/3.6;
    std::array<pk::Input,pk::Drivers> inputs{};
    r.StepPlayers(1./120,inputs,0xff);
    const XY keys[]={{-98,75},{-91,68},{-80,62},{-69,61},{-56,63},{-44,65},{-32,62},{-22,56},{-13,46},
                     {-7,34},{-4.7,24},{-4.,14},{-4.,0},{-4.,-15},{-5.,-30},{-5.,-52},{-9.,-75}};
    int k=0;
    double longest=0.,flight=0.;
    for(int tick=0;tick<1300;++tick) {
        const auto p=r.CarPose(0);
        if (p.y< -42. || c.recoveries) break;
        auto dist=[&p](XY v){return std::hypot(p.x-v.x,p.y-v.y);};
        while(k+2<int(std::size(keys)) && dist(keys[k+1])<dist(keys[k])) ++k;
        int j=k;
        while(j+1<int(std::size(keys)) && dist(keys[j])<24.) ++j;
        const auto goal=keys[j];
        const double error=std::remainder(std::atan2(goal.y-p.y,goal.x-p.x)-c.heading,6.283185307179586);
        inputs[0].throttle=p.x< -18. ? 0. : 1.;
        inputs[0].brake=p.x< -45. ? std::clamp(.25*(c.speed-29.),0.,1.) : 0.;
        inputs[0].steer=std::clamp(error*3.15-.20*c.steer,-1.,1.);
        r.StepPlayers(1./120,inputs,0xff);
        if (!c.grounded) flight+=1./120;
        else {
            longest=std::max(longest,flight);
            flight=0.;
        }
    }
    std::printf("Bridge entry %.0f km/h, longest flight %.3f, s %.2f, side %.2f, recoveries %d, waypoint %d\n",speed,longest,c.distance,c.lateral,c.recoveries,k);
    Check(!c.recoveries && c.distance>1110. && std::abs(c.lateral)<7.2 && longest>.65 && flight<.05,"P6 rejoin");
}
void Flights() {
    for(double speed:{120.,150.,180.}) {
        const auto road=Start("Chavoltepec");
        const auto lip=At(road,-3.7,18.,1040,1122);
        Check(lip.hit.solid && lip.hit.custom,"P6");
        RunFlight("Chavoltepec",lip.s,lip.side,-1.57079632679,speed,18./(speed/3.6)+1.33,1);
        RunFlight("Banshee",1086.,0.,2.35619449019,speed,19./(speed/3.6)+.82,1);
    }
    for(double speed:{120.,150.,180.}) {
        const auto road=Start("Misty");
        const auto start=Dock(-50.,1.);
        const auto lip=At(road,start.x,start.y,885,940);
        Check(lip.hit.solid && lip.hit.custom,"dock entrance");
        RunFlight("Misty",lip.s,lip.side,-.17108,speed,128./(speed/3.6),3);
    }
}
void London() {
    auto base=Start("London");
    Check(base.surfaces.IsLondon() && base.surfaces.Rainy(),"London wet profile");
    Check(base.surfaces.WaterFilm(.92)<.5 && base.surfaces.WaterFilm(.38)==1.,
          "bridge arches keep out rain");
    int count=0;
    for (double start:{192.,392.,792.,1508.,1956.,1114.,2336.}) {
        const bool bridge=start==1114. || start==2336.;
        for(int side:{-1,1}) {
            if (!bridge && side!=(start==392. ? -1:1)) continue;
            const double width=base.Sample(start).halfWidth;
            const double limit=base.surfaces.Obstacle(start,side,width,0.,0.);
            Check(bridge ? limit==width : limit<=width+2.5,"measured building or rail");
            for(double speed:{95.,180.,240.}) {
                auto r=base;
                auto& c=r.cars[0];
                for(int k=1;k<pk::Drivers;++k)r.cars[k].finished=true;
                c.distance=start;
                c.lateral=side*(limit-1.45);
                r.StepPlayers(1./120.,{},255);
                c.heading=r.Sample(c.distance).yaw+side*.74;
                c.speed=speed/3.6;
                c.gear=4;
                c.verticalSpeed=c.speed*std::sin(c.bodyPitch);
                bool contact=false;
                for (int j=0;j<36;++j) {
                    r.StepPlayers(1./120.,{},255);
                    contact=contact||c.impact>0.;
                    const auto p=r.Sample(c.distance);
                    const double wall=r.surfaces.Obstacle(c.distance,side,p.halfWidth,c.lateral,c.bodyZ-p.z);
                    Check(side*c.lateral<wall && !c.falling && !c.recoveries, "London containment");
                }
                Check(contact && c.speed<speed/3.6 && c.grounded,"London speed loss, no hovering");
                ++count;
            }
        }
    }
    std::printf("London %d facade and bridge impacts at 95/180/240 km/h, terrain contact and speed loss OK\n",count);
}
void Ramp(const char* name,double s,double side) {
    const auto r=Start(name);
    const auto h=Lane(r,s,side),safe=Lane(r,s,-side);
    Check(h.solid && !h.ramp && !h.custom && std::abs(h.z-safe.z)<.05 && !safe.ramp && safe.solid,"no artificial ramp");
}
}
int main() {
    London();
    for(int side:{-1,1}) {
        const auto canyon=Start("Canyon");
        Check(canyon.surfaces.Obstacle(2742,side,5.2,side*5.,0.)>=5.2,"guarded bridge");
        Check(canyon.surfaces.Obstacle(356,1,5.2,5.,0.)>=5.2,"cliff side protected");
        Check(canyon.surfaces.Obstacle(356,-1,5.2,-9.,-1.6)==0.,"no snap during fall");
        for(const char* map:{"Canyon","Rocky"}) {
            const bool cliff=std::string(map)=="Canyon";
            if (cliff && side==1) continue;
            auto r=Start(map);
            auto& car=r.cars[0];
            car.distance=cliff?356.:2432.;
            car.lateral=side*(cliff?5.7:4.25);
            r.StepPlayers(1./120.,{},255);
            car.speed=36.;
            car.gear=4;
            car.heading=r.Sample(car.distance).yaw+side*.62;
            bool contact=false;
            for (int j=0;j<20;++j) {
                r.StepPlayers(1./120.,{},255);
                const auto road=r.Sample(car.distance);
                const double face=r.surfaces.Obstacle(car.distance,side,road.halfWidth,car.lateral,car.bodyZ-road.z);
                Check(face>0. && std::abs(car.lateral)<face && !car.recoveries,"rock or tunnel containment");
                contact=contact || car.impact>0.;
            }
            Check(contact && car.speed>10.,"solid wall absorbs only the normal velocity");
            std::printf("%s side %+d: contact with solid geometry and forward motion OK\n",map,side);
        }
    }
    for(const char* name:{"Banshee","Canyon","Castle","Chavoltepec","Galaxy","Meteoro","Misty","Rocky","Turnpike","Chorros","Kalimari","London"}) {
        auto r=Start(name);
        int misses=0,open=0,guards=0,protectedSamples=0,total=0;
        for(double s=0;s<r.length;s+=.25) {
            const auto p=r.Sample(s);
            auto center=Lane(r,s,0);
            if (!center.solid) ++misses;
            for(int side:{-1,1}) {
                const auto h=Lane(r,s,side*(p.halfWidth+.65));
                ++total;
                if (h.wall) ++guards;
                const double limit=r.surfaces.Obstacle(s,side,p.halfWidth,side*p.halfWidth,0.);
                if(limit>0.) ++protectedSamples;
                Check(limit==0. || limit>=p.halfWidth,"full road width");
                if (h.wall) Check(limit==p.halfWidth,"rail collision mismatch");
                if(r.surfaces.Cliff(s,side)) Check(limit==0. && !h.solid && !h.wall,"marked fall must be open");
                if (h.solid) ++open;
                Check(h.wall == r.surfaces.Wall(s,side),"wall agreement");
                Check(!Lane(r,s,side*125.).solid,"infinite road");
            }
        }
        std::printf("%-13s %.3f m, missing center %.2f m, patches %d, extra edges %.1f%%, visible rail %.2f%%, colliders %.2f%%\n",
            name,r.length,misses*.25,int(r.surfaces.Patches().size()),open*100./total,guards*100./total,protectedSamples*100./total);
        Check(protectedSamples>=total*.97 && guards<total*.4,"guard coverage");
        if(std::string(name)=="Canyon")Check(guards>0,"canyon rails");
        Check(misses==0 || (std::string(name)=="Banshee" && misses<=4),"missing center");
    }
    const auto rocky=Start("Rocky");
    for(double s:{1020.,4876.,5136.}) {
        const double b=(Lane(rocky,s,2.5).z-Lane(rocky,s,-2.5).z)/5;
        Check(b>.04 && b<.088, "bank gradient");
        Check(std::abs(rocky.surfaces.Raise(s,1.)-b)<.00001,"bank render/simulation");
    }
    pk::SurfaceMap unknown;
    Check(!unknown.Identify(0.,0.,0.) && !unknown.Active(),"synthetic course");
    Check(!unknown.Query(0.,0.,0.,0.,99.,0.,4.).solid,"synthetic track limits");
    Ramp("Meteoro",501,-3.);
    Ramp("Castle",657,-3.);
    Ramp("Castle",908,3.);
    Ramp("Canyon",166,3.);
    const XY dock[]={Dock(-90,8),Dock(-58,2),Dock(-35,1.7),Dock(0,0),Dock(25,-2),Dock(55,1),Dock(75,5),Dock(100,12)};
    Span("Misty",dock,870,1100,3);
    const XY bridge[]={{-97,70},{-73,60},{-69,60},{-65,61},{-53,65},{-43,65},{-30,61},{-21,55},{-13,46},{-7,34},{-4,20},{-3.7,1}};
    Span("Chavoltepec",bridge,963,1140);
    const XY star[]={{-145,-31},{-152,-15},{-156,0},{-158.4,24.4},{-156.3,38.1},{-154,52.5},{-151.9,66.4},{-149,80.6},{-139,90},{-131.5,94.5},{-121,99}};
    Span("Galaxy",star,754,949);
    const XY gravel[]={{668.7,526.5},{670.7,519.5},{677.9,496},{681.,488.}};
    Span("Rocky",gravel,5390,5520);
    const auto highway=Start("Turnpike");
    Check(Lane(highway,435,8.4).solid && !Lane(highway,435,9.5).solid,"Turnpike guard stops access to paving behind wall");
    Check(highway.surfaces.Obstacle(435,1,8.,8.,0.)==8.5,"Turnpike physical rail");
    const auto grass=Start("Chavoltepec");
    const auto grassHit=Lane(grass,432,grass.Sample(432).halfWidth+1.);
    Check(grassHit.solid && grassHit.kind==5 && grassHit.grip<1. && grassHit.drag>0.,"grass slows rather than drops");
    const auto chorros=Start("Chorros");
    Check(chorros.surfaces.IsChorros() && chorros.surfaces.Rainy(),"Chorros wet profile");
    for (double s=0.;s<chorros.length;s+=1.) {
        const double width=chorros.Sample(s).halfWidth;
        Check(std::abs(chorros.surfaces.Obstacle(s,-1,width,-width,0.)-7.15)<.001,"left rail");
        Check(std::abs(chorros.surfaces.Obstacle(s,+1,width,width,0.)-7.30)<.001,"right mountain");
    }
    Flights();
    for(double speed:{120.,150.,180.}) DockFromCenter(speed);
    for(double speed:{120.,150.,180.}) BridgeFromCenter(speed);
    std::puts("All terrain checks passed.");
}
