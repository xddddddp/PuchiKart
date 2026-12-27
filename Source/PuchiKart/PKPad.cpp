#include "PKPad.h"
#if WITH_ENGINE
#include "CoreMinimal.h"
#include "Windows/WindowsHWrapper.h"
#include "Windows/AllowWindowsPlatformTypes.h"
THIRD_PARTY_INCLUDES_START
#else
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
#include <Xinput.h>
#if WITH_ENGINE
THIRD_PARTY_INCLUDES_END
#include "Windows/HideWindowsPlatformTypes.h"
#endif

static float StickPK(int V) {
    const int Mag=V<0?-V:V;
    if(Mag<=6400)return 0.f;
    return float((Mag>32767?32767:Mag)-6400)/(V<0?-26367.f:26367.f);
}
void FPKPad::Read(int Index,unsigned Buttons,int XAxis,int YAxis,int Brake,int Gas) {
    Pressed=Buttons&~(Index==Slot?Held:0u);
    Held=Buttons;Slot=Index;
    LX=StickPK(XAxis);LY=StickPK(YAxis);
    LT=Brake<20?0.f:(Brake-20)/235.f;RT=Gas<20?0.f:(Gas-20)/235.f;
}
int FPKPad::Poll(FPKPad (&Pads)[2]) {
    int Count=0;
#if WITH_ENGINE
    unsigned long PID=0;
    GetWindowThreadProcessId(GetForegroundWindow(),&PID);
    if(PID==GetCurrentProcessId())
#endif
    for(unsigned i=0;i<XUSER_MAX_COUNT&&Count<2;++i) {
        static unsigned long long RetryPK[XUSER_MAX_COUNT]{};
        const auto Now=GetTickCount64();
        if(Now<RetryPK[i])continue;
        XINPUT_STATE State{};
        if(XInputGetState(i,&State)!=0){RetryPK[i]=Now+600;continue;}
        const auto& Pad=State.Gamepad;
        Pads[Count++].Read(int(i),Pad.wButtons,Pad.sThumbLX,Pad.sThumbLY,Pad.bLeftTrigger,Pad.bRightTrigger);
    }
    for(int i=Count;i<2;++i)Pads[i].Read(-1,0,0,0,0,0);
    return Count;
}
