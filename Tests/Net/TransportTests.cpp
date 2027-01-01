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
        a.shiftDown==b.shiftDown&&a.use==b.use&&a.back==b.back&&a.recover==b.recover&&a.assisted==b.assisted&&a.emote==b.emote;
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
void TestSeries(int players) {
    // Reuse one fragmented transport through both cups, four heats each.
    Hub hub;
    hub.guests=players-1;
    Memory server(hub,-1);
    std::array<std::unique_ptr<Memory>,pk::Drivers> clients;
    std::array<pk::Network,pk::Drivers> endpoints;
    auto& host=endpoints[0];
    Check(host.OpenOnline(server),"series host");
    for(int seat=1;seat<players;++seat) {
        clients[seat]=std::make_unique<Memory>(hub,seat-1);
        Check(endpoints[seat].OpenOnline(*clients[seat]),"series guest");
    }
    constexpr int maps[2][4]={{0,1,2,3},{11,8,9,10}};
    constexpr int awards[8]={15,12,10,8,6,4,2,1};
    constexpr int framesPerHeat=84;
    static_assert(pk::SeriesCount==2 && pk::HeatCount==4 && pk::Intermission==8.);
    for(int cup=1;cup<=2;++cup) {
        auto poll=[&](int ticks=1) {
            for(int t=0;t<ticks;++t) {
                host.Poll(1./60.,0,0,0,cup);
                Check(host.Active(),"cup host still connected");
                for(int seat=1;seat<players;++seat) {
                    endpoints[seat].Poll(1./60.,seat,seat);
                    Check(endpoints[seat].Active(),"cup participant still connected");
                }
            }
        };
        auto verifyRoom=[&](int heat,bool started) {
            Check(hub.sealed==started,"cup accepts new players only between cups");
            for(int seat=0;seat<players;++seat) {
                const auto& n=endpoints[seat];
                Check(n.Started()==started&&n.Slot()==seat&&n.Count()==players,"cup seat and occupancy");
                const auto& grid=n.Setup();
                Check(grid.series==cup&&grid.heat==heat&&grid.map==maps[cup-1][heat],"shared cup and course");
                for(int k=0;k<players;++k)
                    Check(n.Occupied(k)&&grid.pilots[k]==k&&grid.cars[k]==k,"unchanged pilot and vehicle");
            }
        };
        poll(30);
        verifyRoom(0,false);
        for(int seat=0;seat<players;++seat)
            Check(!endpoints[seat].LocalReady()&&endpoints[seat].SetReady(true),"once-per-cup confirmation");
        poll(20);
        pk::Grid grid;
        grid.seed=713u+cup;grid.series=cup;grid.map=pk::Course(cup,0,0);
        Check(host.CanStart()&&host.Start(grid),"start series");
        poll(20);
        pk::Standings standings;
        int expected[pk::Drivers]={}, victories[pk::Drivers]={}, last[pk::Drivers]={};
        auto verifyTable=[&](bool published) {
            for(int seat=0;seat<players;++seat) {
                const auto& n=endpoints[seat];
                const auto& totals=n.Scores();
                Check(n.ScoresReady()==published,"cup scoreboard publication state");
                for(int k=0;k<pk::Drivers;++k) {
                    Check(totals.points[k]==expected[k]&&totals.wins[k]==victories[k]&&
                          totals.last[k]==last[k],"cup totals, DNF and wins");
                    Check(totals.Rank(k)==standings.Rank(k),"cup shared ranking");
                }
            }
        };
        for(int heat=0;heat<pk::HeatCount;++heat) {
            verifyRoom(heat,true);
            verifyTable(false);
            for(int seat=0;seat<players-1;++seat)endpoints[seat].Ready();
            poll(12);
            Check(!host.Running(),"wait for last map load between heats");
            endpoints[players-1].Ready();
            int sent=0, consumed[pk::Drivers]={}, emotes[pk::Drivers]={};
            std::array<pk::Frame,framesPerHeat> reference{};
            for(int tick=0;tick<240;++tick) {
                poll();
                bool allLoaded=true;
                for(int seat=0;seat<players;++seat)allLoaded=allLoaded&&endpoints[seat].Running();
                if(allLoaded) {
                    for(int seat=0;seat<players;++seat) {
                        pk::Input input;
                        input.throttle=.75;input.steer=(seat-4)*.2;
                        input.emote=sent==10+seat;
                        endpoints[seat].Submit(input);
                    }
                    ++sent;
                }
                pk::Frame frame;
                while(consumed[0]<framesPerHeat&&host.Next(frame)) {
                    Check(frame.mask==(1u<<players)-1,"all cup players connected");
                    for(int k=0;k<pk::Drivers;++k)emotes[k]+=int(frame.inputs[k].emote);
                    reference[consumed[0]++]=frame;
                }
                bool done=consumed[0]==framesPerHeat;
                for(int seat=1;seat<players;++seat) {
                    while(endpoints[seat].Next(frame)) {
                        Check(consumed[seat]<consumed[0],"ordered cup frames");
                        const auto& ref=reference[consumed[seat]++];
                        Check(ref.mask==frame.mask,"shared cup mask");
                        for(int k=0;k<pk::Drivers;++k)
                            Check(Equal(ref.inputs[k],frame.inputs[k]),"ordered emote and command");
                    }
                    done=done&&consumed[seat]==framesPerHeat;
                }
                if(done)break;
            }
            for(int k=0;k<pk::Drivers;++k) {
                Check(k>=players||consumed[k]==framesPerHeat,"everyone consumed the heat");
                Check(emotes[k]==int(k<players),"exactly one emote per player per heat");
                const int place=1+(k+heat*(cup==1?1:3))%pk::Drivers;
                const bool dnf=place==8&&heat==1;
                standings.Add(k,place,dnf);
                expected[k]+=dnf?0:awards[place-1];
                victories[k]+=int(place==1);last[k]=place;
            }
            host.EndRace(standings);
            for(int seat=1;seat<players;++seat)endpoints[seat].EndRace();
            poll(30);
            verifyTable(true);
            if(heat<pk::HeatCount-1) {
                poll(449); // 479/60 s. Everyone stays on the same scoreboard.
                verifyRoom(heat,true);
                verifyTable(true);
                poll(20);
            } else {
                // With seven guests Memory limits the final uplink to two
                // bytes per poll. Allow its command backlog and ACK to drain.
                poll(470);
                verifyTable(true);
                verifyRoom(0,false);
                Check(!host.CanStart(),"end of cup reopens room and clears votes");
            }
        }
        std::printf("PASS cup %d, %d players: four heats, %d synchronized emotes, 8s breaks, points/wins/DNF, same seats and lobby.\n",
                    cup,players,players*pk::HeatCount);
    }
}
}
int main(){Test(2);Test(8);TestSeries(2);TestSeries(8);}
