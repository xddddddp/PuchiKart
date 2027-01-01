// Run from the project root. Accepts the path to the shipped mono WAV.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../../Source/PuchiKart/Sim/Paddock.h"
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>

using pk::Paddock;
using pk::Gesture;
namespace {
constexpr double pi=3.141592653589793,eps=1.e-8;
constexpr double steps[]={1./240,1./144,1./120,1./60,1./30,1./20,1./15,.12,.37};
int calls=0,contacts=0;

void clear(const Paddock& p) {
    assert(std::isfinite(p.x+p.y+p.vx+p.vy+p.Speed()+p.yaw+p.turn+p.slide+p.delay));
    assert(std::abs(p.x)+p.Radius<=p.HalfX+eps);
    assert(std::abs(p.y)+p.Radius<=p.HalfY+eps);
    assert(std::abs(p.turn)<=1.+eps && p.slide>=0. && p.slide<=1.+eps);
    for(const auto& s:p.Islands)
        assert(std::hypot(p.x-s.x,p.y-s.y)+eps>=s.r+p.Radius);
}

void drive(Paddock& p,double dt,double gas,double brake,double axis,bool drift) {
    const double x=p.x,y=p.y;
    p.Step(dt,gas,brake,axis,drift);
    ++calls;
    if(p.bump)++contacts;
    clear(p);
    const double dx=p.x-x,dy=p.y-y,len=std::hypot(dx,dy);
    assert(len<=30.0001*std::clamp(dt,0.,.12)+eps);
    if(len<eps)return;
    for(const auto& s:p.Islands) {
        // A chord between frame endpoints may cut across the rounded bumper
        // allowance. Even the longest legal step must miss the island itself.
        const double t=std::clamp(((s.x-x)*dx+(s.y-y)*dy)/(len*len),0.,1.);
        const double gap=std::hypot(x+t*dx-s.x,y+t*dy-s.y)-s.r;
        assert(gap>=0.);
        if(dt<=1./120.)assert(gap>=p.Radius-.003);
    }
}

void obstacles() {
    int strikes=0;
    for(const auto& island:Paddock::Islands) {
        Paddock embedded;
        embedded.x=island.x;embedded.y=island.y;
        embedded.Step(1./60.,0.,0.,0.,false);
        clear(embedded);
        for(double dt:steps)for(int ray=0;ray<120;++ray)for(bool reverse:{false,true}) {
            const double radial=ray*pi/60.,nx=std::cos(radial),ny=std::sin(radial);
            Paddock p;
            const double start=island.r+p.Radius+2.8;
            p.x=island.x+nx*start;p.y=island.y+ny*start;
            p.yaw=radial+(reverse?0.:pi);
            const double speed=reverse?8.:30.;
            p.vx=-nx*speed;p.vy=-ny*speed;
            clear(p);
            for(int i=0;i<160&&!p.bump;++i)
                drive(p,dt,reverse?0.:1.,reverse?1.:0.,0.,false);
            assert(p.bump && p.Speed()<speed*.18);
            // A head-on hit must stay on the entry side, including at low FPS.
            assert((p.x-island.x)*nx+(p.y-island.y)*ny>=island.r+p.Radius-eps);
            ++strikes;
        }
    }
    int corners=0;
    for(double dt:steps)for(int a:{-1,1})for(int b:{-1,1}) {
        Paddock p;
        p.x=a*(p.HalfX-p.Radius-.02); p.y=b*(p.HalfY-p.Radius-.02);
        p.yaw=std::atan2(double(b),double(a));
        p.vx=30.*std::cos(p.yaw); p.vy=30.*std::sin(p.yaw);
        drive(p,dt,1.,0.,0.,false);
        assert(p.bump && p.Speed()<3.);
        for(int i=0;i<50;++i) {
            drive(p,dt,1.,0.,0.,false);
            assert(!p.bump);
        }
        ++corners;
    }
    std::printf("PASS %d radial hits on six islands, forward and reverse, %d corner hits, no crossings.\n",strikes,corners);
}

Paddock maneuver(int hz,double axis) {
    Paddock p;
    clear(p);
    for(int i=0;i<hz;++i)drive(p,1./hz,1.,0.,0.,false);
    assert(p.vx>12. && p.x>-27. && std::abs(p.y)<eps);
    for(int i=0;i<hz;++i)drive(p,1./hz,1.,0.,axis,true);
    assert(p.y*axis>4. && p.yaw*axis>1. && p.slide>.99);
    for(int i=0;i<hz;++i)drive(p,1./hz,0.,0.,0.,false);
    assert(p.slide<.002);
    return p;
}

void handling() {
    const Paddock ref=maneuver(120,1.);
    for(int hz:{20,30,40,60,120,144,240})for(double axis:{-1.,1.}) {
        auto p=maneuver(hz,axis);
        const double tol=120%hz==0?eps:.28;
        assert(std::hypot(ref.x-p.x,ref.y-axis*p.y)<tol);
        assert(std::abs(ref.yaw-axis*p.yaw)<tol);
        Paddock reverse;
        for(int i=0;i<2*hz;++i)drive(reverse,1./hz,0.,1.,0.,false);
        assert(reverse.x<-43. && std::abs(reverse.vx+8.)<eps);
        for(int i=0;i<hz;++i)drive(reverse,1./hz,0.,1.,axis,true);
        assert(reverse.yaw*axis<-.9 && reverse.slide==0.);
        for(int i=0;i<3*hz;++i)drive(reverse,1./hz,0.,0.,0.,false);
        assert(reverse.Speed()<eps);
    }
    Paddock p;
    p.vx=17.;
    for(double dt:{-2.,0.})drive(p,dt,0.,1.,1.,true);
    assert(p.x==-33.&&p.vx==17.&&p.yaw==0.);
    Paddock q=p;
    drive(p,2.,1.,0.,.65,true);
    drive(q,.12,1.,0.,.65,true);
    assert(p.x==q.x&&p.y==q.y&&p.vx==q.vx&&p.vy==q.vy&&p.yaw==q.yaw);
    std::puts("PASS mirrored steering and drift, reverse, release to stop, 20-240 Hz and dt clamped to [0,0.12].");
}

void endurance() {
    std::uint32_t state=713;
    auto next=[&](){state=1664525u*state+1013904223u;return state;};
    for(int run=0;run<64;++run) {
        Paddock p;
        p.yaw=run*pi/32.;
        for(int block=0;block<240;++block) {
            const double axis=(int(next()%9)-4)*.25;
            const bool braking=next()%5==0,drift=next()%2==0;
            for(int j=0;j<20;++j)drive(p,steps[next()%9],braking?0.:1.,braking?1.:0.,axis,drift);
        }
    }
    assert(contacts>14000);
    std::printf("PASS %d checked steps, %d bumps, 64 mixed-dt endurance runs, no escape.\n",calls,contacts);
}

std::uint32_t u32(std::ifstream& f) {
    std::uint32_t word=0;
    f.read(reinterpret_cast<char*>(&word),4);
    assert(f);
    return word;
}

double duration(const char* path) {
    std::ifstream f(path,std::ios::binary);
    assert(f && u32(f)==0x46464952u);
    u32(f);
    assert(u32(f)==0x45564157u);
    std::uint32_t byteRate=0;
    for(;;) {
        const auto id=u32(f),size=u32(f);
        const auto start=f.tellg();
        if(id==0x20746d66u) {
            assert(size>=16 && u32(f)==0x00010001u);
            assert(u32(f)==32000);
            byteRate=u32(f);
        } else if(id==0x61746164u) {
            assert(byteRate==64000);
            return double(size)/byteRate;
        }
        f.seekg(start+std::streamoff(size+(size&1)));
    }
}

void gestures(const char* file) {
    const double clip=duration(file);
    assert(clip==Gesture::Clip&&Gesture::Rest==3.);
    for(int hz:{20,30,60,120,144,240}) {
        const double h=1./hz;
        Gesture held;
        for(int tick=0;tick<hz*2;++tick) {
            assert(!held.Tap(h,true,tick==0));
            if(tick>hz*.19)assert(held.held>.19 && held.presses==0);
        }
        assert(!held.Tap(h,false,false)&&held.held==0.);
        // Two light taps and a pause outside the 820 ms window cannot trigger.
        assert(!held.Tap(h,true,true));
        assert(!held.Tap(h,false,false));
        assert(!held.Tap(h,true,true));
        assert(!held.Tap(.83,false,false));
        assert(!held.Tap(h,true,true));
        assert(!held.Tap(h,false,false));
        assert(!held.Tap(h,true,true));
        for(int i=0;i<hz/3;++i)assert(!held.Tap(h,true,false));
        assert(held.presses==0);
        for(bool pad:{false,true}) {
            Gesture players[8];
            for(int slot=0;slot<8;++slot) {
                auto& g=players[slot];
                for(int j=0;j<3;++j) {
                    if(j)assert(!g.Tap(.1,false,false));
                    assert(g.Tap(h,pad,true)==(j==2));
                    assert(g.held<.19);
                }
                assert(g.Play(h,true)&&g.visible==clip&&g.lock==clip+3.);
            }
            for(int slot=0;slot<8;++slot) {
                auto& g=players[slot];
                int ticks=0;
                while((ticks+1)*h<clip+3.-1.e-7) {
                    ++ticks;
                    assert(!g.Tap(h,pad&&ticks%2==1,ticks%2==1));
                    // Also reject repeated requests coming directly from network input.
                    assert(!g.Play(h,true));
                    assert(std::abs(g.visible-std::max(0.,clip-ticks*h))<eps);
                    assert(std::abs(g.lock-(clip+3.-ticks*h))<eps);
                }
                assert(!g.visible && g.lock>0. && g.presses==0);
                assert(g.Play(h,true)&&g.visible==clip);
            }
        }
    }
    Gesture exact;
    assert(exact.Play(0.,true));
    assert(!exact.Play(clip,true)&&exact.visible==0.&&exact.lock==3.);
    assert(!exact.Play(2.999,true));
    assert(exact.Play(.001,true));
    std::printf("PASS gesture: 8 slots, 6 frame rates, controller + keyboard, hold for rear, triple tap, WAV %.8f s + 3 s cooldown.\n",clip);
}
}

int main(int argc,char** argv) {
    handling();
    obstacles();
    endurance();
    gestures(argc>1?argv[1]:"MediaSource/Emote.wav");
}
