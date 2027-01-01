#include "Network.h"

#if defined(WITH_ENGINE) && WITH_ENGINE
#include "CoreMinimal.h"
#include "Windows/AllowWindowsPlatformTypes.h"
THIRD_PARTY_INCLUDES_START
#else
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#if defined(WITH_ENGINE) && WITH_ENGINE
THIRD_PARTY_INCLUDES_END
#include "Windows/HideWindowsPlatformTypes.h"
#endif

#include <algorithm>
#include <cmath>
#include <cstring>

namespace pk {
namespace {
using Byte = unsigned char;
constexpr int Header = 4;
constexpr int CommandSize = 4;
constexpr int PacketSize = Header + 5 + Drivers*CommandSize;
constexpr int MaxFrames = 300;
constexpr double TickSeconds = 1./60.;
constexpr double ReadyTimeout = 120.;
constexpr double IdleTimeout = 10.;
constexpr Byte Version = 13;
enum class Code : Byte { Hello=1, Lobby, Setup, Loaded, Play, Command, Sync, Alive, Finished, Reopen, Totals, NextHeat };
using Packet = std::array<Byte,PacketSize>;
static_assert(Drivers<=8 && 8+2*Drivers<=PacketSize-Header);

int Payload(Code type) {
    switch (type) {
    case Code::Hello: return 7;
    case Code::Lobby: return 9+2*Drivers;
    case Code::Totals: return 3*Drivers;
    case Code::NextHeat: return 1;
    case Code::Setup: return 6+Drivers*2;
    case Code::Loaded: case Code::Play: case Code::Alive:
    case Code::Finished: case Code::Reopen: return 0;
    case Code::Command: return CommandSize;
    case Code::Sync: return 5+Drivers*CommandSize;
    }
    return -1;
}
Packet Message(Code type) { return {'P','K',Version,Byte(type)}; }
void Pack32(Byte* p,unsigned n) {
    for (int i=0;i<4;++i) p[i]=Byte(n>>(i*8));
}
unsigned Unpack32(const Byte* p) {
    return unsigned(p[0]) | unsigned(p[1])<<8 | unsigned(p[2])<<16 | unsigned(p[3])<<24;
}
bool Choice(int pilot,int vehicle) { return pilot>=0 && pilot<PilotCount && vehicle>=0 && vehicle<VehicleCount; }
bool Legal(const Grid& grid) {
    if (grid.map<0 || grid.map>=TrackCount || grid.series<0 || grid.series>SeriesCount ||
        grid.heat<0 || grid.heat>=HeatCount || grid.map!=Course(grid.series,grid.heat,grid.map)) return false;
    for (int i=0;i<Drivers;++i) if (!Choice(grid.pilots[i],grid.cars[i])) return false;
    return true;
}
Byte Quant(double v) {
    if (!std::isfinite(v)) return 0;
    return Byte(std::clamp(v,0.,1.)*255.+.5);
}
void PackCommand(Byte* dst,const Input& in) {
    dst[0]=Quant(in.throttle); dst[1]=Quant(in.brake);
    const double steer=std::isfinite(in.steer) ? std::clamp(in.steer,-1.,1.) : 0.;
    dst[2]=Byte((steer+1.)*127.+.5);
    dst[3]=Byte(unsigned(in.drift) | unsigned(in.shiftUp)<<1 | unsigned(in.shiftDown)<<2 |
        unsigned(in.use)<<3 | unsigned(in.back)<<4 | unsigned(in.recover)<<5 | unsigned(in.assisted)<<6 | unsigned(in.emote)<<7);
}
bool ReadCommand(const Byte* src,Input& in) {
    if (src[2]==255) return false;
    in.throttle=src[0]/255.; in.brake=src[1]/255.; in.steer=(int(src[2])-127)/127.;
    in.drift=(src[3]&1)!=0; in.shiftUp=(src[3]&2)!=0; in.shiftDown=(src[3]&4)!=0;
    in.use=(src[3]&8)!=0; in.back=(src[3]&16)!=0; in.recover=(src[3]&32)!=0;
    in.assisted=(src[3]&64)!=0; in.emote=(src[3]&128)!=0;
    return true;
}
// Preserve press edges between physics frames, even at a high render rate.
// A later steering/trigger update must not erase an earlier use or shift.
void Merge(Input& pending,const Input& sample) {
    pending.throttle=sample.throttle; pending.brake=sample.brake;
    pending.steer=sample.steer; pending.drift=sample.drift; pending.assisted=sample.assisted;
    pending.shiftUp|=sample.shiftUp; pending.shiftDown|=sample.shiftDown;
    pending.recover|=sample.recover; pending.emote|=sample.emote;
    if (sample.use) pending.back=sample.back;
    pending.use|=sample.use;
}
void ClearEdges(Input& in) {
    in.shiftUp=in.shiftDown=in.use=in.back=in.recover=in.emote=false;
}
bool PendingError(int error) {
    return error==WSAEWOULDBLOCK || error==WSAEINPROGRESS || error==WSAEALREADY;
}
void Drop(SOCKET& socketId) {
    if (socketId!=INVALID_SOCKET) closesocket(socketId);
    socketId=INVALID_SOCKET;
}
bool Configure(SOCKET socketId) {
    u_long nonblocking=1;
    const int yes=1;
    return ioctlsocket(socketId,FIONBIO,&nonblocking)==0 &&
        setsockopt(socketId,IPPROTO_TCP,TCP_NODELAY,reinterpret_cast<const char*>(&yes),sizeof(yes))==0;
}
struct Peer {
    PacketTransport* transport=nullptr;
    int link=-1;
    SOCKET socketId=INVALID_SOCKET;
    bool loaded=false;
    double silence=0;
    std::array<Byte,4096> incoming{};
    std::array<Byte,8192> outgoing{};
    int received=0, queued=0;
    bool Present() const { return transport?link>=0:socketId!=INVALID_SOCKET; }
    void Reset() {
        if(transport && link>=0)transport->CloseLink(link);
        transport=nullptr;link=-1;
        Drop(socketId); loaded=false; silence=0; received=queued=0;
    }
    bool Flush() {
        if (queued==0) return true;
        const int n=transport?transport->Send(link,outgoing.data(),queued):
            send(socketId,reinterpret_cast<const char*>(outgoing.data()),queued,0);
        if(transport && n<=0)return n==0;
        if (n==SOCKET_ERROR) return PendingError(WSAGetLastError());
        if (n<=0) return false;
        queued-=n;
        if (queued>0) std::memmove(outgoing.data(),outgoing.data()+n,queued);
        return true;
    }
    bool Push(const Packet& packet) {
        const int n=Header+Payload(Code(packet[3]));
        if (!Present() || n<=0 || queued+n>int(outgoing.size())) return false;
        std::memcpy(outgoing.data()+queued,packet.data(),n);
        queued+=n;
        return Flush();
    }
};
}

struct Network::State {
    PacketTransport* transport=nullptr;
    SOCKET listener=INVALID_SOCKET;
    Peer peers[Drivers];
    bool hosting=false, connecting=false, started=false, running=false, ready=false;
    bool localVote=false, dirty=true, finished=false;
    int slot=-1, pilot=-1, vehicle=-1;
    unsigned mask=0, sequence=0, votes=0, revision=0, results=0;
    double age=0, heartbeat=0, accumulator=0, loading=0;
    Grid setup{};
    Standings scores{};
    bool scored=false;
    bool More() const {return setup.series>0 && setup.heat+1<HeatCount;}
    void NextHeat() {
        ++setup.heat;
        setup.map=Course(setup.series,setup.heat,setup.map);
        ready=running=finished=scored=false;
        sequence=results=0; readIndex=count=0;
        heartbeat=loading=accumulator=0.;
        pending={};
        for(Peer& member:peers) member.loaded=false;
        if(hosting) {
            Packet p=Message(Code::NextHeat);
            p[4]=Byte(setup.heat);
            Broadcast(p);
        }
    }
    std::array<Input,Drivers> pending{};
    std::array<Frame,MaxFrames> frames{};
    int readIndex=0, count=0;
    ~State() {
        Drop(listener);
        for (Peer& p:peers) p.Reset();
        if(!transport)WSACleanup();
    }
    void Detach(int i) {
        mask&=~(1u<<i);
        votes&=mask;
        results&=mask;
        dirty=true;
        peers[i].Reset();
        pending[i]={};
    }
    void Broadcast(const Packet& p) {
        for (int i=1;i<Drivers;++i)
            if ((mask&(1u<<i)) && !peers[i].Push(p)) Detach(i);
    }
    void ChoiceAt(int index,int driver,int car,bool vote) {
        const unsigned bit=1u<<index;
        if (!(mask&bit) || setup.pilots[index]!=driver || setup.cars[index]!=car ||
            bool(votes&bit)!=vote) dirty=true;
        mask|=bit;
        setup.pilots[index]=driver; setup.cars[index]=car;
        votes=vote ? (votes|bit) : (votes&~bit);
    }
    bool Hello() {
        Packet out=Message(Code::Hello);
        out[4]=Byte(pilot); out[5]=Byte(vehicle); out[6]=Byte(localVote);
        Pack32(out.data()+7,revision);
        return peers[0].Push(out);
    }
    void Lobby() {
        Packet out=Message(Code::Lobby);
        dirty=false;
        out[7]=Byte(setup.map);
        out[12+2*Drivers]=Byte(setup.series);
        Pack32(out.data()+8,revision);
        for (int i=0;i<Drivers;++i) {
            out[12+i*2]=Byte(setup.pilots[i]);
            out[13+i*2]=Byte(setup.cars[i]);
        }
        for (int i=1;i<Drivers;++i) if (mask&(1u<<i)) {
            out[4]=Byte(i); out[5]=Byte(mask); out[6]=Byte(votes);
            if (!peers[i].Push(out)) Detach(i);
        }
    }
    void Reopen() {
        // Keep each wire buffer. The final tick and reset packet can both
        // still be fragmented in an ordered stream.
        if (hosting) {
            Broadcast(Message(Code::Reopen));
            if (transport) transport->Reopen();
        }
        ++revision;
        setup.heat=0;
        setup.map=Course(setup.series,0,setup.map);
        started=running=ready=finished=localVote=false;
        results=sequence=votes=0;
        heartbeat=loading=accumulator=0;
        readIndex=count=0;
        pending={};
        for (Peer& member:peers) member.loaded=false;
        dirty=true;
    }
    void Barrier() {
        if (!hosting || !started || running || !ready) return;
        for (int i=1;i<Drivers;++i)
            if ((mask&(1u<<i)) && !peers[i].loaded) return;
        running=true;
        Broadcast(Message(Code::Play));
    }
    bool Dispatch(int i,Code type,const Byte* p) {
        Peer& peer=peers[i];
        if (type==Code::Alive) return true;
        if (hosting) {
            if (type==Code::Hello && Choice(p[0],p[1]) && p[2]<=1) {
                // The hello may have been sent before the setup packet arrived.
                // Never count a vote cast before the host changed tracks.
                if (!started) ChoiceAt(i,p[0],p[1],p[2] && Unpack32(p+3)==revision);
                return true;
            }
            if (type==Code::Loaded && started && !running) {
                peer.loaded=true;
                return true;
            }
            if (type==Code::Finished) {
                if (running) results|=1u<<i;
                return true;
            }
            if (type==Code::Command) {
                Input sample;
                if (!ReadCommand(p,sample)) return false;
                if (running && !finished) Merge(pending[i],sample);
                return true;
            }
            return false;
        }
        if (type==Code::Totals && running && setup.series) {
            for(int k=0;k<Drivers;++k) {
                if(p[3*k]>60 || p[3*k+1]>HeatCount || p[3*k+2]>Drivers)return false;
                scores.points[k]=p[3*k];scores.wins[k]=p[3*k+1];scores.last[k]=p[3*k+2];
            }
            scored=true;
            return true;
        }
        if (type==Code::NextHeat && running && finished && scored && More() && p[0]==setup.heat+1) {
            NextHeat(); return true;
        }
        if (type==Code::Reopen && started) { Reopen(); return true; }
        if (type==Code::Lobby && !started) {
            if (p[0]<1 || p[0]>=Drivers || !(p[1]&1) || !(p[1]&(1u<<p[0])) || (p[2]&~p[1])) return false;
            slot=p[0]; mask=p[1]; votes=p[2]; setup.map=p[3];setup.series=p[8+2*Drivers];setup.heat=0;
            if (revision!=Unpack32(p+4)) { revision=Unpack32(p+4); localVote=false; }
            for (int k=0;k<Drivers;++k) {
                setup.pilots[k]=p[8+2*k]; setup.cars[k]=p[9+2*k];
            }
            return Legal(setup);
        }
        if (type==Code::Setup && !started && slot>=1) {
            setup.map=p[0]; setup.seed=Unpack32(p+1);
            setup.series=p[5+2*Drivers]; setup.heat=0; scores={};scored=false;
            for (int k=0;k<Drivers;++k) {
                setup.pilots[k]=p[5+2*k];
                setup.cars[k]=p[6+2*k];
            }
            if (!Legal(setup)) return false;
            started=true; loading=0; return true;
        }
        if (type==Code::Play && ready && !running) {
            running=true; return true;
        }
        if (type==Code::Sync && running && (finished || count<MaxFrames)) {
            if (Unpack32(p)!=sequence || !(p[4]&1) || !(p[4]&(1u<<slot))) return false;
            Frame& f=frames[(readIndex+count)%MaxFrames];
            f.mask=mask=p[4];
            for (int k=0;k<Drivers;++k)
                if (!ReadCommand(p+5+k*CommandSize,f.inputs[k])) return false;
            ++sequence;
            // A client which reached its results early must still drain
            // the stream instead of filling the frame ring while waiting.
            if (!finished) ++count;
            return true;
        }
        return false;
    }
    bool Receive(int i,double dt) {
        Peer& peer=peers[i];
        peer.silence+=dt;
        if (!peer.Flush()) return false;
        // One bounded read per poll. Preserve partial TCP records across calls.
        const int capacity=int(peer.incoming.size())-peer.received;
        const int n=transport?transport->Receive(peer.link,peer.incoming.data()+peer.received,capacity):
            recv(peer.socketId,reinterpret_cast<char*>(peer.incoming.data()+peer.received),capacity,0);
        if (transport?n<0:(n==0 || (n==SOCKET_ERROR && !PendingError(WSAGetLastError())))) return false;
        if (n>0) peer.received+=n;
        int consumed=0;
        while (peer.received-consumed>=Header) {
            const Byte* p=peer.incoming.data()+consumed;
            if (p[0]!='P'||p[1]!='K'||p[2]!=Version) return false;
            const Code type=Code(p[3]);
            const int length=Payload(type);
            if (length<0) return false;
            if (peer.received-consumed<Header+length) break;
            if (!Dispatch(i,type,p+Header)) return false;
            consumed+=Header+length;
            peer.silence=0;
        }
        peer.received-=consumed;
        if (consumed && peer.received)
            std::memmove(peer.incoming.data(),peer.incoming.data()+consumed,peer.received);
        return peer.silence<(started&&!running?ReadyTimeout:(transport?30.:IdleTimeout));
    }
};

Network::~Network() { Close(); }
void Network::Close() {
    delete state_;
    state_=nullptr;
    error_="";
}
bool Network::Fail(const char* error) {
    Close();
    error_=error;
    return false;
}
bool Network::Host(int port) { return Open(port,nullptr); }
bool Network::OpenOnline(PacketTransport& transport) {
    Close();
    if(!transport.Hosting() && transport.HostLink()<0)return Fail("Host connection unavailable.");
    state_=new State;
    State& s=*state_;
    s.transport=&transport;s.hosting=transport.Hosting();
    if(s.hosting){s.slot=0;s.mask=1;}
    else {s.peers[0].transport=&transport;s.peers[0].link=transport.HostLink();}
    return true;
}
bool Network::Join(const char* ipv4,int port) {
    if (!ipv4 || !*ipv4) return Fail("Enter the host IPv4 address.");
    return Open(port,ipv4);
}
bool Network::Open(int port,const char* ipv4) {
    Close();
    if (port<1 || port>65535) return Fail("Port must be 1 to 65535.");
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2,2),&wsa)!=0) return Fail("Cannot start Winsock.");
    state_=new State;
    State& s=*state_;
    sockaddr_in addr{};
    addr.sin_family=AF_INET;
    addr.sin_port=htons(static_cast<unsigned short>(port));
    s.hosting=ipv4==nullptr;
    SOCKET& socketId=s.hosting?s.listener:s.peers[0].socketId;
    socketId=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    if (socketId==INVALID_SOCKET || !Configure(socketId)) return Fail("Cannot configure TCP.");
    if (s.hosting) {
        const int yes=1;
#if defined(PK_LOOPBACK_TEST)
        addr.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
#else
        addr.sin_addr.s_addr=htonl(INADDR_ANY);
#endif
        if (setsockopt(socketId,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,reinterpret_cast<const char*>(&yes),sizeof(yes))!=0 ||
            bind(socketId,reinterpret_cast<sockaddr*>(&addr),sizeof(addr))==SOCKET_ERROR ||
            listen(socketId,Drivers-1)==SOCKET_ERROR) return Fail("Cannot host on this port.");
        s.slot=0; s.mask=1;
    } else {
        if (InetPtonA(AF_INET,ipv4,&addr.sin_addr)!=1 || addr.sin_addr.s_addr==INADDR_ANY ||
            addr.sin_addr.s_addr==INADDR_BROADCAST) return Fail("Invalid IPv4 address.");
        if (connect(socketId,reinterpret_cast<sockaddr*>(&addr),sizeof(addr))==SOCKET_ERROR) {
            if (!PendingError(WSAGetLastError())) return Fail("Host unreachable.");
            s.connecting=true;
        }
    }
    return true;
}
void Network::Poll(double dt,int pilot,int vehicle,int map,int series) {
    if (!state_ || !std::isfinite(dt) || dt<0) return;
    State& s=*state_;
    s.age+=dt;
    s.heartbeat-=dt;
    if (s.started && (!s.running || s.finished)) s.loading+=dt;
    const bool changed=!s.started && (s.pilot!=pilot || s.vehicle!=vehicle);
    if (changed) {
        if (!Choice(pilot,vehicle)) { Fail("Invalid pilot or kart."); return; }
        s.pilot=pilot; s.vehicle=vehicle; s.localVote=false;
    }
    if (s.hosting) {
        if (!s.started) {
            map=Course(series,0,map);
            if (map<0 || map>=TrackCount || series<0 || series>SeriesCount) { Fail("Invalid track."); return; }
            if (map!=s.setup.map || series!=s.setup.series) {
                s.setup.series=series;
                s.setup.map=map; ++s.revision;
                s.votes=0; s.localVote=false; s.dirty=true;
            }
            s.ChoiceAt(0,pilot,vehicle,s.localVote);
        }
        // Keep the listening socket through every race, but reject attempts
        // to join in progress. EOS applies the same gate at the transport.
        if (!s.started || !s.transport) {
            for (int k=1;k<Drivers;++k) {
                if(s.transport) {
                    const int incomingLink=s.transport->Accept();
                    if(incomingLink<0)break;
                    int available=1;
                    while(available<Drivers && s.peers[available].Present())++available;
                    if(available==Drivers)s.transport->CloseLink(incomingLink);
                    else {s.peers[available].transport=s.transport;s.peers[available].link=incomingLink;}
                    continue;
                }
                SOCKET incoming=accept(s.listener,nullptr,nullptr);
                if (incoming==INVALID_SOCKET) {
                    if (!PendingError(WSAGetLastError()) && WSAGetLastError()!=WSAECONNRESET)
                        Fail("Lobby unavailable.");
                    break;
                }
                int freeIndex=1;
                while (freeIndex<Drivers && s.peers[freeIndex].Present()) ++freeIndex;
                if (s.started || freeIndex==Drivers || !Configure(incoming)) Drop(incoming);
                else s.peers[freeIndex].socketId=incoming;
            }
            if (!state_) return;
        }
        for (int i=1;i<Drivers;++i) {
            Peer& p=s.peers[i];
            if (!p.Present()) continue;
            if (!s.Receive(i,dt) || (s.started && !s.running && !p.loaded && s.loading>=ReadyTimeout))
                s.Detach(i);
        }
        // Do not let a slow renderer lose the last frames. A still-connected
        // peer with a divergent simulation can recover at the next lobby.
        if (s.finished && (s.results==s.mask || s.loading>=30.)) {
            if(s.More()) {
                if(s.loading>=Intermission) {
                    for(int i=1;i<Drivers;++i)if((s.mask&~s.results)&(1u<<i))s.Detach(i);
                    s.NextHeat();
                }
            } else s.Reopen();
        }
        if (!s.started && (s.dirty || s.heartbeat<=0)) {
            s.Lobby(); s.heartbeat=1.;
        } else if (s.heartbeat<=0) {
            s.Broadcast(Message(Code::Alive)); s.heartbeat=1.;
        }
        s.Barrier();
        if (s.running && !s.finished) s.accumulator=std::min(.25,s.accumulator+dt);
        return;
    }
    Peer& host=s.peers[0];
    if (s.connecting) {
        fd_set writes,errors;
        FD_ZERO(&writes); FD_ZERO(&errors);
        FD_SET(host.socketId,&writes); FD_SET(host.socketId,&errors);
        timeval now{0,0};
        const int n=select(0,nullptr,&writes,&errors,&now);
        if (n==SOCKET_ERROR || FD_ISSET(host.socketId,&errors) || s.age>=IdleTimeout) {
            Fail("Connection refused or timed out."); return;
        }
        if (!n) return;
        s.connecting=false;
    }
    if (!s.Receive(0,dt)) { Fail("Host disconnected, timed out or incompatible."); return; }
    if (!s.started && (s.heartbeat<=0 || changed)) {
        if (!s.Hello()) { Fail("Cannot join lobby."); return; }
        s.heartbeat=1.;
    } else if (s.heartbeat<=0) {
        if (!host.Push(Message(Code::Alive))) { Fail("Connection lost."); return; }
        s.heartbeat=1.;
    }
    if ((s.slot<0 && s.age>=(s.transport?30.:IdleTimeout)) || (s.started&&!s.running&&s.loading>ReadyTimeout+5.))
        Fail("Lobby or loading timeout.");
}
bool Network::SetReady(bool value) {
    if (Slot()<0 || Started() || !Choice(state_->pilot,state_->vehicle)) return false;
    State& s=*state_;
    s.localVote=value;
    if (s.hosting) s.ChoiceAt(0,s.pilot,s.vehicle,value);
    else if (!s.Hello()) return Fail("No se pudo confirmar en la sala.");
    return true;
}
bool Network::LocalReady() const { return state_ && !Started() && state_->localVote; }
bool Network::Occupied(int slot) const {
    return state_ && slot>=0 && slot<Drivers && (state_->mask&(1u<<slot));
}
bool Network::IsReady(int slot) const {
    return Occupied(slot) && !Started() && (state_->votes&(1u<<slot));
}
bool Network::CanStart() const {
    return Server() && !Started() && Count()>=2 && state_->votes==state_->mask;
}
bool Network::Start(Grid grid) {
    if (!CanStart()) { error_="Faltan pilotos por confirmar."; return false; }
    State& s=*state_;
    if (grid.heat!=0 || grid.series!=s.setup.series || grid.map!=s.setup.map || grid.pilots[0]!=s.pilot || grid.cars[0]!=s.vehicle) {
        error_="La selección cambió. Confirma otra vez."; return false;
    }
    for (int i=1;i<Drivers;++i) if (s.mask&(1u<<i)) {
        grid.pilots[i]=s.setup.pilots[i];
        grid.cars[i]=s.setup.cars[i];
    }
    if (!Legal(grid)) { error_="Invalid track or starting grid."; return false; }
    // Two humans may intentionally pick the same driver. Bots fill only
    // the remaining identities, after all player selections are known.
    bool taken[PilotCount]{};
    for (int i=0;i<Drivers;++i) if (s.mask&(1u<<i)) taken[grid.pilots[i]]=true;
    for (int i=1;i<Drivers;++i) if (!(s.mask&(1u<<i))) {
        int& id=grid.pilots[i];
        while (taken[id]) id=(id+1)%PilotCount;
        taken[id]=true;
    }
    if(s.transport)s.transport->Seal();
    for (int i=1;i<Drivers;++i) if (!(s.mask&(1u<<i))) s.Detach(i);
    s.setup=grid; s.scores={};s.scored=false;s.started=true; s.loading=0;
    Packet out=Message(Code::Setup);
    out[4]=Byte(grid.map);
    out[9+2*Drivers]=Byte(grid.series);
    Pack32(out.data()+5,grid.seed);
    for (int i=0;i<Drivers;++i) {
        out[9+2*i]=Byte(grid.pilots[i]);
        out[10+2*i]=Byte(grid.cars[i]);
    }
    s.Broadcast(out);
    if (Count()<2) {
        s.Reopen();
        error_="Se desconectaron los invitados. La sala sigue abierta.";
        return false;
    }
    error_="";
    return true;
}
const Grid& Network::Setup() const {
    static const Grid empty{};
    return state_?state_->setup:empty;
}
void Network::Ready() {
    if (!Started() || state_->ready) return;
    State& s=*state_;
    s.ready=true;
    if (s.hosting) s.Barrier();
    else if (!s.peers[0].Push(Message(Code::Loaded))) Fail("Cannot notify host.");
}
void Network::Submit(const Input& input) {
    if (!Running()) return;
    State& s=*state_;
    if (s.hosting) Merge(s.pending[0],input);
    else {
        Packet p=Message(Code::Command);
        PackCommand(p.data()+Header,input);
        if (!s.peers[0].Push(p)) Fail("Cannot send controls.");
    }
}
bool Network::Next(Frame& frame) {
    if (!Running()) return false;
    State& s=*state_;
    if (!s.hosting) {
        if (!s.count) return false;
        frame=s.frames[s.readIndex];
        s.readIndex=(s.readIndex+1)%MaxFrames;
        --s.count;
        return true;
    }
    if (s.accumulator+1.e-10<TickSeconds) return false;
    s.accumulator-=TickSeconds;
    frame.mask=s.mask;
    Packet out=Message(Code::Sync);
    Pack32(out.data()+Header,s.sequence++);
    out[8]=Byte(frame.mask);
    for (int i=0;i<Drivers;++i) {
        Byte* dst=out.data()+9+i*CommandSize;
        PackCommand(dst,s.pending[i]);
        ReadCommand(dst,frame.inputs[i]);
        ClearEdges(s.pending[i]);
    }
    s.Broadcast(out);
    return true;
}
void Network::EndRace(const Standings& scores) {
    if (!Running()) return;
    State& s=*state_;
    s.finished=true; s.loading=0;
    if (s.hosting) {
        s.results|=1;
        if(s.setup.series) {
            s.scores=scores; s.scored=true;
            Packet totals=Message(Code::Totals);
            for(int k=0;k<Drivers;++k) {
                totals[4+3*k]=Byte(scores.points[k]);
                totals[5+3*k]=Byte(scores.wins[k]);
                totals[6+3*k]=Byte(scores.last[k]);
            }
            s.Broadcast(totals);
        }
    }
    else if (!s.peers[0].Push(Message(Code::Finished))) Fail("No se pudo confirmar el resultado.");
}
const Standings& Network::Scores() const {
    static const Standings empty{};
    return state_?state_->scores:empty;
}
bool Network::ScoresReady() const {return state_&&state_->scored;}
bool Network::Active() const { return state_!=nullptr; }
bool Network::Server() const { return state_ && state_->hosting; }
bool Network::Started() const { return state_ && state_->started; }
bool Network::Running() const { return state_ && state_->running && !state_->finished; }
int Network::Slot() const { return state_?state_->slot:-1; }
int Network::Count() const {
    int count=0;
    if (state_) for (int i=0;i<Drivers;++i) if (state_->mask&(1u<<i)) ++count;
    return count;
}
const char* Network::Error() const { return error_; }
} // namespace pk
