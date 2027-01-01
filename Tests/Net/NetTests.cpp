#include "../../Source/PuchiKart/Sim/Network.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>
#ifndef PK_LOOPBACK_TEST
#error Build this test with -DPK_LOOPBACK_TEST to bind only 127.0.0.1.
#endif

namespace {
using namespace pk;
void Check(bool ok,const char* detail) {
    if (ok) return;
    std::fprintf(stderr,"FAIL: %s\n",detail);
    std::exit(1);
}
std::string Read(const std::string& path) {
    std::ifstream in(path,std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>());
}
int Open(Network& host) {
    for(int port=48100;port<48200;++port) if(host.Host(port)) return port;
    Check(false,host.Error()); return 0;
}
void Timeouts() {
    Network host, guest;
    const int port=Open(host);
    Check(guest.Join("127.0.0.1",port),"join timeout test");
    for(int k=0;k<5000 && guest.Count()!=2;++k) {
        host.Poll(0,0,0);
        guest.Poll(0,16,6);
        std::this_thread::yield();
    }
    Check(host.Count()==2 && guest.Count()==2,"lobby handshake before timeout");
    for(int n=0;n<13;++n) host.Poll(1.,0,0);
    Check(host.Active() && host.Count()==1 && !host.Start({}),"dead lobby guest removed");
    guest.Close();
    Check(guest.Join("127.0.0.1",port),"join again after timeout");
    for(int k=0;k<5000 && guest.Count()!=2;++k) {
        host.Poll(0,0,0);
        guest.Poll(0,16,6);
        std::this_thread::yield();
    }
    Check(guest.Count()==2 && host.SetReady(true) && guest.SetReady(true),"reconnected participant");
    for(int k=0;k<5000 && !host.CanStart();++k) {
        host.Poll(0,0,0);guest.Poll(0,16,6);std::this_thread::yield();
    }
    Check(host.Start({}),"start after rejoin");
    host.Ready();
    for(int n=0;n<121;++n) host.Poll(1.,0,0);
    Check(host.Count()==1 && host.Running(),"loading deadline and AI replacement");
    Frame frame;
    Check(host.Next(frame) && frame.mask==1,"AI mask after load timeout");
    int backlog=1;
    while(host.Next(frame)) ++backlog;
    Check(backlog<=15,"bounded catch-up");
    host.Close();
    guest.Close();
}
bool Same(const Input& a,const Input& b) {
    return a.throttle==b.throttle && a.steer==b.steer && a.brake==b.brake && a.drift==b.drift
        && a.shiftUp==b.shiftUp && a.shiftDown==b.shiftDown && a.back==b.back && a.use==b.use
        && a.assisted==b.assisted && a.recover==b.recover;
}
void Loop(int players,const std::string& folder, int selectedMap) {
    std::array<Network,Drivers> net;
    Network& host=net[0];
    const int port=Open(host);
    Check(host.Server() && host.Slot()==0 && !host.Start({}),"host waits for peers");
    for(int i=1;i<players;++i)
        Check(net[i].Join("127.0.0.1",port) && !net[i].Server(),"join");
    auto poll=[&](int n,double dt=0.) {
        for(int j=0;j<n;++j) {
            net[j].Poll(dt,PilotCount-1-j,j==0?7:(j+5)%VehicleCount,selectedMap);
            Check(net[j].Active(),net[j].Error());
        }
    };
    for(int k=0;k<5000 && net[players-1].Count()!=players;++k) { poll(players); std::this_thread::yield(); }
    Check(host.Count()==players,"lobby size");
    for(int k=0;k<1000;++k) {
        poll(players);
        bool all=true;
        for(int j=1;j<players;++j) all &= net[j].Count()==players;
        if (all) break;
        std::this_thread::yield();
    }
    Grid grid;
    for(int j=0;j<players;++j)Check(net[j].SetReady(true),"ready vote");
    for(int k=0;k<5000&&!host.CanStart();++k) {poll(players);std::this_thread::yield();}
    Check(host.CanStart(),"all ready");
    grid.seed=0x1234abcd;
    grid.map=TrackCount;
    Check(!host.Start(grid),"reject invalid track");
    grid.map=selectedMap;
    grid.pilots[0]=PilotCount;
    Check(!host.Start(grid),"reject invalid pilot");
    grid.pilots[0]=PilotCount-1;
    grid.cars[0]=VehicleCount;
    Check(!host.Start(grid),"reject invalid vehicle");
    grid.cars[0]=7;
    Check(host.Start(grid),"valid grid");
    Network late;
    Check(late.Join("127.0.0.1",port),"attempt to join locked lobby");
    for(int k=0;k<5000&&late.Active();++k) {
        poll(players);late.Poll(.005,2,1);std::this_thread::yield();
    }
    Check(!late.Active()&&host.Count()==players,"new admissions blocked during race");
    for(int i=1;i<players;++i) {
        for(int k=0;k<5000 && !net[i].Started();++k) { poll(players); std::this_thread::yield(); }
        Check(net[i].Started() && net[i].Slot()>0 && net[i].Count()==players,"client setup");
        const int slot=net[i].Slot();
        for(int j=0;j<players;++j) {
            const Grid& g=net[j].Setup();
            if (net[j].Started())
                Check(g.seed==grid.seed && g.map==grid.map && g.pilots[0]==grid.pilots[0] &&
                    g.cars[0]==7 && g.pilots[slot]==PilotCount-1-i &&
                    g.cars[slot]==(i+5)%VehicleCount,"distributed lobby choices");
        }
    }
    std::array<Race,Drivers> races;
    const std::string map=grid.map==11?"London":grid.map==10?"Kalimari":grid.map==9?"Chorros":grid.map==8?"Turnpike":"Chavoltepec";
    const std::string route=Read(folder+"/"+map+".csv"), items=Read(folder+"/"+map+"_items.csv");
    Check(!route.empty() && !items.empty(),"missing assets");
    for(int j=0;j<players;++j) {
        Race& r=races[j];
        Check(r.LoadCsv(route.c_str(),items.c_str()),"load circuit");
        r.trafficEnabled=grid.map>=8 && grid.map<=10;
        r.lapsToRun=grid.map>=9?3:1;
        std::array<Build,Drivers> builds{};
        for (int k=0;k<Drivers;++k) {
            const Grid& set=net[j].Setup();
            builds[k]=TuneBuild({},set.pilots[k],set.cars[k]);
        }
        Check(r.Start(builds,net[j].Setup().seed),"seed");
        if(j+1<players) net[j].Ready();
    }
    for(int k=0;k<15;++k) poll(players);
    Check(!host.Running(),"wait at load barrier");
    net[players-1].Ready();
    for(int k=0;k<5000;++k) {
        poll(players);
        bool all=true;
        for(int j=0;j<players;++j) all &= net[j].Running();
        if (all) break;
        std::this_thread::yield();
    }
    for(int j=0;j<players;++j) Check(net[j].Running(),"run after load barrier");
    std::array<int,Drivers> received{};
    std::vector<Frame> log;
    int connected=players, lost=-1, recoveries=0;
    bool takeover=false;
    constexpr double interval=1./60.;
    for(int tick=0;tick<32000;++tick) {
        if (players==8 && tick==690) {
            lost=net[7].Slot();
            net[7].Close(); --connected;
        }
        if(!races[0].done) {
            for(int j=0;j<connected;++j) {
                Input in;
                in.assisted=true;
                in.throttle=tick>=108?1.:0.;
                in.brake=tick==480?.22:0.;
                // A neutral stick now keeps the world bearing. Drive each
                // human with a short preview of the local bend and lane.
                const Car& c=races[j].cars[net[j].Slot()];
                const double lane=grid.map==8?(j%2==0?3.9:-3.9):
                    (grid.map==9 && races[j].HazardAhead(c.distance)>0.?-4.55:0.);
                const Pose turn=races[j].Sample(c.distance+std::max(3.,c.speed*.29));
                const double error=std::remainder(turn.yaw-c.heading,6.283185307179586);
                in.steer=std::clamp(.09*(lane-c.lateral)+2.3*error,-1.,1.);
                if (std::abs(error)>.4 && c.speed>27.)in.brake=.6;
                in.drift=tick>260 && tick<350;
                in.use=tick%53==0;
                in.back=tick%2==0;
                in.recover=tick==440 && j==1;
                net[j].Submit(in);
                if(in.recover) {
                    in.recover=false;
                    net[j].Submit(in); // a higher render frequency must retain press edges
                }
            }
        }
        for(int j=0;j<connected;++j) {
            if (j==0 && races[0].done) continue;
            net[j].Poll(interval,PilotCount-1-j,j==0?7:(j+5)%VehicleCount,selectedMap);
            Check(net[j].Active(),net[j].Error());
            Frame f;
            while(net[j].Next(f)) {
                if(j==0) {
                    log.push_back(f);
                    if(lost>=0 && !(f.mask&(1u<<lost))) takeover=true;
                    if(f.inputs[net[1].Slot()].recover) ++recoveries;
                } else {
                    Check(received[j]<int(log.size()),"host generated every frame");
                    const Frame& expected=log[received[j]];
                    Check(expected.mask==f.mask,"same human/AI mask");
                    for(int k=0;k<Drivers;++k) Check(Same(f.inputs[k],expected.inputs[k]),"quantized command mismatch");
                }
                races[j].StepPlayers(interval,f.inputs,f.mask);
                ++received[j];
            }
        }
        if (races[0].done) {
            bool complete=true;
            for(int i=1;i<connected;++i) complete &= received[i]==received[0];
            if(complete) break;
        }
        if (tick%10==0) std::this_thread::yield();
    }
    if (!races[0].done || !races[0].cars[0].finished) {
        std::fprintf(stderr,"Host %.3f / %.3f at %.3f s, rank %d, DNF %d\n",races[0].cars[0].distance,
            races[0].length,races[0].time,races[0].cars[0].place,int(races[0].cars[0].dnf));
    }
    Check(races[0].done && races[0].cars[0].finished,"finish");
    Check(recoveries==1,"recovery edge handled exactly once");
    if(players==8) Check(takeover && host.Count()==7 && races[0].cars[lost].finished,"disconnected driver completed under AI");
    for(int i=1;i<connected;++i) {
        Check(received[i]==received[0] && races[i].done,"all frames drained");
        Check(races[i].traffic.size()==races[0].traffic.size() &&
            (races[i].traffic.empty() && !races[i].train.enabled)==(grid.map<8 || grid.map==11),"same traffic mode");
        if(grid.map==10) {
            const auto& train=races[i].train;
            Check(train.enabled && train.lead==races[0].train.lead &&
                  train.eta[0]==races[0].train.eta[0] && train.eta[1]==races[0].train.eta[1],"same train clock");
        }
        if(grid.map==9) {
            const auto& slide=races[i].rockSlide;
            Check(slide.Active() && slide.progress==races[0].rockSlide.progress && slide.lane==races[0].rockSlide.lane &&
                  slide.trigger==races[0].rockSlide.trigger && slide.age==races[0].rockSlide.age,"same slide on all clients");
        }
        for(std::size_t t=0;t<races[i].traffic.size();++t) {
            const Traffic& a=races[0].traffic[t];
            const Traffic& b=races[i].traffic[t];
            Check(a.distance==b.distance && a.lateral==b.lateral && a.model==b.model &&
                a.cooldown==b.cooldown,"traffic state mismatch");
        }
        for(int k=0;k<Drivers;++k) {
            const Car& a=races[0].cars[k];
            const Car& b=races[i].cars[k];
            const Pose p=races[0].CarPose(k), q=races[i].CarPose(k);
            Check(a.place==b.place && a.finishTime==b.finishTime && a.dnf==b.dnf &&
                a.distance==b.distance && a.lateral==b.lateral && a.coins==b.coins &&
                a.wetness==b.wetness && a.speed==b.speed && a.heading==b.heading && a.groundZ==b.groundZ && a.verticalSpeed==b.verticalSpeed &&
                a.grounded==b.grounded && p.x==q.x && p.y==q.y && p.z==q.z && p.yaw==q.yaw && p.pitch==q.pitch &&
                a.springZ==b.springZ && a.draft==b.draft && a.stun==b.stun && a.gear==b.gear &&
                a.item==b.item && a.reserve==b.reserve && a.dismounted==b.dismounted,
                "final results mismatch");
        }
    }
    std::printf("PASS TCP 127.0.0.1 %s %d participants: %d shared frames, %d connected, equal results.\n",
        map.c_str(),players,received[0],host.Count());
    for(int i=0;i<connected;++i)net[i].EndRace();
    for(int k=0;k<5000&&net[1].Started();++k){poll(connected);std::this_thread::yield();}
    for(int k=0;k<180;++k)poll(connected,.1);
    Check(host.Count()==connected&&!host.Started()&&!host.LocalReady(),"links survive scoreboard idle");
    for(int i=0;i<connected;++i)Check(!net[i].Started()&&!net[i].LocalReady(),"back to unready lobby");
    Network newcomer;
    Check(newcomer.Join("127.0.0.1",port),"join on same port after race");
    for(int k=0;k<5000&&newcomer.Count()!=connected+1;++k) {
        poll(connected);newcomer.Poll(0,2,1);std::this_thread::yield();
    }
    Check(newcomer.Count()==connected+1 && host.Count()==connected+1,"new pilot can join persistent lobby");
    std::puts("PASS Same host, reopened TCP lobby and new participant after 18 s on scoreboard.");
    host.Close();
    for(int k=0;k<1000 && net[1].Active();++k) { net[1].Poll(.02,7,1); std::this_thread::yield(); }
    Check(!net[1].Active() && net[1].Error()[0],"host loss");
}
}
int main(int argc,char** argv) {
    Check(argc==2,"expected tracks folder");
    Network n;
    Check(!n.Host(0) && !n.Join("bad",44000) && !n.Join(nullptr,44000) && !n.Host(65536),
        "invalid addresses and ports");
    Timeouts();
    std::puts("PASS invalid endpoint guard, lobby timeout, reconnect, load deadline, AI fallback and bounded catch-up.");
    Loop(2,argv[1],0);
    Loop(8,argv[1],8);
    Loop(8,argv[1],9);
    Loop(8,argv[1],10);
    Loop(8,argv[1],11);
}
