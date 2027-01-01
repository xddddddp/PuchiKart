// Build with Sim/Race.cpp, run from the PuchiKart project directory.
// Optional first argument: existing output directory for the two 120 Hz CSVs.
#include "../../Source/PuchiKart/Sim/Race.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {
using Controls = std::array<pk::Input,pk::Drivers>;
constexpr unsigned All = (1u << pk::Drivers) - 1u;
constexpr int Hz = 120, Ticks = 384;
constexpr double Dt = 1. / Hz;
constexpr double Entry = 790., Speed = 150. / 3.6;

void Require(bool ok, const char* label) {
    if (!ok) { std::fprintf(stderr,"FAIL: %s\n",label); std::exit(1); }
}

pk::Race Setup(const std::string& map, int overrideWet, double position, double lane) {
    std::ifstream file("Content/Puchi/Tracks/"+map+".csv");
    std::string csv((std::istreambuf_iterator<char>(file)),{});
    pk::Race race;
    Require(race.LoadCsv(csv.c_str()),"route");
    race.wetOverride=overrideWet;
    // Subaru in Wild Wing, game-scale dimensions, no draught, traffic or pickups.
    std::array<pk::Build,pk::Drivers> grid{};
    constexpr double scale=69./84.;
    grid[0]=pk::TuneBuild({false,6,8,7,6,6,6,2.352*scale,1.24*scale},21,1);
    Require(race.Start(grid,17) && race.surfaces.Active(),"known course");
    race.countdown=0.;
    race.autoShift=true;
    auto& kart=race.cars[0];
    kart.distance=position;
    kart.lateral=lane;
    race.StepPlayers(Dt,{},All);
    kart.speed=Speed;
    kart.gear=4;
    return race;
}

// Command edges fall on a 1/6-s boundary, representable at 30, 120 and
// 144 frames/s. The replay never reads either car to decide how to steer.
Controls Command(int tick) {
    Controls input{};
    input[0].throttle=.82;
    input[0].steer=tick<20?-.56:tick<180?-.315:tick<200?-.12:tick<220?.125:0.;
    return input;
}

struct Sample {
    pk::Pose pose;
    pk::Car car;
    pk::Input command;
};

std::vector<Sample> Corner(int weather) {
    auto race=Setup("Turnpike",weather,Entry,-1.35);
    std::vector<Sample> log;
    for (int k=0;k<=Ticks;++k) {
        const auto controls=Command(k);
        log.push_back({race.CarPose(0),race.cars[0],controls[0]});
        if (k<Ticks) race.StepPlayers(Dt,controls,All);
    }
    return log;
}

void Export(const std::string& path, const std::vector<Sample>& log) {
    std::FILE* out=std::fopen(path.c_str(),"w");
    Require(out!=nullptr,"output directory");
    std::fprintf(out,"t,i,x,y,z,v,yaw,h,pitch,s,l,vz,gas,steer,gear,drift,charge,boost,airtime,grip,shock,hop,kind,reset,hit,lean,ground,wetness,command\n");
    int k=0;
    for (const auto& row:log) {
        const auto& c=row.car;
        const auto& p=row.pose;
        std::fprintf(out,"%.7f,0,%.6f,%.6f,%.6f,%.5f,%.6f,%.6f,%.6f,%.5f,%.5f,%.4f,%.4f,%.5f,%d,%.4f,%.5f,%.5f,%.5f,%.4f,%.4f,%.4f,%d,%d,0,%.4f,%.4f,%.6f,%.5f\n",
            k++*Dt,p.x,p.y,p.z,3.6*c.speed,p.yaw,c.heading,p.pitch,c.distance,c.lateral,c.verticalSpeed,row.command.throttle,
            c.steer,c.gear,c.driftBlend,c.driftCharge,c.boost,c.airTime,c.gripBlend,c.compression,c.hop,c.surfaceKind,
            c.recoveries,c.lean,c.groundZ,c.wetness,row.command.steer);
    }
    const bool written=std::ferror(out)==0;
    Require(std::fclose(out)==0 && written,"write CSV");
}

void Replay(const std::vector<Sample>& expected, int weather, int fps) {
    auto race=Setup("Turnpike",weather,Entry,-1.35);
    // Sample at the end of every 1/6-second input window.
    for(int segment=0;segment<Ticks/20;++segment) {
        auto input=Command(segment*20);
        for(int j=0;j<fps/6;++j) race.StepPlayers(1./fps,input,All);
        const auto& ref=expected[(segment+1)*20];
        const auto p=race.CarPose(0);
        const auto& c=race.cars[0];
        Require(p.x==ref.pose.x && p.y==ref.pose.y && p.z==ref.pose.z && c.speed==ref.car.speed &&
                c.heading==ref.car.heading && c.wetness==ref.car.wetness,"fixed-step replay differs");
    }
}

void Straight() {
    auto dry=Setup("Turnpike",0,80.,0.);
    auto wet=Setup("Turnpike",1,80.,0.);
    Controls controls{};
    controls[0].throttle=1.;
    for(int n=0;n<Hz*3;++n) {
        dry.StepPlayers(Dt,controls,All);
        wet.StepPlayers(Dt,controls,All);
    }
    const auto& a=dry.cars[0]; const auto& b=wet.cars[0];
    std::printf("Straight 3 s: %.3f / %.3f km/h, lateral difference %.4f m\n",
        a.speed*3.6,b.speed*3.6,b.lateral-a.lateral);
    Require(a.speed>Speed && b.speed>Speed && std::abs(a.speed-b.speed)<.05,"top speed is preserved");
    Require(std::abs(a.lateral-b.lateral)<.01 && std::abs(a.heading-b.heading)<.0001,
        "no spontaneous steering in rain");
}

void Underpass() {
    // Turnpike: 24 metres of covered road, followed by open tarmac.
    auto race=Setup("Turnpike",-1,1045.,0.);
    race.cars[0].verticalSpeed=Speed*std::sin(race.Sample(1045.).pitch);
    Controls input{};
    input[0].throttle=.82;
    const auto& c=race.cars[0];
    double driest=c.wetness;
    for (int j=0;j<Hz;++j) {
        const double previous=c.wetness;
        race.StepPlayers(Dt,input,All);
        Require(c.grounded && !c.recoveries,"underpass is driveable");
        Require(std::abs(c.wetness-previous)<.03,"no sudden loss or gain of traction");
        driest=std::min(driest,c.wetness);
    }
    std::printf("Underpass: minimum %.3f, after exit %.3f\n",driest,c.wetness);
    Require(driest>.24 && driest<.8 && c.wetness>driest+.1,"tyres dry under cover and rewet in rain");
}

void Airborne() {
    auto race=Setup("Rocky",-1,1270.,0.);
    // Give the suspension a defined upward impulse on an open stretch. The
    // revised shoulder collider means coasting straight no longer means falling.
    race.cars[0].verticalSpeed=11.;
    Controls input{};
    input[0].throttle=.5;
    const auto& c=race.cars[0];
    for(int j=0;j<Hz*4 && c.airTime<.18;++j) race.StepPlayers(Dt,input,All);
    Require(c.airTime>=.18 && c.wetness>.9,"rain on takeoff");
    // The weather changes mid-fall. Compare a second copy with no change.
    auto other=race;
    other.wetOverride=0;
    const auto& b=other.cars[0];
    for(int j=0;j<Hz/3;++j) {
        race.StepPlayers(Dt,input,All);
        other.StepPlayers(Dt,input,All);
        Require(!b.grounded && b.wetness==c.wetness && b.bodyZ==c.bodyZ &&
                b.verticalSpeed==c.verticalSpeed && b.distance==c.distance,
                "no weather-induced velocity or grip changes during flight");
    }
}

void Profiles() {
    for (const std::string name:{"Rocky","Misty","Turnpike","Canyon","Castle","Meteoro","Banshee","Chavoltepec","Galaxy","Chorros","Kalimari","London"}) {
        auto r=Setup(name,-1,85.,0.);
        r.cars[0].speed=0.;
        for (int j=0;j<Hz*4;++j) r.StepPlayers(Dt,{},All);
        const double water=r.cars[0].wetness;
        const bool rain=(name=="Rocky" || name=="Misty" || name=="Turnpike" || name=="Chorros" || name=="London");
        std::printf("%s %.3f\n",name.c_str(),water);
        Require(rain?water>.1:water==0.,"automatic weather profile");
    }
}
} // namespace

int main(int argc,char** argv) {
    const auto dry=Corner(0), wet=Corner(1);
    const auto automatic=Corner(-1);
    double opening=0., speedGap=0., maxLane=0.;
    for(int k=0;k<=Ticks;++k) {
        const auto& a=dry[k].car;
        const auto& b=wet[k].car;
        const auto& ref=automatic[k].car;
        if(k%60==0 || k==Ticks)
            std::printf("t %.3f s   lateral %+.3f / %+.3f m   speed %.2f / %.2f km/h   wet %.2f   auto %.2f\n",
                k*Dt,a.lateral,b.lateral,a.speed*3.6,b.speed*3.6,b.wetness,ref.wetness);
        // Positive lateral points right, i.e. outside this left turn.
        opening=std::max(opening,b.lateral-a.lateral);
        speedGap=std::max(speedGap,std::abs(a.speed-b.speed)*3.6);
        maxLane=std::max({maxLane,std::abs(a.lateral),std::abs(b.lateral)});
    }
    std::printf("Opening %.3f m, maximum speed difference %.3f km/h, maximum lateral %.3f m\n",opening,speedGap,maxLane);
    Require(opening>.1 && opening<.75 && maxLane<3.,"moderate understeer on wet tarmac");
    Require(speedGap<.1,"similar forward acceleration");
    for(int k=0;k<=Ticks;++k) {
        const auto& a=dry[k].car;
        const auto& b=wet[k].car;
        Require(a.grounded && b.grounded && !a.recoveries && !b.recoveries,"no lift or rescue on level tarmac");
        Require(a.surfaceKind==1 && b.surfaceKind==1,"no shoulder contact");
        Require(a.wetness==0. && b.wetness==1.,"water fraction");
        const auto& ref=automatic[k].car;
        Require(ref.wetness==b.wetness && ref.lateral==b.lateral && ref.speed==b.speed &&
                ref.heading==b.heading,"natural rain matches full wet on exposed stretch");
    }
    Require(automatic.back().car.wetness>.1 && wet.back().car.wetness>.1,"rain on Turnpike");
    for(int fps:{30,144}) {
        Replay(dry,0,fps);
        Replay(wet,1,fps);
        Replay(automatic,-1,fps);
    }
    Profiles();
    Straight();
    Underpass();
    Airborne();
    if (argc>1) {
        Export(std::string(argv[1])+"/dry.csv",dry);
        Export(std::string(argv[1])+"/wet.csv",wet);
    }
    std::puts("PASS: twelve weather profiles, fixed inputs, 30/120/144 fps, neutral steering, acceleration, underpass, flight and corner exit.");
}
