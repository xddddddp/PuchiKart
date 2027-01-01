#pragma once
#include <algorithm>
#include <cmath>

namespace pk {
struct Gesture {
    static constexpr double Clip=40125./32000., Rest=3.;
    double visible=0.,lock=0.,window=0.,held=0.;
    int presses=0;
    bool Tap(double dt,bool down,bool edge) {
        held=down?held+dt:0.;
        window=std::max(0.,window-dt);
        if(window<=0. || held>.19 || lock>0.)presses=0;
        if(!edge || lock>0.)return false;
        if(!presses)window=.82;
        if(++presses<3)return false;
        window=0.;presses=0;
        return true;
    }
    bool Play(double dt,bool requested) {
        visible=std::max(0.,visible-dt);
        lock=std::max(0.,lock-dt);
        if(!requested || lock>1e-7)return false;
        visible=Clip;lock=Clip+Rest;
        return true;
    }
};
// Dimensions in metres shared with the renderer. No route or lap counter.
struct Paddock {
    static constexpr double HalfX=78., HalfY=60., Radius=1.14;
    struct Island {double x,y,r;};
    inline static constexpr Island Islands[]={{0,-28,3.4},{0,28,3.4},{47,-21,2.3},{47,21,2.3},{-47,-21,2.3},{-47,21,2.3}};
    double x=-33.,y=0.,yaw=0.,vx=0.,vy=0.,turn=0.,slide=0.,delay=0.;
    bool bump=false;
    double Speed() const {return std::hypot(vx,vy);}
    void Contact(double nx,double ny,double depth) {
        if(depth<=0.)return;
        x+=depth*nx; y+=depth*ny;
        const double close=-(vx*nx+vy*ny);
        if(close<=0.)return;
        if(close>2. && delay<=0.){bump=true;delay=.36;}
        const double keep=.985-.36*std::min(1.,close/16.);
        vx=keep*(vx+close*nx)+.09*close*nx;
        vy=keep*(vy+close*ny)+.09*close*ny;
    }
    void Step(double dt,double gas,double brake,double axis,bool drift) {
        bump=false;
        dt=std::clamp(dt,0.,.12);
        const int n=std::max(1,int(std::ceil(dt*120.)));
        const double h=dt/n;
        for(int k=0;k<n;++k) {
            delay=std::max(0.,delay-h);
            const double f=vx*std::cos(yaw)+vy*std::sin(yaw);
            turn+=(axis-turn)*(1.-std::exp(-11.*h));
            slide+=((drift&&f>5.?1.:0.)-slide)*(1.-std::exp(-7.*h));
            yaw+=h*turn*(1.68+slide*.59)*std::clamp(f*.22,-1.,1.);
            const double cs=std::cos(yaw),sn=std::sin(yaw);
            const double lateral=(vy*cs-vx*sn)*std::exp(-(10.5-7.1*slide)*h);
            double v=cs*vx+sn*vy;
            v+=h*(gas*14.-brake*(v>0.?22.:8.)-.015*v*std::abs(v));
            v=std::copysign(std::max(0.,std::abs(v)-h*(gas+brake<.05?4.:.5)),v);
            v=std::clamp(v,-8.,30.);
            vx=v*cs-lateral*sn;vy=v*sn+lateral*cs;
            x+=h*vx;y+=h*vy;
            Contact(-1.,0.,x+Radius-HalfX);Contact(1.,0.,-x+Radius-HalfX);
            Contact(0.,-1.,y+Radius-HalfY);Contact(0.,1.,-y+Radius-HalfY);
            for(const auto& island:Islands) {
                const double dx=x-island.x,dy=y-island.y,d=std::hypot(dx,dy);
                Contact(d>1e-6?dx/d:1.,d>1e-6?dy/d:0.,island.r+Radius-d);
            }
        }
    }
};
}
