#include "PKGame.h"
#include "Components/AudioComponent.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"
#include "InputCoreTypes.h"

namespace {
constexpr TCHAR OptionsSectionPK[]=TEXT("PuchiKart.Preferences6");
FString ButtonNamePK(unsigned Code){
    switch(Code) {
    case FPKPad::GasKey:return TEXT("RT / R2");
    case FPKPad::BrakeKey:return TEXT("LT / L2");
    case FPKPad::LB:return TEXT("LB / L1");
    case FPKPad::RB:return TEXT("RB / R1");
    case FPKPad::LS:return TEXT("L3");
    case FPKPad::RS:return TEXT("R3");
    case FPKPad::A:return TEXT("A / Cruz");
    case FPKPad::B:return TEXT("B / Círculo");
    case FPKPad::X:return TEXT("X / Cuadrado");
    case FPKPad::Y:return TEXT("Y / Triángulo");
    case FPKPad::Left:return TEXT("Cruceta izq.");
    case FPKPad::Right:return TEXT("Cruceta der.");
    case FPKPad::Up:return TEXT("Cruceta arriba");
    case FPKPad::Down:return TEXT("Cruceta abajo");
    default:return TEXT("?");
    }
}
}
void APKDriver::DefaultKeysPK(){
    const FKey Defaults[]={EKeys::Up,EKeys::Down,EKeys::Left,EKeys::Right,EKeys::E,EKeys::Q,
        EKeys::SpaceBar,EKeys::F,EKeys::C,EKeys::R,EKeys::PageDown,EKeys::PageUp};
    const unsigned Buttons[]={FPKPad::GasKey,FPKPad::BrakeKey,FPKPad::Left,FPKPad::Right,
        FPKPad::RB,FPKPad::LB,FPKPad::A,FPKPad::B,FPKPad::Y,FPKPad::X,FPKPad::Down,FPKPad::Up};
    for(int i=0;i<ActionsPK;++i){BindKeysPK[i]=Defaults[i];BindPadPK[i]=Buttons[i];}
}
FString APKDriver::BindingPK(int Action,int Column) const{
    if(Column)return ButtonNamePK(BindPadPK[Action]);
    return BindKeysPK[Action].GetDisplayName().ToString();
}
void APKDriver::LoadSettingsPK(){
    DefaultKeysPK();
    GConfig->GetInt(OptionsSectionPK,TEXT("Quality"),GraphicsPK,GGameUserSettingsIni);
    for(int i=0;i<3;++i){
        GConfig->GetInt(OptionsSectionPK,*FString::Printf(TEXT("Volume%d"),i),VolumePK[i],GGameUserSettingsIni);
        VolumePK[i]=FMath::Clamp(VolumePK[i],0,100);
    }
    for(int i=0;i<ActionsPK;++i){
        FString NamePK;
        if(GConfig->GetString(OptionsSectionPK,*FString::Printf(TEXT("Key%d"),i),NamePK,GGameUserSettingsIni)){
            const FKey KeyPK{FName(*NamePK)};
            if(KeyPK.IsValid()&&!KeyPK.IsGamepadKey())BindKeysPK[i]=KeyPK;
        }
        int CodePK=0;
        if(GConfig->GetInt(OptionsSectionPK,*FString::Printf(TEXT("Pad%d"),i),CodePK,GGameUserSettingsIni)
            && ButtonNamePK(unsigned(CodePK))!=TEXT("?"))BindPadPK[i]=unsigned(CodePK);
    }
    ApplyQualityPK();
}
void APKDriver::SaveSettingsPK(){
    GConfig->SetInt(OptionsSectionPK,TEXT("Quality"),GraphicsPK,GGameUserSettingsIni);
    for(int i=0;i<3;++i)GConfig->SetInt(OptionsSectionPK,*FString::Printf(TEXT("Volume%d"),i),VolumePK[i],GGameUserSettingsIni);
    for(int i=0;i<ActionsPK;++i){
        GConfig->SetString(OptionsSectionPK,*FString::Printf(TEXT("Key%d"),i),*BindKeysPK[i].GetFName().ToString(),GGameUserSettingsIni);
        GConfig->SetInt(OptionsSectionPK,*FString::Printf(TEXT("Pad%d"),i),int(BindPadPK[i]),GGameUserSettingsIni);
    }
    GConfig->Flush(false,GGameUserSettingsIni);
}
void APKDriver::ApplyQualityPK(){
    GraphicsPK=FMath::Clamp(GraphicsPK,0,4);Low=GraphicsPK<2;
    auto SetPK=[this](const TCHAR* KeyPK,int Q0,int Q1,int Q2,int Q3,int Q4) {
        const int Values[]={Q0,Q1,Q2,Q3,Q4};
        if(IConsoleVariable* VarPK=IConsoleManager::Get().FindConsoleVariable(KeyPK))
            VarPK->Set(Values[GraphicsPK],ECVF_SetByCode);
    };
    SetPK(TEXT("r.Fog"),1,1,1,1,1);
    SetPK(TEXT("r.ScreenPercentage"),60,74,85,100,100);
    SetPK(TEXT("r.MaxAnisotropy"),1,2,4,8,16);
    SetPK(TEXT("r.SSR.Quality"),0,0,1,2,4);
    SetPK(TEXT("r.AmbientOcclusionLevels"),0,0,1,2,3);
    SetPK(TEXT("r.BloomQuality"),0,1,2,3,5);
    SetPK(TEXT("r.FXAA.Quality"),1,2,3,4,5);
    if(Stage)Lighting();
}
void APKDriver::SettingsKeysPK(int Vertical,int Horizontal,bool Accept,bool Back){
    if(CapturePK) {
        if(WasInputKeyJustPressed(EKeys::Escape)||WasInputKeyJustPressed(EKeys::Gamepad_Special_Right)||PadsPK[0].Edge(FPKPad::Menu)||PadsPK[1].Edge(FPKPad::Menu)){CapturePK=false;return;}
        if(InputColumnPK==0) {
            TArray<FKey> KeysPK;
            EKeys::GetAllKeys(KeysPK);
            for(const auto& K:KeysPK) {
                if(K.IsGamepadKey()||K.IsMouseButton()||K==EKeys::P||K==EKeys::F3||K==EKeys::LeftShift||
                   K==EKeys::Escape||!WasInputKeyJustPressed(K))continue;
                for(int j=0;j<ActionsPK;++j)if(BindKeysPK[j]==K)BindKeysPK[j]=BindKeysPK[OptionPK];
                BindKeysPK[OptionPK]=K;CapturePK=false;break;
            }
        }else{
            const unsigned PressedPK=(PadsPK[0].Pressed|PadsPK[1].Pressed)&~unsigned(FPKPad::Menu|FPKPad::View);
            if(PressedPK){
                const unsigned SinglePK=PressedPK&(~PressedPK+1u);
                for(int j=0;j<ActionsPK;++j)if(BindPadPK[j]==SinglePK)BindPadPK[j]=BindPadPK[OptionPK];
                BindPadPK[OptionPK]=SinglePK;CapturePK=false;
            }
        }
        if(!CapturePK){Audio(TEXT("Accept"));SaveSettingsPK();}
        return;
    }
    const bool ControlsPK=SettingsPK==2;
    const int N=ControlsPK?ActionsPK+2:6;
    OptionPK=(OptionPK+Vertical+N)%N;
    if(Back||(Accept&&OptionPK==N-1)){
        SettingsPK=ControlsPK?1:0; OptionPK=ControlsPK?4:0;SaveSettingsPK();return;
    }
    if(ControlsPK){
        if(Horizontal)InputColumnPK=1-InputColumnPK;
        if(Accept){
            if(OptionPK==ActionsPK){DefaultKeysPK();SaveSettingsPK();}
            else CapturePK=true;
        }
    }else if(OptionPK==4&&Accept){
        SettingsPK=2;OptionPK=0;InputColumnPK=UsePad?1:0;
    }else if(OptionPK<3&&Horizontal){
        int& V=VolumePK[OptionPK];V=FMath::Clamp(V+Horizontal*5,0,100);
        if(RainPK)RainPK->SetVolumeMultiplier(.22f*FXGainPK());
        SaveSettingsPK();
    }else if(OptionPK==3&&Horizontal){
        GraphicsPK=FMath::Clamp(GraphicsPK+Horizontal,0,4);
        ApplyQualityPK();SaveSettingsPK();
    }
    if(Horizontal||Vertical||Accept)Audio(TEXT("Click"),.53f);
}
