#include "../../Source/PuchiKart/PKPad.h"
#include <cassert>
#include <cstdio>
int main() {
    FPKPad pads[2]{};
    const int connected=FPKPad::Poll(pads);
    std::printf("Windows XInput devices seen (up to two): %d\n",connected);
    auto& p=pads[0];
    p.Read(-1,0,0,0,0,0);
    p.Read(2,FPKPad::A|FPKPad::B|FPKPad::RB,-32768,32767,0,255);
    assert(p.Pressed==0x3200 && p.LX==-1 && p.LY==1 && p.LT==0 && p.RT==1);
    p.Read(2,FPKPad::A|FPKPad::B|FPKPad::RB,3000,6000,5,15);
    assert(!p.Pressed && p.Active(FPKPad::A) && !p.LX && !p.LY && !p.RT && !p.LT);
    p.Read(2,FPKPad::B|FPKPad::LB|FPKPad::Y,23000,-9000,160,140);
    assert(p.Pressed==0x8100 && p.LX>0 && p.LY<0 && p.LT>p.RT);
    p.Read(-1,0,0,0,0,0);
    assert(!p.Held && !p.Pressed && !p.RT && !p.LX);
    p.Read(3,FPKPad::Menu,0,0,0,0);
    assert(p.Edge(16));
    std::puts("PASS XInput polling, synthetic buttons, edges, sticks, triggers and reattachment");
}
