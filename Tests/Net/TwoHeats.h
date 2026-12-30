#pragma once
#include "../../Source/PuchiKart/Sim/Network.h"
#include <cstdio>

// The loopback processes and optional two-device EOS probe use this same
// driver. It does not bypass voting or the load barrier.
struct TwoHeats {
    int completed=0, frames=0;
    bool waiting=false;
    double linger=0;

    // -1 failed, 0 pending, 1 finished.
    int Step(pk::Network& net,double dt) {
        const bool guest=!net.Server();
        const int map=completed==0?0:5;
        net.Poll(dt,guest?21:22,guest?8:7,map);
        if(!net.Active()){std::printf("FAIL %s\n",net.Error());return -1;}
        if(net.Slot()>=0&&net.Slot()!=int(guest)){std::puts("FAIL seat changed");return -1;}
        if(waiting) {
            if(net.Started())return 0;
            if(net.LocalReady() || net.Count()!=2){std::puts("FAIL persistent room");return -1;}
            std::printf("PASS %s heat %d, %d ticks and same seats\n",guest?"guest":"host",completed+1,frames);
            std::fflush(stdout);
            ++completed;frames=0;waiting=false;
        }
        if(completed==2) {
            linger+=dt;
            return linger>(guest?.5:1.5)?1:0;
        }
        if(!net.Started()) {
            if(net.Slot()<0||net.Count()!=2||net.Setup().map!=map)return 0;
            if(!net.LocalReady()&&!net.SetReady(true)){std::puts("FAIL ready");return -1;}
            if(!net.CanStart())return 0;
            pk::Grid grid;grid.seed=195+completed;grid.map=map;
            grid.pilots[0]=22;grid.cars[0]=7;
            if(!net.Start(grid)){std::printf("FAIL %s\n",net.Error());return -1;}
        }
        const auto& setup=net.Setup();
        if(setup.seed!=195u+unsigned(completed)||setup.map!=map||setup.pilots[1]!=21||setup.cars[1]!=8){
            std::puts("FAIL lobby selection");return -1;
        }
        net.Ready();
        if(!net.Running())return 0;
        pk::Input input;input.throttle=.75;input.steer=completed==0?.2:-.2;
        net.Submit(input);
        pk::Frame frame;
        while(net.Next(frame)) {
            if(frame.mask!=3 || (frames>60 && (frame.inputs[0].throttle<.7 || frame.inputs[1].throttle<.7 ||
                frame.inputs[0].steer*input.steer<=0 || frame.inputs[1].steer*input.steer<=0))){
                std::puts("FAIL shared inputs");return -1;
            }
            if(++frames==180){net.EndRace();waiting=true;break;}
        }
        return 0;
    }
};
