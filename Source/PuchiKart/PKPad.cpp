#include "PKPad.h"
#if WITH_ENGINE
#include "CoreMinimal.h"
#include "Misc/Paths.h"
#include "Windows/WindowsHWrapper.h"
#include "Windows/AllowWindowsPlatformTypes.h"
THIRD_PARTY_INCLUDES_START
#else
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
#include <Xinput.h>
#include <cstring>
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
    if(Brake>=90)Buttons|=BrakeKey;
    if(Gas>=90)Buttons|=GasKey;
    Pressed=Buttons&~(Index==Slot?Held:0u);
    Held=Buttons;Slot=Index;
    LX=StickPK(XAxis);LY=StickPK(YAxis);
    LT=Brake<20?0.f:(Brake-20)/235.f;RT=Gas<20?0.f:(Gas-20)/235.f;
}

// SDL 3.4.22 Win64. Resolve the bundled DLL by absolute path so a missing
// optional driver cannot prevent the editor or the XInput fallback starting.
namespace {
struct FPKInputBridge {
    using ID=unsigned;
    using Port=void*;
    HMODULE Library=nullptr;
    bool Tried=false;
    bool (*Init)(unsigned)=nullptr;
    void (*Quit)(unsigned)=nullptr;
    void (*EnableJoy)(bool)=nullptr;
    void (*EnablePad)(bool)=nullptr;
    void (*Refresh)()=nullptr;
    ID* (*List)(int*)=nullptr;
    void (*FreeList)(void*)=nullptr;
    bool (*Mapped)(ID)=nullptr;
    Port (*OpenPad)(ID)=nullptr;
    Port (*OpenJoy)(ID)=nullptr;
    void (*ClosePad)(Port)=nullptr;
    void (*CloseJoy)(Port)=nullptr;
    bool (*PadKey)(Port,int)=nullptr;
    bool (*JoyKey)(Port,int)=nullptr;
    short (*PadAxis)(Port,int)=nullptr;
    short (*JoyAxis)(Port,int)=nullptr;
    unsigned char (*Hat)(Port,int)=nullptr;
    int (*NumButtons)(Port)=nullptr;
    int (*NumHats)(Port)=nullptr;
    int (*NumAxes)(Port)=nullptr;
    struct Link {ID Device=0; Port Handle=nullptr; bool Standard=false;};
    Link Open[2]{};
    unsigned long long NextScan=0;
    template<class T>bool Bind(T& Dst,const char* Name) {
        const auto Fn=GetProcAddress(Library,Name);
        static_assert(sizeof(Fn)==sizeof(Dst),"Win64 SDL ABI");
        std::memcpy(&Dst,&Fn,sizeof(Fn));
        return Dst!=nullptr;
    }
    bool Begin() {
        if(Tried)return Library!=nullptr;
        Tried=true;
#if WITH_ENGINE
        const FString PathPK=FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()/TEXT("ThirdParty/SDL3/SDL3.dll"));
        Library=LoadLibraryW(*PathPK);
#else
        wchar_t NamePK[4096]{};
        const DWORD SizePK=GetFullPathNameW(L"ThirdParty\\SDL3\\SDL3.dll",4096,NamePK,nullptr);
        if(SizePK>0 && SizePK<4096)Library=LoadLibraryW(NamePK);
#endif
        if(!Library)return false;
        if(!Bind(Init,"SDL_InitSubSystem")||!Bind(Quit,"SDL_QuitSubSystem")||
           !Bind(EnableJoy,"SDL_SetJoystickEventsEnabled")||!Bind(EnablePad,"SDL_SetGamepadEventsEnabled")||
           !Bind(Refresh,"SDL_UpdateJoysticks")||!Bind(List,"SDL_GetJoysticks")||!Bind(FreeList,"SDL_free")||
           !Bind(Mapped,"SDL_IsGamepad")||!Bind(OpenPad,"SDL_OpenGamepad")||!Bind(OpenJoy,"SDL_OpenJoystick")||
           !Bind(ClosePad,"SDL_CloseGamepad")||!Bind(CloseJoy,"SDL_CloseJoystick")||
           !Bind(PadKey,"SDL_GetGamepadButton")||!Bind(JoyKey,"SDL_GetJoystickButton")||
           !Bind(PadAxis,"SDL_GetGamepadAxis")||!Bind(JoyAxis,"SDL_GetJoystickAxis")||
           !Bind(NumButtons,"SDL_GetNumJoystickButtons")||!Bind(NumHats,"SDL_GetNumJoystickHats")||
           !Bind(NumAxes,"SDL_GetNumJoystickAxes")||!Bind(Hat,"SDL_GetJoystickHat")||!Init(0x2000u)){
            FreeLibrary(Library);Library=nullptr;return false;
        }
        // Unreal owns the window and its event pump. Use direct polling only.
        EnableJoy(false);EnablePad(false);return true;
    }
    void Drop(Link& D){
        if(D.Handle)(D.Standard?ClosePad:CloseJoy)(D.Handle);
        D=Link{};
    }
    void Stop(){
        for(auto& D:Open)Drop(D);
        if(Library){Quit(0x2000u);FreeLibrary(Library);}
        Tried=false;Library=nullptr;NextScan=0;
    }
    int ReadPads(FPKPad (&Pads)[2]){
        if(!Begin())return 0;
        Refresh();
        const auto Now=GetTickCount64();
        if(Now>=NextScan){
            NextScan=Now+350;
            int N=0;ID* Devices=List(&N);
            for(auto& D:Open){
                bool Present=false;
                for(int i=0;Devices&&i<N;++i)if(D.Device==Devices[i])Present=true;
                if(!Present)Drop(D);
            }
            for(int i=0;Devices&&i<N;++i){
                const ID Dev=Devices[i];
                if(Dev==Open[0].Device||Dev==Open[1].Device)continue;
                for(auto& D:Open)if(!D.Handle){
                    D.Standard=Mapped(Dev);
                    D.Handle=D.Standard?OpenPad(Dev):OpenJoy(Dev);
                    if(D.Handle)D.Device=Dev;
                    break;
                }
            }
            FreeList(Devices);
            Refresh();
        }
        int N=0;
        for(auto& D:Open)if(D.Handle){
            Port H=D.Handle;
            using P=FPKPad;
            unsigned Keys=0;
            int X=0,Y=0,Gas=0,Brake=0;
            if(D.Standard) {
                constexpr unsigned Map[]={P::A,P::B,P::X,P::Y,P::View,0,P::Menu,P::LS,P::RS,P::LB,P::RB,P::Up,P::Down,P::Left,P::Right};
                for(int j=0;j<15;++j)if(PadKey(H,j))Keys|=Map[j];
                X=PadAxis(H,0);Y=-int(PadAxis(H,1));
                Brake=int(PadAxis(H,4))*255/32767;Gas=int(PadAxis(H,5))*255/32767;
            }else{
                // Unmapped HID device. Physical buttons can be rebound in the workshop.
                constexpr unsigned Raw[]={P::A,P::B,P::X,P::Y,P::LB,P::RB,P::BrakeKey,P::GasKey,P::View,P::Menu,P::LS,P::RS,P::Up,P::Down,P::Left,P::Right};
                const int Buttons=NumButtons(H);
                for(int j=0;j<16&&j<Buttons;++j)if(JoyKey(H,j))Keys|=Raw[j];
                if(NumAxes(H)>=2){X=JoyAxis(H,0);Y=-int(JoyAxis(H,1));}
                if(NumHats(H)>0){
                    const int Dpad=Hat(H,0);
                    if(Dpad&1)Keys|=P::Up;
                    if(Dpad&2)Keys|=P::Right;
                    if(Dpad&4)Keys|=P::Down;
                    if(Dpad&8)Keys|=P::Left;
                }
                Brake=(Keys&P::BrakeKey)?255:0;Gas=(Keys&P::GasKey)?255:0;
            }
            Pads[N++].Read(int(D.Device)+4,Keys,X,Y,Brake,Gas);
        }
        return N;
    }
};
FPKInputBridge PadBridgePK;
}
void FPKPad::Release(){PadBridgePK.Stop();}
int FPKPad::Poll(FPKPad (&Pads)[2]) {
    int Count=0;
    bool Focused=true;
#if WITH_ENGINE
    unsigned long PID=0;
    GetWindowThreadProcessId(GetForegroundWindow(),&PID);
    Focused=PID==GetCurrentProcessId();
#endif
    if(Focused)Count=PadBridgePK.ReadPads(Pads);
    if(Focused && !Count) {
        for(unsigned i=0;i<XUSER_MAX_COUNT&&Count<2;++i) {
            static unsigned long long RetryPK[XUSER_MAX_COUNT]{};
            const auto Now=GetTickCount64();
            if(Now<RetryPK[i])continue;
            XINPUT_STATE State{};
            if(XInputGetState(i,&State)!=0){RetryPK[i]=Now+600;continue;}
            const auto& Pad=State.Gamepad;
            Pads[Count++].Read(int(i),Pad.wButtons,Pad.sThumbLX,Pad.sThumbLY,Pad.bLeftTrigger,Pad.bRightTrigger);
        }
    }
    for(int i=Count;i<2;++i)Pads[i].Read(-1,0,0,0,0,0);
    return Count;
}
