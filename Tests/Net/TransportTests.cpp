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
    int Accept() override{if(hub.sealed)return -1;for(int i=0;i<hub.guests;++i)if(!hub.wires[i].accepted&&!hub.wires[i].closed){hub.wires[i].accepted=true;return i;}return -1;}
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
    void Reopen() override{hub.sealed=false;}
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
    auto poll=[&](int map,int car=0) {
        host.Poll(1./60.,0,car,map);
        Check(host.Active(),"host alive");
        for(int i=0;i<players-1;++i) {
            guests[i].Poll(1./60.,i+1,i+1);
            Check(guests[i].Active(),"guest alive");
        }
    };
    for(int j=0;j<30;++j)poll(0);
    Check(host.Count()==players&&!host.Start({})&&!host.CanStart(),"all must confirm");
    auto confirm=[&]() {
        Check(host.SetReady(true),"host ready");
        for(int i=0;i<players-1;++i)Check(guests[i].SetReady(true),"guest ready");
    };
    confirm();
    for(int j=0;j<15;++j)poll(0);
    Check(host.CanStart()&&!guests[0].CanStart()&&!guests[0].Start({}),"only host can start");
    Check(guests[0].SetReady(false),"cancel guest");
    for(int j=0;j<15;++j)poll(0);
    Check(!host.CanStart()&&!host.IsReady(guests[0].Slot()),"cancel reaches host");
    Check(guests[0].SetReady(true),"guest re-ready");
    for(int j=0;j<15;++j)poll(0,1);
    Check(!host.CanStart()&&!host.LocalReady(),"changing kart cancels host ready");
    Check(host.SetReady(true),"host re-ready");
    // A crossed packet voting for the old track cannot re-arm the guest.
    Check(guests[0].SetReady(true),"vote in transit");
    for(int j=0;j<20;++j)poll(5,1);
    Check(!host.CanStart()&&!host.LocalReady(),"new track clears votes");
    for(int i=0;i<players-1;++i) {
        Check(!host.IsReady(guests[i].Slot())&&!guests[i].LocalReady(),"stale votes rejected");
        Check(guests[i].Setup().map==5&&guests[i].Setup().cars[0]==1,"guest sees host and track");
        Check(guests[i].Occupied(0)&&!guests[i].Occupied(-1)&&!guests[i].Occupied(8),"seat bounds");
    }
    for(int j=0;j<20;++j)poll(0);
    confirm();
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
    host.EndRace();
    for(int i=1;i<players-1;++i)guests[i].EndRace();
    for(int j=0;j<120;++j)poll(0);
    Check(!host.Running()&&host.Started()&&hub.sealed,"wait for the final results acknowledgement");
    guests[0].EndRace();
    for(int j=0;j<2400;++j)poll(5);
    Check(!host.Started()&&!hub.sealed&&host.Count()==players&&!host.CanStart(),"persistent room after results");
    for(int i=0;i<players-1;++i) {
        Check(!guests[i].Started()&&!guests[i].LocalReady()&&guests[i].Slot()==i+1,"slot preserved, votes reset");
        Check(guests[i].Setup().map==5,"new host map visible");
    }
    confirm();
    for(int j=0;j<20;++j)poll(5);
    pk::Grid second;second.map=5;second.seed=141;
    Check(host.Start(second)&&hub.sealed,"start second race on same links");
    host.Ready();
    int received=0;
    for(int j=0;j<80;++j) {
        poll(5);
        pk::Frame f;
        while(host.Next(f)) {
            for(const auto& in:f.inputs)Check(Equal(in,{}),"no input leaks into next race");
        }
        for(int i=0;i<players-1;++i) {
            if(guests[i].Started())guests[i].Ready();
            while(guests[i].Next(f)) {
                Check(guests[i].Setup().seed==141,"new seed");
                if(!i)++received;
            }
        }
    }
    Check(received>=50,"second race actually running");
    // A desynchronized client that reached results early must keep
    // reading even beyond the normal frame queue depth.
    guests[0].EndRace();
    for(int j=0;j<400;++j){
        poll(5);
        pk::Frame f;
        while(host.Next(f)){}
        for(int i=1;i<players-1;++i)while(guests[i].Next(f)){}
    }
    host.EndRace();
    // With eight players, leave some still sending heartbeats but no
    // finish acknowledgement. The host must recover after the grace period.
    for(int j=0;j<1900;++j)poll(5);
    Check(!host.Started()&&!hub.sealed&&host.Count()==players,"bounded results wait without disconnect");
    for(int i=0;i<players-1;++i)Check(!guests[i].Started(),"forced return preserves seats");
    guests[0].Close();host.Poll(.02,0,0);Check(host.Count()==players-1,"guest disconnect removes player");
    host.Close();
    for(int i=1;i<players-1;++i){guests[i].Poll(.02,i+1,i+1);Check(!guests[i].Active(),"host disconnect closes guests");}
    std::printf("PASS ordered transport %d players: ready/cancel, stale votes, fragments, 180 equal frames, delayed results, 40s lobby, second heat and recovery.\n",players);
}
}
int main(){Test(2);Test(8);}
