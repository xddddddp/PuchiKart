#include "PKGame.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Sound/SoundWave.h"

DEFINE_LOG_CATEGORY(LogPuchi);

namespace PK {
const Vehicle Vehicles[]={
    {TEXT("HotRod"),TEXT("Hot Rod"),{false,8,6,5,7,5,7,2.226,1.282},-.40,.48},
    {TEXT("WildWing"),TEXT("Wild Wing"),{false,6,8,7,6,6,6,2.352,1.240},-.37,.53},
    {TEXT("SpeedStar"),TEXT("Speed Star"),{false,5,9,6,5,7,7,2.478,1.300},0,.48},
    {TEXT("Moto"),TEXT("Moto"),{true,9,7,3,6,4,9,2.100,1.041},-.33,.91},
    {TEXT("Junior"),TEXT("Junior"),{false,7,5,8,8,8,4,2.184,1.091},-.27,.36}
};
const Pilot Pilots[]={
    {TEXT("Chaves"),TEXT("Chavo"),0},{TEXT("Chilindrina"),TEXT("Chilindrina"),5},
    {TEXT("DonRamon"),TEXT("Don Ramón"),3},{TEXT("Jirafales"),TEXT("Jirafales"),1},
    {TEXT("Florinda"),TEXT("Florinda"),4},{TEXT("Barriga"),TEXT("Barriga"),2},
    {TEXT("Jaimito"),TEXT("Jaimito"),4},{TEXT("Nono"),TEXT("Ñoño"),2},
    {TEXT("Diego"),TEXT("Diego"),1},{TEXT("Asuka"),TEXT("Asuka"),5},
    {TEXT("Alex"),TEXT("Alex"),3},{TEXT("Burro"),TEXT("Burro"),0},{TEXT("Donkey"),TEXT("Donkey"),3}
};
const Circuit Maps[]={
    {TEXT("Chavoltepec"),TEXT("Chavoltepec"),TEXT("Night")},
    {TEXT("Castle"),TEXT("Castillo"),TEXT("Stars")},
    {TEXT("Rocky"),TEXT("Rocky Pass"),TEXT("Night")},
    {TEXT("Canyon"),TEXT("Cañón"),TEXT("Stars")},
    {TEXT("Galaxy"),TEXT("Órbita"),TEXT("Space")}
};
const TCHAR* const Items[]={TEXT("Box"),TEXT("Burrito"),TEXT("Burger"),TEXT("Gorra"),TEXT("Pizza"),TEXT("Quico"),TEXT("Pina"),TEXT("Varita"),TEXT("Escoba"),TEXT("Coin")};
const TCHAR* const Rewards[]={TEXT("Vacío"),TEXT("Burrito"),TEXT("Cat Burger"),TEXT("Gorra de Ramón"),TEXT("Pizza Sub"),TEXT("Gorro de Quico"),TEXT("Piña"),TEXT("Varita mágica"),TEXT("Escoba"),TEXT("3 pesos")};
const TCHAR* const Stations[]={TEXT("Original"),TEXT("Radio 1"),TEXT("Radio 2"),TEXT("Sin radio")};
// Gain relative to the previous mix. Leave the normalized source files untouched.
constexpr float MotorMix=.25118864f;
constexpr float RadioMix=.15848932f;
pk::Build Specs(int PilotId,int VehicleId) {
    auto B=Vehicles[VehicleId].Stats;
    double* Values[]={&B.acceleration,&B.speed,&B.weight,&B.grip,&B.invincibility,&B.miniTurbo};
    *Values[Pilots[PilotId].Bias]+=1;
    return B;
}
FVector Position(const pk::Pose& P,double Height) { return FVector(P.x,P.y,P.z+Height)*100.; }
FRotator Facing(const pk::Pose& P) { return FRotator(FMath::RadiansToDegrees(P.pitch),FMath::RadiansToDegrees(P.yaw),0); }
FString DataPath(const FString& Path) { return FPaths::Combine(FPaths::ProjectContentDir(),TEXT("Puchi"),Path); }
}

APKGameMode::APKGameMode() {
    PlayerControllerClass=APKDriver::StaticClass();
    HUDClass=APKDisplay::StaticClass();
    DefaultPawnClass=nullptr;
}
APKDriver::APKDriver() { bAutoManageActiveCameraTarget=false; bShowMouseCursor=false; }

static bool LoadCircuit(pk::Race& R,int Index) {
    const auto Base=PK::DataPath(FString(TEXT("Tracks/"))+PK::Maps[Index].Id);
    FString Route,Objects;
    if (!FFileHelper::LoadFileToString(Route,*(Base+TEXT(".csv"))) ||
        !FFileHelper::LoadFileToString(Objects,*(Base+TEXT("_items.csv")))) return false;
    FTCHARToUTF8 A(*Route),B(*Objects);
    return R.LoadCsv(reinterpret_cast<const char*>(A.Get()),reinterpret_cast<const char*>(B.Get()));
}

void APKDriver::BeginPlay() {
    Super::BeginPlay();
    if (!IsLocalController()) return;
    SetInputMode(FInputModeGameOnly());
    Cam=GetWorld()->SpawnActor<ACameraActor>();
    if (!Cam) return;
    Cam->GetCameraComponent()->bConstrainAspectRatio=false;
    Cam->GetCameraComponent()->SetFieldOfView(69);
    SetViewTarget(Cam);
    Motor=NewObject<UAudioComponent>(this);
    Music=NewObject<UAudioComponent>(this);
    for (auto* A:{Motor.Get(),Music.Get()}) {
        A->bAutoActivate=false;
        A->bAllowSpatialization=false;
        A->bIsUISound=true;
        A->RegisterComponent();
    }
    if (!LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/PKGenerated/M_Shell.M_Shell")))
        Failure=TEXT("Faltan materiales. Ejecuta Preparar_y_jugar.cmd con el editor cerrado.");
    Garage();
    Tune(0);
    Journal(TEXT("START"));
    if (FParse::Param(FCommandLine::Get(),TEXT("PKTest"))) {
        Bot=true;Pilot=Vehicle=Map=Round=0;Cup=true;
        BeginRace();
    }
}
void APKDriver::EndPlay(const EEndPlayReason::Type Reason) {
    if (Motor) Motor->Stop();
    if (Music) Music->Stop();
    Journal(TEXT("CLOSE"));
    Super::EndPlay(Reason);
}
FString APKDriver::RaceName() const {return PK::Maps[Cup?Round:Map].Name;}
void APKDriver::NotifyPK(const FString& Message,float Duration) {Notice=Message;NoticeLeft=Duration;}
void APKDriver::Journal(const FString& What,bool Snapshot) {
    const auto& C=Race.cars[0];
    const FString Info=FString::Printf(TEXT("%s %s map=%s seed=%u t=%.2f lap=%d s=%.2f lateral=%.2f gear=%d kmh=%.2f place=%d fps=%.1f item=%d"),
        *FDateTime::UtcNow().ToIso8601(),*What,*RaceName(),Seed+uint32(Round),Race.time,C.lap,C.distance,C.lateral,C.gear,C.speed*3.6,C.place,Fps,int(C.item));
    UE_LOG(LogPuchi,Log,TEXT("%s"),*Info);
    if (Snapshot) FFileHelper::SaveStringToFile(Info,*FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("PuchiLastState.txt")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}
void APKDriver::Garage() {
    Motor->Stop();
    Round=0; Row=0; Page=EPKPage::Garage; Dev=false;
    Scene(false);
    Journal(TEXT("GARAGE"));
}
void APKDriver::BeginRace(bool Restart) {
    if (Page==EPKPage::Garage) {
        Round=0;Seed=FParse::Param(FCommandLine::Get(),TEXT("PKTest"))?29u:uint32(FDateTime::UtcNow().GetTicks());
        for(int i=0;i<8;++i) {
            Grid[i]=(Pilot+i*5)%13;Cars[i]=i==0?Vehicle:(Vehicle+2*i)%5;
            Points[i]=Wins[i]=Last[i]=0;
        }
    }
    const int Id=Cup?Round:Map;
    std::array<pk::Build,8> Stats;
    for (int i=0;i<8;++i) Stats[i]=PK::Specs(Grid[i],Cars[i]);
    if (!LoadCircuit(Race,Id) || !Race.Start(Stats,Seed+Round)) {
        Failure=FString::Printf(TEXT("No se pudo abrir la ruta %s. Revisa Content/Puchi/Tracks."),PK::Maps[Id].Id);
        Journal(TEXT("BAD_TRACK"),true);Garage();return;
    }
    Race.autoShift=Auto;Race.autopilot=Bot;Race.god=GodMode;
    Page=EPKPage::Race;Dev=false;CameraCut=true;LookBack=false;
    NoticeLeft=ShiftWarn=BrakeTimer=WindTimer=ContactTimer=CameraJolt=0;Sector=-1;
    Scene(true);
    WasIdle=true;
    if (auto* Wave=Sound(TEXT("Idle"))) {
        Motor->SetSound(Wave);Motor->SetVolumeMultiplier(.19f*PK::MotorMix);Motor->SetPitchMultiplier(1);Motor->Play();
    }
    View(1.f);Audio(TEXT("Tick"));
    Journal(Restart?TEXT("RESTART"):TEXT("GRID"),true);
}
int APKDriver::Overall(int Id) const {
    int Rank=1;
    for (int i=0;i<8;++i)
        if (Points[i]>Points[Id] || (Points[i]==Points[Id] && (Wins[i]>Wins[Id] || (Wins[i]==Wins[Id] && Last[i]<Last[Id])))) ++Rank;
    return Rank;
}
void APKDriver::Finish() {
    if (Page!=EPKPage::Race) return;
    const int Score[]={15,12,10,8,6,4,2,1};
    for(int i=0;i<8;++i) {
        Last[i]=FMath::Clamp(Race.cars[i].place,1,8);
        Points[i]+=Score[Last[i]-1];
        Wins[i]+=Last[i]==1;
    }
    Page=EPKPage::Results;Dev=false;Motor->Stop();Journal(TEXT("FINISH"),true);
}
void APKDriver::Advance() {
    if (Page==EPKPage::Results && Cup) {
        if(Round<3) {++Round;BeginRace();}
        else { Page=EPKPage::Cup; Journal(TEXT("CUP_END"),true); }
    } else Garage();
}

void APKDriver::DevKeys(int Step,bool Accept) {
    DevRow=(DevRow+Step+7)%7;
    if(!Accept)return;
    switch(DevRow) {
    case 0: Bot=!Bot;Race.autopilot=Bot;break;
    case 1: GodMode=!GodMode;Race.god=GodMode;break;
    case 2: Race.Give(0,pk::Item(DevItem)); DevItem=DevItem%9+1;break;
    case 3: Race.ResetCar(0);CameraCut=true;break;
    case 4: Low=!Low;Lighting();break;
    case 5: Journal(TEXT("MANUAL"),true);NotifyPK(TEXT("Estado guardado en Saved"));break;
    case 6: BeginRace(true);break;
    }
}
void APKDriver::Keys(float Dt) {
    auto Edge=[this](const FKey& Key){ return WasInputKeyJustPressed(Key); };
    auto Held=[this](const FKey& Key){return IsInputKeyDown(Key);};
    const bool Yes=Edge(EKeys::Enter)||Edge(EKeys::Gamepad_FaceButton_Bottom);
    const bool Back=Edge(EKeys::Escape)||Edge(EKeys::BackSpace)||Edge(EKeys::Gamepad_FaceButton_Right);
    int Dir=int(Edge(EKeys::Right)||Edge(EKeys::D)||Edge(EKeys::Gamepad_DPad_Right))-int(Edge(EKeys::Left)||Edge(EKeys::A)||Edge(EKeys::Gamepad_DPad_Left));
    int Y=int(Edge(EKeys::Down)||Edge(EKeys::S)||Edge(EKeys::Gamepad_DPad_Down))-int(Edge(EKeys::Up)||Edge(EKeys::W)||Edge(EKeys::Gamepad_DPad_Up));
    const float Analog=GetInputAnalogKeyState(EKeys::Gamepad_LeftX);
    const float Vertical=GetInputAnalogKeyState(EKeys::Gamepad_LeftY);
    const bool PadShift=Edge(EKeys::Gamepad_RightShoulder)||Edge(EKeys::Gamepad_LeftShoulder);
    if(Edge(EKeys::Gamepad_FaceButton_Bottom)||PadShift||Edge(EKeys::Gamepad_DPad_Right)||Edge(EKeys::Gamepad_DPad_Left)||FMath::Abs(Analog)+FMath::Abs(Vertical)>.3f)UsePad=true;
    if(Edge(EKeys::Enter)||Edge(EKeys::W)||Edge(EKeys::Left))UsePad=false;
    if(Page!=EPKPage::Race||Dev) {
        MenuStick-=Dt;
        if(FMath::Max(FMath::Abs(Analog),FMath::Abs(Vertical))<.35f)MenuStick=0;
        else if(MenuStick<=0) {
            if(FMath::Abs(Vertical)>.6f) Y=Vertical>0?-1:1;
            else if(FMath::Abs(Analog)>.6f)Dir=Analog>0?1:-1;
            MenuStick=.25f;
        }
    }
    if(Page==EPKPage::Garage) {
        Row=(Row+Y+6)%6;
        if(Y||Dir)Audio(TEXT("Click"),.42f);
        if(Dir) {
            const int N=Dir;
            switch(Row) {
            case 0:Pilot=(Pilot+N+13)%13;SwapPreview();break;
            case 1:Vehicle=(Vehicle+N+5)%5;SwapPreview();break;
            case 2:Cup=!Cup;break;
            case 3:Map=(Map+N+5)%5;Cup=false;break;
            case 4:Auto=!Auto;break;
            case 5:break;
            }
        }
        if(Yes&&Row==5){Audio(TEXT("Accept"));BeginRace();return;}
        if(Yes){Audio(TEXT("Click"));Row=(Row+1)%6;}
        if(Edge(EKeys::SpaceBar)||Edge(EKeys::Gamepad_Special_Right)){Audio(TEXT("Accept"));BeginRace();return;}
        if(Edge(EKeys::PageUp)||Edge(EKeys::Gamepad_RightShoulder))Tune(1);
        if(Edge(EKeys::PageDown)||Edge(EKeys::Gamepad_LeftShoulder))Tune(-1);
        if(Back) UKismetSystemLibrary::QuitGame(this,this,EQuitPreference::Quit,false);
        return;
    }
    if(Page==EPKPage::Results||Page==EPKPage::Cup) {
        if(Yes||Edge(EKeys::Gamepad_Special_Right))Advance();
        else if(Back)Garage();
        return;
    }
    const bool WantsPause=Edge(EKeys::P)||Edge(EKeys::Gamepad_Special_Right)||Edge(EKeys::Escape);
    if(Page==EPKPage::Pause) {
        PauseRow=(PauseRow+Y+5)%5;
        if(Back||WantsPause||(Yes&&PauseRow==0)){Page=EPKPage::Race; Motor->SetPaused(false);return;}
        if(Yes) {
            if(PauseRow==1){Auto=!Auto;Race.autoShift=Auto;}
            if(PauseRow==2){Low=!Low;Lighting();}
            if(PauseRow==3){Motor->SetPaused(false);BeginRace(true);}
            if(PauseRow==4){Motor->SetPaused(false);Garage();}
        }
        return;
    }
#if !UE_BUILD_SHIPPING
    if(Edge(EKeys::F3)||(Held(EKeys::Gamepad_Special_Left)&&Edge(EKeys::Gamepad_FaceButton_Top)))Dev=!Dev;
#endif
    if(Dev){ if(Back) Dev=false;else DevKeys(Y,Yes);return;}
    if(WantsPause){Page=EPKPage::Pause;PauseRow=0;Motor->SetPaused(true);return;}
    if(Edge(EKeys::PageUp)||Edge(EKeys::Gamepad_DPad_Right)||Edge(EKeys::Gamepad_DPad_Up))Tune(1);
    if(Edge(EKeys::PageDown)||Edge(EKeys::Gamepad_DPad_Left)||Edge(EKeys::Gamepad_DPad_Down))Tune(-1);
    pk::Input In;
    In.throttle=FMath::Max(GetInputAnalogKeyState(EKeys::Gamepad_RightTriggerAxis),Held(EKeys::W)||Held(EKeys::Up)?1.f:0.f);
    In.brake=FMath::Max(GetInputAnalogKeyState(EKeys::Gamepad_LeftTriggerAxis),Held(EKeys::S)||Held(EKeys::Down)?1.f:0.f);
    In.steer=FMath::Clamp(double(Analog)+int(Held(EKeys::D)||Held(EKeys::Right))-int(Held(EKeys::A)||Held(EKeys::Left)),-1.,1.);
    In.shiftUp=Edge(EKeys::E)||Edge(EKeys::Gamepad_RightShoulder);
    In.shiftDown=Edge(EKeys::Q)||Edge(EKeys::Gamepad_LeftShoulder);
    In.drift=Held(EKeys::SpaceBar)||Held(EKeys::Gamepad_FaceButton_Bottom);
    In.use=Edge(EKeys::F)||Edge(EKeys::Gamepad_FaceButton_Right);
    LookBack=Held(EKeys::C)||Held(EKeys::Gamepad_FaceButton_Top);
    In.back=LookBack||Vertical<-.5f||Held(EKeys::LeftShift);
    if(Edge(EKeys::R)||Edge(EKeys::Gamepad_FaceButton_Left)){Race.ResetCar(0);CameraCut=true;}
    const int Before=FMath::CeilToInt(Race.countdown);
    Race.Step(FMath::Min(Dt,.12f),In);
    if(Before!=FMath::CeilToInt(Race.countdown)&&Race.countdown>0) Audio(TEXT("Tick"));
    Events();
    const auto& C=Race.cars[0];
    if(In.brake>.5&&C.speed>12&&BrakeTimer<=0){Audio(TEXT("Brake"),.16f);BrakeTimer=1.35f;}
    const int NewSector=int(Race.time/5.);
    if(NewSector!=Sector) {Sector=NewSector;Journal(TEXT("STATE"),true);}
    if(Race.done)Finish();
}

USoundWave* APKDriver::Sound(const FString& Name) {
    if (auto* Found=Sounds.Find(Name)) return Found->Get();
    FString Path=FString::Printf(TEXT("/Game/PKGenerated/Audio/%s.%s"),*Name,*Name);
    auto* Wave=LoadObject<USoundWave>(nullptr,*Path);
    if (!Wave) UE_LOG(LogPuchi,Warning,TEXT("No audio %s"),*Path);
    Sounds.Add(Name,Wave);
    return Wave;
}
void APKDriver::Audio(const FString& Key,float Gain,float Pitch) {
    if (auto* W=Sound(Key)) UGameplayStatics::PlaySound2D(this,W,Gain,Pitch);
}
void APKDriver::Tune(int Step) {
    const int Counts[]={4,4,3};
    Music->Stop();
    if (Step!=0) {Station=(Station+Step+4)%4;Song=0;}
    RadioWait=1.5f;
    if(Station!=3) {
        Song%=Counts[Station];
        if(auto* W=Sound(FString::Printf(TEXT("Radio%d_%d"),Station,Song))) {
            Music->SetSound(W);Music->SetVolumeMultiplier(PK::RadioMix);Music->Play();
        } else Station=3;
    }
    NotifyPK(PK::Stations[Station]);
}
void APKDriver::UpdateAudio(float Dt) {
    RadioWait-=Dt;
    if(RadioWait<=0&&Station<3&&!Music->IsPlaying()){++Song;Tune(0);}
    if (Page!=EPKPage::Race)return;
    const auto& C=Race.cars[0];
    const bool Idle=FMath::Abs(C.speed)<.75;
    if(auto* W=Sound(Idle?TEXT("Idle"):TEXT("Motor"))) {
        if(WasIdle!=Idle){Motor->Stop();Motor->SetSound(W);Motor->Play();WasIdle=Idle;}
        const float Pitch=Idle?1.f:float(.46+.88*C.rpm+(C.build.bike?.25:0));
        Motor->SetPitchMultiplier(Pitch);
        Motor->SetVolumeMultiplier(PK::MotorMix*(Idle?.19f:float(.22+.23*C.rpm)));
    }
}
void APKDriver::Events() {
    static const TCHAR* Names[]={TEXT("Go"),TEXT("Shift"),TEXT("Error"),TEXT("Drift"),TEXT("Boost"),TEXT("Pickup"),TEXT("Coin"),TEXT("Launch"),TEXT("Hit"),TEXT("Explosion"),TEXT("Swap"),TEXT("Lap"),TEXT("Finish"),TEXT("Hit"),TEXT("Error")};
    static_assert(int(pk::Cue::Penalty)+1==int(UE_ARRAY_COUNT(Names)),"Missing sound in cue table");
    for(const auto& Ev:Race.events) {
        if (Ev.cue==pk::Cue::Pickup) {
            const auto G=Race.DrawState(Ev.car);
            UE_LOG(LogPuchi,Log,TEXT("DRAW car=%d rank=%d lap=%d item=%d gap=%.2f stalling=%.2f"),Ev.car,G.place,G.lap,int(Ev.item),G.gapSeconds,G.stalling);
        }
        const bool PlayerInvolved=Ev.car==0||Ev.other==0;
        if(Ev.cue==pk::Cue::Contact && PlayerInvolved) {
            CameraJolt=FMath::Max(CameraJolt,.52f);
            if(ContactTimer<=0.f){Audio(TEXT("Hit"),.73f,1.17f);ContactTimer=.19f;}
            continue;
        }
        if(Ev.cue==pk::Cue::Swap && PlayerInvolved) {
            CameraCut=true;
            CameraJolt=.62f;
            Audio(TEXT("Swap"),.85f,.88f);
            NotifyPK(TEXT("¡Intercambio!"),.9f);
            continue;
        }
        if(Ev.cue==pk::Cue::Hit && Ev.other==0 && Ev.car!=0) {
            Audio(TEXT("Hit"),.70f,1.13f);
            Audio(TEXT("Accept"),.46f,1.28f);
            continue;
        }
        if(Ev.car!=0 && Ev.cue!=pk::Cue::Go) {
            if (Ev.cue==pk::Cue::Explosion||Ev.cue==pk::Cue::Hit||Ev.cue==pk::Cue::Contact||Ev.cue==pk::Cue::Swap) {
                const auto& C=Race.cars[0];
                const double Gap=FMath::Abs(FMath::Fmod(Ev.distance-C.distance,Race.length));
                const double Distance=FMath::Min(Gap,Race.length-Gap);
                if(Distance<24. && (Ev.cue!=pk::Cue::Contact||ContactTimer<=0.f)) {
                    Audio(Names[int(Ev.cue)],float(.42*(1.-Distance/24.)));
                    if(Ev.cue==pk::Cue::Contact)ContactTimer=.14f;
                }
            }
            continue;
        }
        const float Level=Ev.cue==pk::Cue::Shift?.30f:Ev.cue==pk::Cue::Hit?.86f:Ev.cue==pk::Cue::Drift?.24f:.60f;
        Audio(Names[int(Ev.cue)],Level);
        if(Ev.cue==pk::Cue::Pickup) NotifyPK(PK::Rewards[int(Ev.item)]);
        if(Ev.cue==pk::Cue::Launch)NoticeLeft=0;
        if(Ev.cue==pk::Cue::Penalty){CameraJolt=.32f;Audio(TEXT("Brake"),.42f,.86f);}
        if(Ev.cue==pk::Cue::Error){NotifyPK(TEXT("Revisa la marcha"),.7f);Audio(TEXT("Rev"),.28f*PK::MotorMix);ShiftWarn=.8f;}
        if(Ev.cue==pk::Cue::Lap)NotifyPK(FString::Printf(TEXT("Vuelta %d / 3"),Race.cars[0].lap));
        if(Ev.cue==pk::Cue::Hit){CameraJolt=1.f;NotifyPK(TEXT("¡Impacto!"),.65f);}
        if(Ev.cue==pk::Cue::Boost&&WindTimer<=0){Audio(TEXT("Air"),.23f);WindTimer=1;}
    }
}
void APKDriver::PlayerTick(float Dt) {
    Super::PlayerTick(Dt);
    if(!IsLocalController()||!Cam||!Stage)return;
    Fps=FMath::Lerp(Fps,1.f/FMath::Max(.001f,Dt),.065f);
    Clock+=Dt;NoticeLeft-=Dt;ShiftWarn-=Dt;BrakeTimer-=Dt;WindTimer-=Dt;
    ContactTimer-=Dt;
    CameraJolt=FMath::Max(0.f,CameraJolt-Dt*2.9f);
    Keys(Dt);
    UpdateAudio(Dt);
    if(Page==EPKPage::Garage||Page==EPKPage::Race)View(Dt);
}
