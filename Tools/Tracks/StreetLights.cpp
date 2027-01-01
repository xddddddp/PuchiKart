// Build with Sim/Race.cpp. Run at the project root to check the lamp sockets.
// --write refreshes only the small lighting input used by Tools/import_ue.py.
#include "../../Source/PuchiKart/Sim/Race.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <sstream>
#include <cstdlib>
#include <string>

static bool covered(const std::string& spans,double s,double length) {
    std::istringstream roof(spans);
    double a,b;
    char comma;
    while(roof>>a>>comma>>b) {
        const double t=std::clamp(std::max(a*length-s,s-b*length)/.85,0.,1.);
        if(1.-t*t*(3.-2.*t)>.01)return true;
    }
    return false;
}
static std::string read(const std::string& path) {
    std::ifstream in(path);
    if(!in){std::fprintf(stderr,"Missing %s\n",path.c_str());std::exit(1);}
    return {std::istreambuf_iterator<char>(in),{}};
}
int main(int argc,char** argv) {
    const char* profile="Tools/Tracks/LampBake.csv";
    std::ostringstream out;
    out<<std::fixed<<std::setprecision(4);
    for(const std::string map:{"Chavoltepec","Castle","Rocky","Canyon","Galaxy","Misty","Meteoro","Banshee","Turnpike","Chorros","Kalimari","London"}) {
        const std::string name="Content/Puchi/Tracks/"+map;
        const auto spans=read(name+"_ceiling.csv");
        pk::Race race;
        if(!race.LoadCsv(read(name+".csv").c_str())||!race.Start({},42)||!race.surfaces.Active())return 1;
        int count=0;
        double margin=100.;
        const int interval=map=="Banshee"?66:33;
        for(int s=0;s<race.length-12.;s+=interval) {
            const int side=(s/interval)%2?-1:1;
            double offset=0.,height=0.;
            if(covered(spans,s,race.length)||!race.surfaces.LampSite(s,side,race.Sample(s).halfWidth,offset,height))continue;
            const auto pole=race.Sample(s,offset+side*.03);
            // Compare the foot (34 cm) to the swept outer edge. A 1.16 m
            // radius encompasses every kart at race scale (see CameraAndRig.py).
            for(int i=-50;i<=50;++i) {
                const double q=std::fmod(s+i*.1+race.length,race.length);
                const auto edge=race.Sample(q,side*(race.Sample(q).halfWidth+race.surfaces.Shoulder(q,side)));
                const double gap=std::hypot(edge.x-pole.x,edge.y-pole.y)-.34;
                margin=std::min(margin,gap);
                if(gap<1.16) {
                    std::fprintf(stderr,"%s s=%d, clearance %.3f m at %.2f m\n",map.c_str(),s,gap,q);
                    return 1;
                }
            }
            const auto light=race.Sample(s,offset-side*1.07);
            out<<map<<','<<side<<','<<light.x<<','<<light.y<<','<<light.z+height+3.255<<'\n';
            ++count;
        }
        if((map=="Meteoro")!=(count==0))return 1;
        std::printf("%s: %d lamps, min. clearance %.3f m\n",map.c_str(),count,count?margin:0.);
    }
    if(argc==2&&std::string(argv[1])=="--write") {
        std::ofstream file(profile,std::ios::binary);
        return (file<<out.str()).flush()?0:1;
    }
    return read(profile)==out.str()?0:1;
}
