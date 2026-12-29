#include "../../Source/PuchiKart/Sim/Network.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <memory>
#include <vector>

namespace {
void Check(bool condition,const char* label){if(!condition){std::printf("FAIL %s\n",label);std::exit(1);}}
struct Wire {bool closed=false,accepted=false;std::deque<unsigned char> up,down;};
struct Hub {std::array<Wire,7> wires;int guests=0;bool sealed=false;};
class Memory final:public pk::PacketTransport {
    Hub& hub;int index;unsigned sends=0,reads=0;
public:
    Memory(Hub& h,int i):hub(h),index(i){}
    bool Hosting() const override{return index<0;}
    int HostLink() const override{return index;}
    int Accept() override{for(int i=0;i<hub.guests;++i)if(!hub.wires[i].accepted&&!hub.wires[i].closed){hub.wires[i].accepted=true;return i;}return -1;}
    int Send(int id,const unsigned char* data,int size) override {
        auto& wire=hub.wires[id];if(wire.closed)return -1;
        if(++sends%17==0)return 0;
        const int amount=std::min(size,sends%5==0?3:1170);
        auto& queue=Hosting()?wire.down:wire.up;queue.insert(queue.end(),data,data+amount);return amount;
    }
    int Receive(int id,unsigned char* data,int capacity) override{
        auto& wire=hub.wires[id];if(wire.closed)return -1;
        if(++reads%13==0)return 0;
        auto& queue=Hosting()?wire.up:wire.down;
        const int size=std::min({capacity,int(queue.size()),reads%7==0?2:4096});
        for(int i=0;i<size;++i){data[i]=queue.front();queue.pop_front();}return size;
    }
    void CloseLink(int id) override{hub.wires[id].closed=true;}
    void Seal() override{hub.sealed=true;}
};
bool Equal(const pk::Input& a,const pk::Input& b){
    return a.throttle==b.throttle&&a.brake==b.brake&&a.steer==b.steer&&a.drift==b.drift&&a.shiftUp==b.shiftUp&&
        a.shiftDown==b.shiftDown&&a.use==b.use&&a.back==b.back&&a.recover==b.recover&&a.assisted==b.assisted;
}
void Test(int players){
    Hub hub;hub.guests=players-1;
    Memory hostLink(hub,-1);
    std::array<std::unique_ptr<Memory>,7> guestLinks;
    for(int i=0;i<players-1;++i)guestLinks[i]=std::make_unique<Memory>(hub,i);
    pk::Network host;std::array<pk::Network,7> guests;
    Check(host.OpenOnline(hostLink),"open host");
    for(int i=0;i<players-1;++i)Check(guests[i].OpenOnline(*guestLinks[i]),"open guest");
    std::vector<pk::Frame> frames;std::array<int,7> consumed{};
    bool started=false;
    for(int tick=0;tick<1600;++tick){
        host.Poll(1./60.,0,0);
        for(int i=0;i<players-1;++i)guests[i].Poll(1./60.,i+1,i+1);
        Check(host.Active(),"host remains connected");
        if(!started && tick>30 && host.Count()==players){
            pk::Grid grid;grid.seed=195;
            for(int i=0;i<8;++i){grid.pilots[i]=i;grid.cars[i]=i;}
            Check(host.Start(grid),"start with fragmented setup");started=true;
        }
        if(host.Started())host.Ready();
        for(int i=0;i<players-1;++i){Check(guests[i].Active(),"guest remains connected");if(guests[i].Started())guests[i].Ready();}
        pk::Input command;command.throttle=.8;command.steer=(tick%41-20)/20.;command.use=tick%17==0;command.shiftUp=tick%11==0;
        host.Submit(command);
        for(int i=0;i<players-1;++i)guests[i].Submit(command);
        pk::Frame frame;
        while(frames.size()<180 && host.Next(frame))frames.push_back(frame);
        for(int i=0;i<players-1;++i)while(guests[i].Next(frame)){
            Check(consumed[i]<int(frames.size()),"host owns frame sequence");
            const auto& expected=frames[consumed[i]++];Check(expected.mask==frame.mask,"same player mask");
            for(int j=0;j<8;++j)Check(Equal(expected.inputs[j],frame.inputs[j]),"identical ordered controls");
        }
        bool done=frames.size()==180;
        for(int i=0;i<players-1;++i)done=done&&consumed[i]==180;
        if(done)break;
    }
    Check(started&&hub.sealed&&frames.size()==180,"sealed room and bounded shared sequence");
    for(int i=0;i<players-1;++i)Check(consumed[i]==180,"all guests consumed every frame");
    guests[0].Close();host.Poll(.02,0,0);Check(host.Count()==players-1,"guest disconnect removes player");
    host.Close();
    for(int i=1;i<players-1;++i){guests[i].Poll(.02,i+1,i+1);Check(!guests[i].Active(),"host disconnect closes guests");}
    std::printf("PASS ordered transport %d players, fragmented packets, pending sends, equal 180 frames and disconnects.\n",players);
}
}
int main(){Test(2);Test(8);}
