// Link with Sim/Race.cpp. Uses explicit player input, no traffic, pickups or AI.
// Two cases at every station: miss a bend, or be sideswiped and recover.
#include "../../Source/PuchiKart/Sim/Race.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
namespace {
struct Results {
    int starts=0, rescues=0, repeated=0, impacts=0, suspended=0, stalled=0;
    void Add(const Results& b) {
        starts+=b.starts; rescues+=b.rescues; repeated+=b.repeated;
        impacts+=b.impacts; suspended+=b.suspended; stalled+=b.stalled;
    }
};
bool trial(const pk::Race& initial,double start,int side,double speed,Results& score,bool verbose) {
    pk::Race r=initial;
    std::array<pk::Input,pk::Drivers> input{};
    const double dt=1./120.;
    for (int k=0;k<pk::Drivers;++k) {
        auto& p=r.cars[k];
        p.distance=start+200.+8*k;
    }
    auto& c=r.cars[0];
    auto& other=r.cars[1];
    c.distance=start; c.lateral=side*(r.Sample(start).halfWidth-1.16);
    if (side) {
        other.distance=start; other.lateral=c.lateral-side*1.44;
    }
    r.StepPlayers(dt,input,255);
    c.speed=speed/3.6;
    c.verticalSpeed=c.speed*std::sin(c.bodyPitch);
    c.gear=4;
    if (side) {
        other.speed=c.speed; other.gear=4;
        other.heading+=side*.43;
        other.verticalSpeed=other.speed*std::sin(other.bodyPitch);
    }
    ++score.starts;
    bool struck=false,signposted=false;
    double longest=0.,away=0.;
    for (int tick=0;tick<300;++tick) {
        input[0].throttle=1.;
        if ((side && tick>=28) || c.recoveries) {
            const auto p=r.CarPose(0);
            const auto ahead=r.Sample(c.distance+std::max(7.,c.speed*.38));
            const double yaw=std::atan2(ahead.y-p.y,ahead.x-p.x);
            input[0].steer=std::clamp(std::remainder(yaw-c.heading,6.283185307179586)*3.4,-1.,1.);
        }
        r.StepPlayers(dt,input,255);
        if(c.falling && !signposted) {
            const auto s=std::fmod(c.distance,r.length);
            signposted=r.surfaces.Cliff(s,c.lateral>0.?1:-1);
        }
        for (const auto& e:r.events)
            if (e.cue==pk::Cue::Contact && e.car==0 && e.other==1) struck=true;
        if (!std::isfinite(c.distance+c.lateral+c.heading+c.speed+c.bodyZ)) return false;
        longest=std::max(longest,c.airTime);
        away=std::max(away,std::abs(c.lateral));
    }
    score.impacts+=int(struck);
    score.suspended+=int(longest>.55);
    // A legal rewind costs distance. Give a respawned kart another three
    // seconds of corrective input and require it to leave the recovery area.
    double at=start;
    if (c.recoveries || c.falling) {
        for(int k=0;k<100 && c.falling;++k) r.StepPlayers(dt,input,255);
        at=c.distance;
        for (int tick=0;tick<360;++tick) {
            const auto p=r.CarPose(0);
            const auto ahead=r.Sample(c.distance+std::max(7.,c.speed*.38));
            const double yaw=std::atan2(ahead.y-p.y,ahead.x-p.x);
            input[0].steer=std::clamp(std::remainder(yaw-c.heading,6.283185307179586)*3.4,-1.,1.);
            r.StepPlayers(dt,input,255);
        }
        if (c.falling || c.recoveries>1 || !signposted) return false;
        score.stalled+=int(c.distance<at+12.);
    } else score.stalled+=int(c.distance<start+12.);
    score.repeated+=int(c.recoveries>1);
    score.rescues+=int(c.recoveries>0);
    if ((verbose && c.recoveries>0) || c.distance<at+12.)
        std::printf("  init %.1f %.0f side %+d fall %d airborne %.2f progress %.1f max offset %.1f from %.2f speed %.2f slip %.2f\n",
            start,speed,side,c.recoveries,longest,c.distance-start,away,at-start,c.speed,c.slip);
    return true;
}
}
int main(int argc,char** argv) {
    const bool fleet=argc>1 && std::string(argv[1])=="--fleet";
    const bool single=argc>1 && !fleet;
    const pk::Build garage[]={
        {false,8,6,5,7,5,7,2.226,1.282}, {false,6,8,7,6,6,6,2.352,1.240},
        {false,5,9,6,5,7,7,2.478,1.300}, {true,9,7,3,6,4,9,1.785,.885},
        {false,7,5,8,8,8,4,2.184,1.091}, {false,8,8,7,6,6,7,2.226,1.553},
        {true,9,9,4,8,6,9,1.865,.86}, {false,7,8,7,5,6,7,1.73,1.384},
        {true,8,7,3,8,6,8,1.89,1.003}
    };
    static_assert(std::size(garage)==pk::VehicleCount,"Garage changed");
    Results total[2];
    std::printf("%s\n",fleet?"Fleet, rotating all nine vehicles at 180 and 238 km/h":"Reference setup at 150 and 220 km/h");
    for (const std::string name:{"Canyon","Rocky","Turnpike","Misty","Banshee","Castle","Chavoltepec","Galaxy","Meteoro","Chorros","Kalimari","London"}) {
        if(single && name!=argv[1])continue;
        std::ifstream f("Content/Puchi/Tracks/"+name+".csv");
        std::string route((std::istreambuf_iterator<char>(f)),{});
        std::array<pk::Race,pk::VehicleCount> initial;
        for(int k=0;k<(fleet?pk::VehicleCount:1);++k) {
            std::array<pk::Build,pk::Drivers> grid{};
            if(fleet) {
                pk::Build b=pk::TuneBuild(garage[k],k==6?16:k,k);
                b.length*=69./84.; b.width*=69./84.;
                grid[0]=b;
            }
            auto& r=initial[k];
            if (!r.LoadCsv(route.c_str()) || !r.Start(grid,83) || !r.surfaces.Active()) return 2;
            r.autoShift=true; r.countdown=0.;
        }
        Results map[2];
        int round=0;
        const double speeds[]={fleet?180.:150.,fleet?238.:220.};
        for (double pos=fleet?4.:17.;pos<initial[0].length;pos+=fleet?19.:73.) {
            const auto& r=initial[fleet?round%pk::VehicleCount:0];
            for(double kmh:speeds) for(int side:{0,-1,1})
                if(!trial(r,pos,side,kmh,map[side!=0],single)) {
                    std::fprintf(stderr,"Failed %s %.2f m at %.0f km/h side %d\n",name.c_str(),pos,kmh,side);
                    return 3;
                }
            ++round;
        }
        std::printf("%-13s straight %3d/%3d rescued, side hits %3d/%3d rescued, %3d contacts, %3d stalled\n",
            name.c_str(),map[0].rescues,map[0].starts,map[1].rescues,map[1].starts,
            map[1].impacts,map[0].stalled+map[1].stalled);
        for(int i=0;i<2;++i)total[i].Add(map[i]);
    }
    int status=0;
    for(int i=0;i<2;++i) {
        const auto& s=total[i];
        std::printf("%s: %d runs, %d rescues, %d repeated, %d prolonged flight, %d stalled, %d contacts.\n",
            i?"Impact":"Straight",s.starts,s.rescues,s.repeated,s.suspended,s.stalled,s.impacts);
        if(!s.starts || (i && s.impacts*10<s.starts*9))status=4;
        if(s.repeated || s.stalled || (i && s.rescues*100>s.starts) ||
           (!i && s.rescues*20>s.starts))status=5;
    }
    return status;
}
