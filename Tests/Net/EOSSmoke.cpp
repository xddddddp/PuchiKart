#include "../../Source/PuchiKart/Online/EOSRoom.h"
#include "../../Source/PuchiKart/Sim/Network.h"
#include <chrono>
#include <cstdio>
#include <fstream>
#include <string>
#include <thread>

int main(int argc,char** argv) {
    if(argc<5){std::puts("EOSSmoke config.ini host|join|probe invitation-file fresh-hex-socket [relay]");return 2;}
    pk::EOSConfig config;
    std::ifstream input(argv[1]);std::string line;
    while(std::getline(input,line)) {
        if(!line.empty() && line.back()=='\r')line.pop_back();
        const auto at=line.find('=');if(at==std::string::npos)continue;
        const auto key=line.substr(0,at),value=line.substr(at+1);
        if(key=="ProductId")config.product=value;
        if(key=="SandboxId")config.sandbox=value;
        if(key=="DeploymentId")config.deployment=value;
        if(key=="ClientId")config.client=value;
        if(key=="ClientSecret")config.secret=value;
    }
    config.cache=std::string(argv[3])+"-cache";config.forceRelay=argc>5;
    const bool guest=std::string(argv[2])=="join",probe=std::string(argv[2])=="probe";
    std::string invitation;
    if(guest){std::ifstream code(argv[3]);std::getline(code,invitation);}
    pk::EOSRoom room;
    if(!room.Begin(config,invitation,argv[4])){std::printf("FAIL %s\n",room.Error().c_str());return 1;}
    pk::Network network;
    bool opened=false,started=false;
    int frames=0;double readyAge=0;
    const auto begin=std::chrono::steady_clock::now();auto last=begin;
    while(std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count()<95.) {
        const auto now=std::chrono::steady_clock::now();const double dt=std::chrono::duration<double>(now-last).count();last=now;
        room.Tick(dt);
        if(!room.Error().empty()){std::printf("FAIL %s\n",room.Error().c_str());return 1;}
        if(!opened && room.Ready()) {
            if(!guest){std::ofstream code(argv[3]);code<<room.Invitation();}
            std::ofstream identity(std::string(argv[3])+(guest?"-guest-id":"-host-id"));identity<<room.UserId();
            if(!network.OpenOnline(room)){std::printf("FAIL %s\n",network.Error());return 1;}
            opened=true;std::puts("PASS EOS Connect, private session and authenticated transport ready.");std::fflush(stdout);
        }
        if(opened) {
            network.Poll(dt,guest?1:0,0);
            if(!network.Active()){std::printf("FAIL %s\n",network.Error());return 1;}
            if(probe){readyAge+=dt;if(readyAge>2.)break;}
            if(!guest && !started && network.Count()>1) {
                pk::Grid grid;grid.seed=195;
                for(int i=0;i<8;++i){grid.pilots[i]=i;grid.cars[i]=i;}
                if(!network.Start(grid)){std::printf("FAIL %s\n",network.Error());return 1;}
                started=true;
            }
            if(network.Started())network.Ready();
            if(network.Running()) {
                pk::Input command;command.throttle=.75;network.Submit(command);
                pk::Frame frame;
                while(network.Next(frame)) {
                    if(frame.mask!=3 || frame.inputs[0].throttle<.7 || frame.inputs[1].throttle<.7){
                        if(frames>8){std::puts("FAIL shared inputs");return 1;}
                    }
                    ++frames;
                }
                if(frames>=180){std::printf("PASS EOS %s %d shared frames.\n",guest?"guest":"host",frames);break;}
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    network.Close();room.Stop();
    for(int i=0;i<300;++i){room.Tick(.01);std::this_thread::sleep_for(std::chrono::milliseconds(10));}
    if(!opened || (!probe && frames<180)){std::puts("FAIL timed out waiting for a second device");return 1;}
    std::puts("PASS EOS room cleanup requested and callbacks drained.");
}
