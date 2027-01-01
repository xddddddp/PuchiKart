#include "PKGame.h"
#include "Online/EOSRoom.h"
#include "HAL/PlatformApplicationMisc.h"
#include "HAL/PlatformProcess.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Guid.h"

#include "Camera/CameraActor.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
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
    {TEXT("SpeedStar"),TEXT("Speed Star"),{false,5,9,6,5,7,7,2.478,1.300},-.055,.385},
    {TEXT("Moto"),TEXT("Moto"),{true,9,7,3,6,4,9,1.785,.885},-.285,.775},
    {TEXT("Junior"),TEXT("Junior"),{false,7,5,8,8,8,4,2.184,1.091},-.27,.36},
    {TEXT("Jon"),TEXT("Jon Speed"),{false,8,8,7,6,6,7,2.226,1.553},-.23,.51},
    {TEXT("MotoNew"),TEXT("Vórtice"),{true,9,9,4,8,6,9,1.865,.86},-.365,.775},
    {TEXT("Bala"),TEXT("Bala"),{false,7,8,7,5,6,7,1.73,1.384},-.08,.54},
    {TEXT("BulletBike"),TEXT("Bullet Bike"),{true,8,7,3,8,6,8,1.89,1.003},-.28,.64}
};
const Pilot Pilots[]={
    {TEXT("Chaves"),TEXT("Chavo"),0},{TEXT("Chilindrina"),TEXT("Chilindrina"),5},
    {TEXT("DonRamon"),TEXT("Don Ramón"),3},{TEXT("Jirafales"),TEXT("Jirafales"),1},
    {TEXT("Florinda"),TEXT("Florinda"),4},{TEXT("Barriga"),TEXT("Edgar Vivar"),2},
    {TEXT("Jaimito"),TEXT("Jaimito"),4},{TEXT("Nono"),TEXT("Ñoño"),2},
    {TEXT("Diego"),TEXT("pinneaplito"),1},{TEXT("Asuka"),TEXT("Asuka"),5},
    {TEXT("Alex"),TEXT("Alex"),3},{TEXT("Burro"),TEXT("Burro"),0},
    {TEXT("Mauricio"),TEXT("Mauricio"),0},{TEXT("Fasu"),TEXT("Fasu Sanches"),4},{TEXT("Puchi"),TEXT("puchi"),3},
    {TEXT("Jenny"),TEXT("Jenny"),5},{TEXT("Nermal"),TEXT("Nermal"),1},
    {TEXT("Harry"),TEXT("Harry"),1},{TEXT("Tori"),TEXT("Tori"),5},
    {TEXT("Emanem"),TEXT("emanem"),3},{TEXT("Sahur"),TEXT("Tung Tung Tung Sahur"),2},
    {TEXT("Subaru"),TEXT("Subaru"),1},{TEXT("Bart"),TEXT("Bart Simpson"),5}
};
const Circuit Maps[]={
    {TEXT("Chavoltepec"),TEXT("Chavoltepec"),TEXT("Night")},
    {TEXT("Castle"),TEXT("Castillo"),TEXT("Stars")},
    {TEXT("Rocky"),TEXT("Rocky Pass"),TEXT("Night")},
    {TEXT("Canyon"),TEXT("Cañón"),TEXT("Stars")},
    {TEXT("Galaxy"),TEXT("Órbita"),TEXT("Space")},
    {TEXT("Misty"),TEXT("Polvito"),TEXT("Night")},
    {TEXT("Meteoro"),TEXT("Meteoro"),TEXT("Space")},
    {TEXT("Banshee"),TEXT("Banshee Boardwalk"),TEXT("Night")},
    {TEXT("Turnpike"),TEXT("Turnpike"),TEXT("Night")},
    {TEXT("Chorros"),TEXT("Chorros"),TEXT("Night")},
    {TEXT("Kalimari"),TEXT("Kalimari Desert"),TEXT("Night")},
    {TEXT("London"),TEXT("London"),TEXT("Night")}
};
const TCHAR* const Items[]={TEXT("Box"),TEXT("Burrito"),TEXT("Burger"),TEXT("Gorra"),TEXT("Pizza"),TEXT("Quico"),TEXT("Pina"),TEXT("Varita"),TEXT("Escoba"),TEXT("Coin"),TEXT("Pill"),TEXT("Torta"),TEXT("Buddha")};
const TCHAR* const Rewards[]={TEXT("Vacío"),TEXT("Burrito"),TEXT("BK"),TEXT("Gorra de Ramón"),TEXT("Torta de jamón"),TEXT("Gorro de Quico"),TEXT("Piña"),TEXT("Varita mágica"),TEXT("Escoba"),TEXT("3 pesos"),TEXT("Viagra"),TEXT("Torta de Hígado"),TEXT("Cuatro caras")};
const TCHAR* const Stations[]={TEXT("SupremaFM"),TEXT("InvasoraFM"),TEXT("GordilcarFM"),TEXT("Sin radio")};
// Match the supplied tracks by integrated loudness. Sources keep their -18 dBFS peak.
constexpr float MotorMix=.19f;
constexpr float RadioMix[3][6]={
    {1.549f,1.928f,1.349f,1.862f,1.514f,1.514f},
    {1.820f,2.113f,1.905f,2.786f,2.291f,0.f},
    {2.630f,3.273f,2.630f,2.630f,1.641f,0.f}};
constexpr float SfxMix=.20f;
pk::Build Specs(int PilotId,int VehicleId) {
    auto B=Vehicles[VehicleId].Stats;
    B.length*=69./84.;B.width*=69./84.;
    return pk::TuneBuild(B,PilotId,VehicleId);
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
    if (auto* FirstPK=Cast<APKDriver>(UGameplayStatics::GetPlayerController(this,0)); FirstPK && FirstPK!=this) {
        PrimaryPK=FirstPK; LocalSlot=1; return;
    }
    LoadSettingsPK();
    AnnouncerPK=NewObject<UAudioComponent>(this);
    Motor=NewObject<UAudioComponent>(this);
    RainPK=NewObject<UAudioComponent>(this);
    Music=NewObject<UAudioComponent>(this);
    FadingPK=NewObject<UAudioComponent>(this);
    for (auto* A:{Motor.Get(),RainPK.Get(),Music.Get(),FadingPK.Get(),AnnouncerPK.Get()}) {
        A->bAutoActivate=false;
        A->bAllowSpatialization=false;
        A->bIsUISound=true;
        A->RegisterComponent();
    }
    if (!LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/PKGenerated/M_Shell.M_Shell")))
        Failure=TEXT("Faltan materiales. Ejecuta Preparar_y_jugar.cmd con el editor cerrado.");
    const TCHAR* ArgsPK=FCommandLine::Get();
    const bool DirectPK=FParse::Param(ArgsPK,TEXT("PKTest"))||FParse::Param(ArgsPK,TEXT("PKLocal"))||
        FParse::Param(ArgsPK,TEXT("PKHost"))||FParse::Param(ArgsPK,TEXT("PKOnlineHost"))||
        FParse::Param(ArgsPK,TEXT("PKGarage"))||FCString::Strifind(ArgsPK,TEXT("PKRoom="))||FCString::Strifind(ArgsPK,TEXT("PKJoin="));
    if(DirectPK || !Failure.IsEmpty())Garage();else FreeDrivePK();
    Tune(0);
    Journal(TEXT("START"));
    FString JoinPK;
    FParse::Value(FCommandLine::Get(),TEXT("PKPort="),PortPK);
    if(FParse::Value(FCommandLine::Get(),TEXT("PKRoom="),JoinPK)) OpenInternetPK(JoinPK);
    else if(FParse::Param(FCommandLine::Get(),TEXT("PKOnlineHost"))) OpenInternetPK(FString());
    else if(FParse::Value(FCommandLine::Get(),TEXT("PKJoin="),JoinPK)) OpenPK(JoinPK,PortPK);
    else if(FParse::Param(FCommandLine::Get(),TEXT("PKHost"))) OpenPK(FString(),PortPK);
    else if(FParse::Param(FCommandLine::Get(),TEXT("PKLocal"))){SplitPK=true;Cup=false;}
    const bool TestRace=!OnlinePK&&!InternetPendingPK&&!SplitPK&&FParse::Param(FCommandLine::Get(),TEXT("PKTest"));
    if (TestRace) {
        Bot=true;Pilot=Vehicle=Round=0;Map=3;Cup=false;
        FString DemoPK;
        if(FParse::Value(FCommandLine::Get(),TEXT("PKDemo="),DemoPK)) {
            if(DemoPK==TEXT("London")){Map=11;Pilot=21;Vehicle=2;}
            if(DemoPK==TEXT("Kalimari")){Map=10;Pilot=21;Vehicle=2;}
            if(DemoPK==TEXT("Chorros")){Map=9;Pilot=21;Vehicle=1;}
            if(DemoPK==TEXT("Turnpike")){Map=8;Pilot=20;Vehicle=7;}
            if(DemoPK==TEXT("Banshee")){Map=7;Pilot=19;Vehicle=0;}
            if(DemoPK==TEXT("Meteoro")){Map=6;Pilot=16;Vehicle=6;}
            if(DemoPK==TEXT("Polvito")){Map=5;Pilot=15;Vehicle=5;}
        }
    }
    FString PilotId;
    if(FParse::Value(FCommandLine::Get(),TEXT("PKPilot="),PilotId)) {
        bool Found=false;
        for(int i=0;i<pk::PilotCount;++i) {
            if(!PilotId.Equals(PK::Pilots[i].Id,ESearchCase::IgnoreCase))continue;
            Pilot=i;
            Found=true;
            if(!TestRace)SwapPreview();
            break;
        }
        if(!Found)UE_LOG(LogPuchi,Warning,TEXT("Unknown PKPilot: %s"),*PilotId);
    }
    FString VehicleId;
    if(FParse::Value(FCommandLine::Get(),TEXT("PKVehicle="),VehicleId)) {
        bool Found=false;
        for(int i=0;i<pk::VehicleCount;++i) {
            if(!VehicleId.Equals(PK::Vehicles[i].Id,ESearchCase::IgnoreCase))continue;
            Vehicle=i;Found=true;
            if(!TestRace)SwapPreview();
            break;
        }
        if(!Found)UE_LOG(LogPuchi,Warning,TEXT("Unknown PKVehicle: %s"),*VehicleId);
    }
    if(TestRace)BeginRace();
}
void APKDriver::EndPlay(const EEndPlayReason::Type Reason) {
    if(!PrimaryPK&&Motor)FPKPad::Release();
    if(AnnouncerPK)AnnouncerPK->Stop();
    if (Motor) Motor->Stop();
    if (RainPK) RainPK->Stop();
    if (Music) Music->Stop();
    if(FadingPK)FadingPK->Stop();
    SessionPK.Close();
    if(InternetPK){InternetPK->Stop();InternetPK.Reset();}
    if(EOSRuntimePK){FPlatformProcess::FreeDllHandle(EOSRuntimePK);EOSRuntimePK=nullptr;}
    if(!PrimaryPK)Journal(TEXT("CLOSE"));
    if(Cam && !Cam->IsActorBeingDestroyed()) Cam->Destroy();
    Super::EndPlay(Reason);
}
FString APKDriver::RaceName() const {return PK::Maps[CoursePK()].Name;}
void APKDriver::NotifyPK(const FString& Message,float Duration) {Notice=Message;NoticeLeft=Duration;}
void APKDriver::Journal(const FString& What,bool Snapshot) {
    const auto& C=Race.cars[LocalSlot];
    const FString Info=FString::Printf(TEXT("%s %s map=%s seed=%u t=%.2f lap=%d s=%.2f lateral=%.2f gear=%d kmh=%.2f place=%d fps=%.1f item=%d"),
        *FDateTime::UtcNow().ToIso8601(),*What,*RaceName(),Seed+uint32(Round),Race.time,C.lap,C.distance,C.lateral,C.gear,C.speed*3.6,C.place,SmoothedFpsPK,int(C.item));
    UE_LOG(LogPuchi,Log,TEXT("%s"),*Info);
    if (Snapshot) FFileHelper::SaveStringToFile(Info,*FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("PuchiLastState.txt")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}
UTexture2D* APKDriver::GraphicPK(const FString& Key) {
    const FString Id=FString(TEXT("UI/"))+Key;
    if(auto* Found=Icons.Find(Id))return Found->Get();
    TArray<uint8> Bytes;
    UTexture2D* Texture=nullptr;
    if(FFileHelper::LoadFileToArray(Bytes,*PK::DataPath(Id+TEXT(".png"))))
        Texture=FImageUtils::ImportBufferAsTexture2D(TArrayView64<const uint8>(Bytes.GetData(),Bytes.Num()));
    if(!Texture) UE_LOG(LogPuchi,Error,TEXT("Missing UI %s"),*Key);
    Icons.Add(Id,Texture);
    return Texture;
}

void APKDriver::RemoveSplitPK() {
    if(IsValid(Partner.Get())) UGameplayStatics::RemovePlayer(Partner.Get(),true);
    Partner=nullptr;
}
void APKDriver::DisconnectPK() {
    SessionPK.Close();OnlinePK=false;CancelPK=0;LocalSlot=0;
    if(InternetPK)InternetPK->Stop();
    InternetModePK=InternetPendingPK=false;RoomCodePK.Reset();InternetStatusPK.Reset();
}
void APKDriver::OpenInternetPK(const FString& Code) {
    DisconnectPK();
    SplitPK=Cup=Bot=GodMode=false;
    FConfigFile ConfigPK;
    const FString ConfigPath=FPaths::ProjectConfigDir()/TEXT("DefaultOnline.ini");
    if(!FPaths::FileExists(ConfigPath)){NotifyPK(TEXT("Falta Config/DefaultOnline.ini para conectar EOS."),8.f);return;}
    ConfigPK.Read(ConfigPath);
#if PLATFORM_WINDOWS
    // EOSSDK is delay-loaded. The standalone executable must preload its
    // staged runtime, just as the editor's EOS support does during startup.
    if(!EOSRuntimePK) {
        const FString RuntimePath=FPaths::ConvertRelativePathToFull(FPaths::EngineDir()/TEXT("Binaries/Win64/EOSSDK-Win64-Shipping.dll"));
        EOSRuntimePK=FPlatformProcess::GetDllHandle(*RuntimePath);
        if(!EOSRuntimePK){NotifyPK(TEXT("No se pudo cargar EOS. Extraé y conservá la carpeta completa del juego."),10.f);return;}
    }
#endif
    const auto Setting=[&](const TCHAR* Key){FString Value;ConfigPK.GetString(TEXT("PuchiKart.Online"),Key,Value);return std::string(TCHAR_TO_UTF8(*Value));};
    pk::EOSConfig Options;
    Options.product=Setting(TEXT("ProductId"));Options.sandbox=Setting(TEXT("SandboxId"));
    Options.deployment=Setting(TEXT("DeploymentId"));Options.client=Setting(TEXT("ClientId"));Options.secret=Setting(TEXT("ClientSecret"));
    FString Cache=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("EOS"));
    FParse::Value(FCommandLine::Get(),TEXT("PKEOSCache="),Cache);
    IFileManager::Get().MakeDirectory(*Cache,true);
    Options.cache=TCHAR_TO_UTF8(*Cache);
    Options.forceRelay=FParse::Param(FCommandLine::Get(),TEXT("PKForceRelay"));
    if(!InternetPK)InternetPK=MakeShared<pk::EOSRoom>();
    const FString CleanCode=Code.TrimStartAndEnd();
    const FString Nonce=FGuid::NewGuid().ToString(EGuidFormats::Digits).ToLower();
    if(!InternetPK->Begin(Options,TCHAR_TO_UTF8(*CleanCode),TCHAR_TO_UTF8(*Nonce))){
        NotifyPK(UTF8_TO_TCHAR(InternetPK->Error().c_str()),8.f);return;
    }
    InternetModePK=InternetPendingPK=true;
    InternetStatusPK=TEXT("CONECTANDO CON EOS...");
    NotifyPK(TEXT("Conectando con Epic Online Services"),3.f);
}
void APKDriver::TickInternetPK(float Dt) {
    if(!InternetPK)return;
    InternetPK->Tick(Dt);
    if(!InternetModePK)return;
    if(!InternetPK->Error().empty()){
        const FString Error=UTF8_TO_TCHAR(InternetPK->Error().c_str());
        Garage();NotifyPK(Error,10.f);return;
    }
    if(InternetPendingPK && InternetPK->Ready()){
        InternetPendingPK=false;
        OnlinePK=SessionPK.OpenOnline(*InternetPK);
        if(!OnlinePK){const FString Error=UTF8_TO_TCHAR(SessionPK.Error());DisconnectPK();NotifyPK(Error,8.f);return;}
        RoomCodePK=UTF8_TO_TCHAR(InternetPK->Invitation().c_str());
        InternetStatusPK=InternetPK->Hosting()?TEXT("SALA PRIVADA LISTA"):TEXT("ESPERANDO AL ANFITRIÓN");
        if(!RoomCodePK.IsEmpty()){
            FPlatformApplicationMisc::ClipboardCopy(*RoomCodePK);
            NotifyPK(TEXT("Sala creada. Código copiado. Compartilo con tus amigos."),10.f);
        }else NotifyPK(TEXT("Conectando con la sala privada"),5.f);
        Journal(InternetPK->Hosting()?TEXT("EOS_HOST"):TEXT("EOS_JOIN"));
    }
}
void APKDriver::OpenPK(const FString& HostAddress,int Port) {
    DisconnectPK();
    SplitPK=Cup=Bot=GodMode=false;
    PortPK=Port;
    const bool HostPK=HostAddress.IsEmpty();
    OnlinePK=HostPK?SessionPK.Host(Port):SessionPK.Join(TCHAR_TO_UTF8(*HostAddress),Port);
    if(!OnlinePK)NotifyPK(UTF8_TO_TCHAR(SessionPK.Error()),5.f);
    else Journal(HostPK?TEXT("HOST"):TEXT("JOIN"));
}
void APKDriver::StartPK() {
    if(InternetPendingPK){NotifyPK(TEXT("Esperá a que EOS termine de conectar."));return;}
    if(OnlinePK) {
        if(!SessionPK.CanStart()){
            if(!SessionPK.SetReady(!SessionPK.LocalReady())){NotifyPK(TEXT("Conectando a la sala..."));return;}
            Audio(TEXT("Accept"));
            Row=6;
            return;
        }
        pk::Grid Setup;
        Setup.series=Cup?SeriesPK:0;Setup.map=pk::Course(Setup.series,0,Map);Setup.seed=uint32(FDateTime::UtcNow().GetTicks());
        for(int i=0;i<8;++i) {
            Setup.pilots[i]=(Pilot+8*i)%pk::PilotCount;
            Setup.cars[i]=(Vehicle+5*i)%pk::VehicleCount;
        }
        if(!SessionPK.Start(Setup)){NotifyPK(UTF8_TO_TCHAR(SessionPK.Error()));return;}
    }
    Audio(TEXT("Accept"));
    BeginRace();
}
void APKDriver::FreeDrivePK() {
    RemoveSplitPK(); DisconnectPK();
    SettingsPK=0; CapturePK=Dev=Bot=GodMode=SplitPK=LookBack=HubMenuPK=false;
    Round=0; IntroLeft=FinishAge=NoticeLeft=0;
    Motor->Stop(); RainPK->Stop(); Motor->SetPaused(false);
    YardPK.vx=YardPK.vy=YardPK.turn=YardPK.slide=0.;
    Page=EPKPage::Yard;
    Scene(false);
    if(!Failure.IsEmpty()||Bodies.IsEmpty()||!Sky) {
        if(Failure.IsEmpty())Failure=TEXT("No se pudo preparar el mundo libre");
        Garage();return;
    }
    WasIdle=true;
    if(auto* HintPK=Sound(TEXT("Idle"))) {
        Motor->SetSound(HintPK);Motor->SetVolumeMultiplier(.19f*PK::MotorMix*FXGainPK());Motor->Play();
    }
    YardViewPK(0.f);
}

void APKDriver::HubActionPK() {
    if(HubChoicePK==6){SettingsPK=1;OptionPK=0;return;}
    if(HubChoicePK==7){UKismetSystemLibrary::QuitGame(this,this,EQuitPreference::Quit,false);return;}
    if(HubChoicePK==3) {
        FString Code;FPlatformApplicationMisc::ClipboardPaste(Code);
        Code=Code.TrimStartAndEnd();
        if(Code.IsEmpty()){NotifyPK(TEXT("Copia primero la invitación de la sala."),4.f);return;}
        Garage();OpenInternetPK(Code);return;
    }
    Garage();
    SplitPK=HubChoicePK==4;
    Cup=HubChoicePK==0;
    if(HubChoicePK==1)Row=3;
    if(HubChoicePK==2)OpenInternetPK(FString());
    if(HubChoicePK==5)OpenPK(FString(),PortPK);
}

void APKDriver::Garage(bool KeepRoom) {
    RemoveSplitPK();
    if(!KeepRoom)DisconnectPK();
    else {LocalSlot=0;CancelPK=0;NoticeLeft=0;}
    LookBack=false;Bot=GodMode=false;
    RainPK->Stop();Motor->Stop();
    SettingsPK=0; CapturePK=false;
    IntroLeft=FinishAge=0;
    Round=0; Row=KeepRoom?6:0; Page=EPKPage::Garage; Dev=false;
    Scene(false);
    Journal(KeepRoom?TEXT("BACK_TO_ROOM"):TEXT("GARAGE"));
}
void APKDriver::BeginRace(bool Restart) {
    if (Page==EPKPage::Garage) {
        TablePK={};Round=0;Seed=FParse::Param(FCommandLine::Get(),TEXT("PKTest"))?((!Cup&&Map==3)?195u:29u):uint32(FDateTime::UtcNow().GetTicks());
        for(int i=0;i<8;++i) {
            Grid[i]=(Pilot+i*8)%pk::PilotCount;Cars[i]=i==0?Vehicle:(Vehicle+5*i)%pk::VehicleCount;
        }
        if(OnlinePK) {
            const auto& Setup=SessionPK.Setup();
            Cup=Setup.series>0;if(Cup)SeriesPK=Setup.series;
            Round=Setup.heat;Map=Setup.map;Seed=Setup.seed;LocalSlot=SessionPK.Slot();
            for(int i=0;i<8;++i){Grid[i]=Setup.pilots[i];Cars[i]=Setup.cars[i];}
        } else if(SplitPK) {
            Grid[1]=PilotTwo;Cars[1]=VehicleTwo;
            for(int i=2;i<8;++i) {
                bool Taken=true;
                while(Taken) {
                    Taken=false;
                    for(int j=0;j<i;++j)if(Grid[i]==Grid[j]){Grid[i]=(Grid[i]+1)%pk::PilotCount;Taken=true;break;}
                }
            }
        }
    }
    if(Bot && !OnlinePK && !SplitPK && !Cup && ((Map==5&&Pilot==15)||(Map==6&&Pilot==16))
        && FParse::Param(FCommandLine::Get(),TEXT("PKTest"))) {
        const int DemoGridPK[]={16,15,5,14,0,1,7,2};
        const int DemoCarsPK[]={6,5,3,2,0,1,4,3};
        for(int i=0;i<8;++i) {
            const int FromPK=(Map==5 && i<2)?1-i:i;
            Grid[i]=DemoGridPK[FromPK]; Cars[i]=DemoCarsPK[FromPK];
        }
        Seed=Map==5?42u:36u;
    }
    if(Bot && !OnlinePK && !SplitPK && !Cup && Map==8 && Pilot==20
        && FParse::Param(FCommandLine::Get(),TEXT("PKTest"))) {
        const int PilotsPK[]={20,16,15,19,18,17,0,2},VehiclesPK[]={7,6,5,2,0,1,4,3};
        for(int i=0;i<8;++i){Grid[i]=PilotsPK[i];Cars[i]=VehiclesPK[i];}
        Seed=133u;
    }
    for(auto& GesturePK:GesturesPK)GesturePK={};
    const int Id=CoursePK();
    std::array<pk::Build,8> Stats;
    for (int i=0;i<8;++i) Stats[i]=PK::Specs(Grid[i],Cars[i]);
    const bool Loaded=LoadCircuit(Race,Id);
    Race.trafficEnabled=Id==8 || Id==9 || Id==10;
    const bool Preview=!OnlinePK&&!SplitPK&&FParse::Param(FCommandLine::Get(),TEXT("PKTest"))&&!Cup&&(Id==3||Id>=5);
    Race.lapsToRun=Preview&&(Id<9||Id==11)?1:(Id==2?2:pk::Laps);
    if (!Loaded || !Race.Start(Stats,Seed+Round)) {
        Failure=FString::Printf(TEXT("No se pudo abrir la ruta %s. Revisa Content/Puchi/Tracks."),PK::Maps[Id].Id);
        Journal(TEXT("BAD_TRACK"),true);Garage();return;
    }
    if(SplitPK&&!Partner) {
        Partner=Cast<APKDriver>(UGameplayStatics::CreatePlayer(this,1,true));
        if(!Partner){Garage();NotifyPK(TEXT("No se pudo crear el segundo jugador"),5.f);return;}
        Partner->PrimaryPK=this;Partner->LocalSlot=1;
    }
    if(Partner){Partner->CameraCut=true;Partner->LookBack=false;}
    Race.autoShift=!OnlinePK&&!SplitPK&&Auto;
    Race.autopilot=!OnlinePK&&!SplitPK&&Bot;Race.god=!OnlinePK&&!SplitPK&&GodMode;
    SettingsPK=0;CapturePK=false;
    Page=EPKPage::Race;Dev=false;CameraCut=true;LookBack=false;
    NoticeLeft=ShiftWarn=BrakeTimer=WindTimer=ContactTimer=CameraJolt=0;Sector=-1;
    FinishAge=ItemHitTimer=0.f;
    IntroLeft=6.f;IntroTicksPK=360;CancelPK=0;ExitArmedPK=false;
    Scene(true);
    if(!Sky||Bodies.Num()!=pk::Drivers||!Cam||(Partner&&!Partner->Cam)||!Failure.IsEmpty()){
        if(Failure.IsEmpty())Failure=TEXT("No se pudo preparar la escena o la cámara. Revisa Saved/Logs.");
        Journal(TEXT("BAD_SCENE"),true);
        Garage();return;
    }
    RainPK->Stop();
    if(Race.surfaces.Rainy()) {
        if(auto* LoopPK=Sound(TEXT("Rain"))) {
            RainPK->SetSound(LoopPK);RainPK->SetVolumeMultiplier(.22f*FXGainPK());RainPK->Play();
        }
    }
    Sound(TEXT("Warning"));Sound(TEXT("Emote"));GraphicPK(TEXT("Emote"));
    // Load the cues before the camera starts moving.
    Sound(TEXT("ItemHit"));Sound(TEXT("Rev"));Sound(TEXT("Tick"));Sound(TEXT("Go"));
    RadioCard=0;
    WasIdle=true;
    if (auto* Wave=Sound(TEXT("Idle"))) {
        Motor->SetSound(Wave);Motor->SetVolumeMultiplier(.19f*PK::MotorMix*FXGainPK());Motor->SetPitchMultiplier(1);Motor->Play();
    }
    View(0.f);
    if(Partner)Partner->RaceViewPK(0.f,*this);
    if(OnlinePK)SessionPK.Ready();
    UE_LOG(LogPuchi,Log,TEXT("PK_DRIVER pilot=%s vehicle=%s slot=%d"),
        PK::Pilots[Grid[LocalSlot]].Id,PK::Vehicles[Cars[LocalSlot]].Id,LocalSlot);
    Journal(Restart?TEXT("RESTART"):TEXT("GRID"),true);
}
int APKDriver::Overall(int Id) const {return TablePK.Rank(Id);}
void APKDriver::Finish() {
    if (Page!=EPKPage::Race) return;
    for(int i=0;i<8;++i)
        TablePK.Add(i,FMath::Clamp(Race.cars[i].place,1,8),Race.cars[i].dnf);
    RemoveSplitPK();
    Page=EPKPage::Results;Dev=false;Motor->Stop();Journal(TEXT("FINISH"),true);
    if(OnlinePK) {
        ResultsDelayPK=MoreHeatsPK()?float(pk::Intermission):Cup?15.f:10.f;
        SessionPK.EndRace(TablePK);
    }
}
void APKDriver::Advance() {
    if(OnlinePK) {
        if(MoreHeatsPK())return;
        if(Cup&&Page==EPKPage::Results){Page=EPKPage::Cup;return;}
        ResultsDelayPK=0;
        if(!SessionPK.Started())Garage(true);
        return;
    }
    if (Page==EPKPage::Results && Cup) {
        if(MoreHeatsPK()) {++Round;BeginRace();}
        else { Page=EPKPage::Cup; Journal(TEXT("CUP_END"),true); }
    } else Garage();
}

void APKDriver::DevKeys(int Step,bool Accept) {
    DevRow=(DevRow+Step+7)%7;
    if(!Accept)return;
    switch(DevRow) {
    case 0: Bot=!Bot;Race.autopilot=Bot;break;
    case 1: GodMode=!GodMode;Race.god=GodMode;break;
    case 2: Race.Give(0,pk::Item(DevItem)); DevItem=DevItem%(pk::ItemCount-1)+1;break;
    case 3: Race.ResetCar(0);CameraCut=true;break;
    case 4: GraphicsPK=Low?3:0;ApplyQualityPK();SaveSettingsPK();break;
    case 5: Journal(TEXT("MANUAL"),true);NotifyPK(TEXT("Estado guardado en Saved"));break;
    case 6: BeginRace(true);break;
    }
}
void APKDriver::Keys(float Dt) {
    const int PadCount=FPKPad::Poll(PadsPK);
    ConnectedPK=PadCount;
    const FPKPad EmptyPad{};
    // One pad + keyboard: P1 owns the keyboard, P2 owns the pad. With two, assign by controller slot.
    const FPKPad& First=(Partner && PadCount<2 && Page==EPKPage::Race)?EmptyPad:PadsPK[0];
    const FPKPad& Second=PadsPK[PadCount>1?1:0];
    auto MaskPK=[](const FKey& Key)->unsigned {
        if(Key==EKeys::Gamepad_FaceButton_Bottom)return FPKPad::A;
        if(Key==EKeys::Gamepad_FaceButton_Right)return FPKPad::B;
        if(Key==EKeys::Gamepad_FaceButton_Left)return FPKPad::X;
        if(Key==EKeys::Gamepad_FaceButton_Top)return FPKPad::Y;
        if(Key==EKeys::Gamepad_LeftThumbstick)return FPKPad::LS;
        if(Key==EKeys::Gamepad_RightThumbstick)return FPKPad::RS;
        if(Key==EKeys::Gamepad_LeftTrigger)return FPKPad::BrakeKey;
        if(Key==EKeys::Gamepad_RightTrigger)return FPKPad::GasKey;
        if(Key==EKeys::Gamepad_LeftShoulder)return FPKPad::LB;
        if(Key==EKeys::Gamepad_RightShoulder)return FPKPad::RB;
        if(Key==EKeys::Gamepad_DPad_Up)return FPKPad::Up;
        if(Key==EKeys::Gamepad_DPad_Down)return FPKPad::Down;
        if(Key==EKeys::Gamepad_DPad_Right)return FPKPad::Right;
        if(Key==EKeys::Gamepad_DPad_Left)return FPKPad::Left;
        if(Key==EKeys::Gamepad_Special_Right)return FPKPad::Menu;
        if(Key==EKeys::Gamepad_Special_Left)return FPKPad::View;
        return 0;
    };
    if(!PadCount){
        // UE input is the fallback on platforms without the native backend.
        auto& PadUE=PadsPK[0];
        const FKey PadKeys[]={EKeys::Gamepad_FaceButton_Bottom,EKeys::Gamepad_FaceButton_Right,
            EKeys::Gamepad_FaceButton_Left,EKeys::Gamepad_FaceButton_Top,EKeys::Gamepad_DPad_Up,
            EKeys::Gamepad_DPad_Down,EKeys::Gamepad_DPad_Left,EKeys::Gamepad_DPad_Right,
            EKeys::Gamepad_LeftShoulder,EKeys::Gamepad_RightShoulder,EKeys::Gamepad_LeftTrigger,
            EKeys::Gamepad_RightTrigger,EKeys::Gamepad_LeftThumbstick,EKeys::Gamepad_RightThumbstick};
        for(const auto& PadKey:PadKeys) {
            if(IsInputKeyDown(PadKey))PadUE.Held|=MaskPK(PadKey);
            if(WasInputKeyJustPressed(PadKey))PadUE.Pressed|=MaskPK(PadKey);
        }
        PadUE.RT=GetInputAnalogKeyState(EKeys::Gamepad_RightTriggerAxis);
        PadUE.LT=GetInputAnalogKeyState(EKeys::Gamepad_LeftTriggerAxis);
        PadUE.LX=GetInputAnalogKeyState(EKeys::Gamepad_LeftX);
        PadUE.LY=GetInputAnalogKeyState(EKeys::Gamepad_LeftY);
    }
    // Never combine the native and UE edge of the same press on adjacent frames.
    auto Edge=[&](const FKey& Key){const unsigned M=MaskPK(Key);return M&&PadCount?(First.Pressed&M)!=0:WasInputKeyJustPressed(Key);};
    auto Held=[&](const FKey& Key){const unsigned M=MaskPK(Key);return M&&PadCount?(First.Held&M)!=0:IsInputKeyDown(Key);};
    const bool Yes=Edge(EKeys::Enter)||Edge(EKeys::Gamepad_FaceButton_Bottom);
    const bool Back=Edge(EKeys::Escape)||Edge(EKeys::BackSpace)||Edge(EKeys::Gamepad_FaceButton_Right);
    int Dir=int(Edge(EKeys::Right)||Edge(EKeys::D)||Edge(EKeys::Gamepad_DPad_Right))-int(Edge(EKeys::Left)||Edge(EKeys::A)||Edge(EKeys::Gamepad_DPad_Left));
    int Y=int(Edge(EKeys::Down)||Edge(EKeys::S)||Edge(EKeys::Gamepad_DPad_Down))-int(Edge(EKeys::Up)||Edge(EKeys::W)||Edge(EKeys::Gamepad_DPad_Up));
    const float Analog=First.LX;
    const float Vertical=First.LY;
    const bool PadShift=Edge(EKeys::Gamepad_RightShoulder)||Edge(EKeys::Gamepad_LeftShoulder);
    if(First.Pressed||First.RT>.1f||First.LT>.1f||Edge(EKeys::Gamepad_FaceButton_Bottom)||PadShift||Edge(EKeys::Gamepad_DPad_Right)||Edge(EKeys::Gamepad_DPad_Left)||FMath::Abs(Analog)+FMath::Abs(Vertical)>.3f)UsePad=true;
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
    if(SettingsPK){SettingsKeysPK(Y,Dir,Yes,Back);return;}
    if(Page==EPKPage::Yard) {
        const bool TogglePK=Edge(EKeys::E)||Edge(EKeys::Gamepad_FaceButton_Top)||
            Edge(EKeys::Gamepad_Special_Right)||Edge(EKeys::Escape);
        if(TogglePK || (HubMenuPK&&Back)) {
            HubMenuPK=!HubMenuPK;
            MenuStick=.23f;
            YardPK.vx=YardPK.vy=0.;
            Audio(TEXT("Click"),.45f);return;
        }
        if(HubMenuPK) {
            if(Y){HubChoicePK=(HubChoicePK+Y+8)%8;Audio(TEXT("Click"),.40f);}
            if(Yes){Audio(TEXT("Accept"));HubActionPK();}
            return;
        }
        const auto AxisPK=[&](int Index) {
            const unsigned Bit=BindPadPK[Index];
            return Bit==FPKPad::GasKey?First.RT:Bit==FPKPad::BrakeKey?First.LT:float(First.Active(Bit));
        };
        if(Edge(BindKeysPK[9])||First.Edge(BindPadPK[9]))YardPK={};
        const double TurnPK=FMath::Clamp(double(Analog)+int(Held(BindKeysPK[3])||Held(EKeys::D)||AxisPK(3)>.5)-
            int(Held(BindKeysPK[2])||Held(EKeys::A)||AxisPK(2)>.5),-1.,1.);
        YardPK.Step(Dt,Held(BindKeysPK[0])||Held(EKeys::W)?1.:AxisPK(0),
            Held(BindKeysPK[1])||Held(EKeys::S)?1.:AxisPK(1),TurnPK,Held(BindKeysPK[6])||AxisPK(6)>.5);
        if(YardPK.bump)Audio(TEXT("Brake"),.19f);
        if(Edge(BindKeysPK[11])||First.Edge(BindPadPK[11]))Tune(1);
        if(Edge(BindKeysPK[10])||First.Edge(BindPadPK[10]))Tune(-1);
        return;
    }
    if(Page==EPKPage::Garage) {
        if(Edge(EKeys::F2)||Edge(EKeys::Gamepad_Special_Left)){
            if(SessionPK.LocalReady())SessionPK.SetReady(false);
            SettingsPK=1;OptionPK=0;return;
        }
        if(!Failure.IsEmpty()){if(Back)UKismetSystemLibrary::QuitGame(this,this,EQuitPreference::Quit,false);return;}
        if(Back&&(OnlinePK||InternetPendingPK)) {
            if(SessionPK.LocalReady())SessionPK.SetReady(false);
            else {DisconnectPK();NoticeLeft=0;}
            return;
        }
        if(InternetPendingPK)return;
        if(!OnlinePK && (Edge(EKeys::O)||Edge(EKeys::Gamepad_FaceButton_Left))) {
            OpenInternetPK(FString());return;
        }
        if(!OnlinePK && !SplitPK && Edge(EKeys::J)) {
            FString Code;FPlatformApplicationMisc::ClipboardPaste(Code);
            Code=Code.TrimStartAndEnd();
            if(Code.IsEmpty()){NotifyPK(TEXT("Copiá primero el código que te compartió el anfitrión."),6.f);return;}
            OpenInternetPK(Code);return;
        }
        if(InternetModePK && Edge(EKeys::C)) {
            if(!RoomCodePK.IsEmpty()){FPlatformApplicationMisc::ClipboardCopy(*RoomCodePK);NotifyPK(TEXT("Código de sala copiado."));}
            return;
        }
        if(!OnlinePK&&Edge(EKeys::H)){OpenPK(FString(),PortPK);return;}
        if(!OnlinePK&&(Edge(EKeys::L)||Edge(EKeys::Gamepad_FaceButton_Top))) {
            SplitPK=!SplitPK;Cup=false;return;
        }
        if(SplitPK){
            const FPKPad& Other=PadCount==2?PadsPK[1]:EmptyPad;
            PilotTwo=(PilotTwo+pk::PilotCount+int(Edge(EKeys::K)||Other.Edge(FPKPad::Right))-int(Edge(EKeys::J)||Other.Edge(FPKPad::Left)))%pk::PilotCount;
            VehicleTwo=(VehicleTwo+pk::VehicleCount+int(Edge(EKeys::I)||Other.Edge(FPKPad::Up))-int(Edge(EKeys::U)||Other.Edge(FPKPad::Down)))%pk::VehicleCount;
        }
        Row=(Row+Y+7)%7;
        if(Y||Dir)Audio(TEXT("Click"),.42f);
        if(Dir) {
            const int N=Dir;
            switch(Row) {
            case 0:Pilot=(Pilot+N+pk::PilotCount)%pk::PilotCount;SwapPreview();break;
            case 1:Vehicle=(Vehicle+N+pk::VehicleCount)%pk::VehicleCount;SwapPreview();break;
            case 2:if(!SplitPK&&(!OnlinePK||SessionPK.Server()))Cup=!Cup;break;
            case 3:if(!OnlinePK||SessionPK.Server()) {
                if(Cup)SeriesPK=1+(SeriesPK-1+N+pk::SeriesCount)%pk::SeriesCount;
                else Map=(Map+N+pk::TrackCount)%pk::TrackCount;
            }break;
            case 4:Auto=!Auto;break;
            case 5:break;
            }
            if(OnlinePK && (Row==0||Row==1||Row==4||((Row==2||Row==3)&&SessionPK.Server()))) {
                if(SessionPK.LocalReady())SessionPK.SetReady(false);
                return;
            }
        }
        if(Yes&&Row==5){
            if(SessionPK.LocalReady())SessionPK.SetReady(false);
            SettingsPK=1;OptionPK=0;return;
        }
        if(Yes&&Row==6){StartPK();return;}
        if(Yes){Audio(TEXT("Click"));Row=(Row+1)%7;}
        if(Edge(EKeys::SpaceBar)||Edge(EKeys::Gamepad_Special_Right)){StartPK();return;}
        if(Edge(EKeys::PageUp)||Edge(EKeys::Gamepad_RightShoulder))Tune(1);
        if(Edge(EKeys::PageDown)||Edge(EKeys::Gamepad_LeftShoulder))Tune(-1);
        if(Back)FreeDrivePK();
        return;
    }
    if(Page==EPKPage::Results||Page==EPKPage::Cup) {
        if(Yes||Edge(EKeys::Gamepad_Special_Right)||(OnlinePK&&Back))Advance();
        else if(Back)Garage();
        return;
    }
    const bool WantsPause=(Partner&&Second.Edge(FPKPad::Menu))||Edge(EKeys::P)||Edge(EKeys::Gamepad_Special_Right)||Edge(EKeys::Escape);
    if(Page==EPKPage::Pause) {
        PauseRow=(PauseRow+Y+5)%5;
        if(Back||WantsPause||(Yes&&PauseRow==0)){Page=EPKPage::Race; Motor->SetPaused(false);return;}
        if(Yes) {
            if(PauseRow==1){Auto=!Auto;Race.autoShift=!SplitPK&&Auto;}
            if(PauseRow==2){SettingsPK=1;OptionPK=0;return;}
            if(PauseRow==3){Motor->SetPaused(false);BeginRace(true);}
            if(PauseRow==4){Motor->SetPaused(false);Garage();}
        }
        return;
    }
#if !UE_BUILD_SHIPPING
    if(!OnlinePK&&!Partner&&(Edge(EKeys::F3)||(Held(EKeys::Gamepad_Special_Left)&&Edge(EKeys::Gamepad_FaceButton_Top))))Dev=!Dev;
#endif
    if(Dev){ if(Back) Dev=false;else DevKeys(Y,Yes);return;}
    if(OnlinePK) {
        // Holding Start across a slow scene load must not close the room.
        const bool ExitHeldPK=Held(EKeys::Escape)||Held(EKeys::Gamepad_Special_Right);
        if(!ExitHeldPK)ExitArmedPK=true;
        CancelPK=ExitArmedPK&&ExitHeldPK?CancelPK+Dt:0.f;
        if(CancelPK>=1.5f){Garage();return;}
        if(CancelPK>.15f)NotifyPK(TEXT("Mantén para salir de la sala"),.25f);
        if(!SessionPK.Running())return;
    }
    if(!OnlinePK&&WantsPause){Page=EPKPage::Pause;PauseRow=0;Motor->SetPaused(true);return;}
    const auto DigitalPK=[&](int Idx) {
        if(Held(BindKeysPK[Idx]))return true;
        const FKey OtherKey=Idx==0?EKeys::W:Idx==1?EKeys::S:Idx==2?EKeys::A:Idx==3?EKeys::D:EKeys::X;
        if(Idx>3&&Idx!=6)return false;
        for(const FKey& UsedKey:BindKeysPK)if(OtherKey==UsedKey)return false;
        return Held(OtherKey);
    };
    const auto PedalPK=[&](const FPKPad& Device,int Idx) {
        const unsigned Binding=BindPadPK[Idx];
        if(Binding==FPKPad::GasKey)return Device.RT;
        if(Binding==FPKPad::BrakeKey)return Device.LT;
        return Device.Active(Binding)?1.f:0.f;
    };
    const auto TapPK=[&](int Idx){return Edge(BindKeysPK[Idx])||First.Edge(BindPadPK[Idx]);};
    const auto DownPK=[&](int Idx){return DigitalPK(Idx)||First.Active(BindPadPK[Idx]);};
    if(TapPK(11))Tune(1);
    if(TapPK(10))Tune(-1);
    const float StepTime=FMath::Clamp(Dt,0.f,.12f);
    pk::Input In;
    In.throttle=DigitalPK(0)?1.:PedalPK(First,0);
    In.brake=DigitalPK(1)?1.:PedalPK(First,1);
    In.steer=FMath::Clamp(double(Analog)+int(DownPK(3))-int(DownPK(2)),-1.,1.);
    In.shiftUp=TapPK(4);
    In.shiftDown=TapPK(5);
    In.drift=DownPK(6);
    In.use=TapPK(7);
    auto& GesturePK=GesturesPK[LocalSlot];
    In.emote=GesturePK.Tap(Dt,First.Active(FPKPad::Y),First.Edge(FPKPad::Y)||Edge(EKeys::T));
    const bool RearPK=BindPadPK[8]==FPKPad::Y?GesturePK.held>.19:First.Active(BindPadPK[8]);
    LookBack=!Race.cars[LocalSlot].finished&&Race.countdown<=0.&&(DigitalPK(8)||RearPK);
    In.back=LookBack||Vertical<-.5f||Held(EKeys::LeftShift);
    In.recover=Race.countdown<=0.&&TapPK(9);
    In.assisted=Auto;
    if(OnlinePK){
        SessionPK.Submit(In);
        pk::Frame FramePK;
        while(!Race.done&&SessionPK.Next(FramePK))StepPK(1./60.,FramePK.inputs,FramePK.mask);
    }else{
        std::array<pk::Input,8> Inputs{};
        Inputs[0]=In;
        if(Partner) {
            auto& Two=Inputs[1];
            Two.assisted=true;
            Two.throttle=Held(EKeys::I)?1.:PedalPK(Second,0);Two.brake=Held(EKeys::K)?1.:PedalPK(Second,1);
            Two.steer=FMath::Clamp(double(Second.LX)+int(Held(EKeys::L)||Second.Active(BindPadPK[3]))-int(Held(EKeys::J)||Second.Active(BindPadPK[2])),-1.,1.);
            Two.drift=Held(EKeys::RightShift)||Second.Active(BindPadPK[6]);
            Two.use=Edge(EKeys::O)||Second.Edge(BindPadPK[7]);
            Two.recover=Race.countdown<=0.&&(Edge(EKeys::U)||Second.Edge(BindPadPK[9]));
            Two.emote=GesturesPK[1].Tap(Dt,Second.Active(FPKPad::Y),Second.Edge(FPKPad::Y)||Edge(EKeys::N));
            const bool RearTwoPK=BindPadPK[8]==FPKPad::Y?GesturesPK[1].held>.19:Second.Active(BindPadPK[8]);
            Partner->LookBack=!Race.cars[1].finished&&Race.countdown<=0.&&(Held(EKeys::M)||RearTwoPK);
            Two.back=Partner->LookBack||Second.LY<-.5f;
        }
        StepPK(StepTime,Inputs,Partner?3u:1u);
    }
    const auto& C=Race.cars[LocalSlot];
    if(In.brake>.5&&C.speed>12&&BrakeTimer<=0){Audio(TEXT("Brake"),.16f);BrakeTimer=1.35f;}
    const int NewSector=int(Race.time/5.);
    if(NewSector!=Sector) {Sector=NewSector;Journal(TEXT("STATE"),true);}
    FinishAge=float(C.finishAge);
    if(Race.done){LookBack=false;NoticeLeft=0;Finish();}
}
void APKDriver::StepPK(double Dt,const std::array<pk::Input,8>& Inputs,unsigned Mask) {
    if(IntroLeft>0.f){
        const float Before=IntroLeft;
        IntroLeft=OnlinePK?float(--IntroTicksPK)/60.f:FMath::Max(0.f,IntroLeft-float(Dt));
        if(Before>1.f && IntroLeft<=1.f)Audio(TEXT("Rev"),.75f);
        if(IntroLeft<=0.f)Audio(TEXT("Tick"));
        return;
    }
    bool SoundPK=false;
    for(int i=0;i<pk::Drivers;++i) {
        const bool TriggerPK=(Mask&(1u<<i))&&Inputs[i].emote&&Race.countdown<=0.&&!Race.cars[i].finished;
        if(GesturesPK[i].Play(Dt,TriggerPK))SoundPK=true;
    }
    if(SoundPK)Audio(TEXT("Emote"),.47f);
    if(Inputs[LocalSlot].recover)CameraCut=true;
    if(Partner&&Inputs[1].recover)Partner->CameraCut=true;
    const int Before=FMath::CeilToInt(Race.countdown);
    if(OnlinePK||Partner)Race.StepPlayers(Dt,Inputs,Mask);
    else Race.Step(Dt,Inputs[0]);
    if(Before!=FMath::CeilToInt(Race.countdown)&&Race.countdown>0)Audio(TEXT("Tick"));
    Events();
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
    if (auto* W=Sound(Key)) UGameplayStatics::PlaySound2D(this,W,Gain*PK::SfxMix*FXGainPK(),Pitch);
}
void APKDriver::Tune(int Step) {
    OldStation=Station;
    const auto ChoicePK=RadioPK.Tune(Step,GetWorld()->GetRealTimeSeconds(),unsigned(FMath::Rand()));
    Station=ChoicePK.Channel;Song=ChoicePK.Track;
    FadingPK->Stop();
    Swap(Music,FadingPK);
    FadingPK->FadeOut(.54f,0.f);
    if(AnnouncerPK->IsPlaying())AnnouncerPK->FadeOut(.12f,0.f);
    IdentTimePK=0.f;
    RadioWait=1.5f;
    if(Station<3) {
        if(auto* TrackPK=Sound(FString::Printf(TEXT("Radio%d_%d"),Station,Song))) {
            const float OffsetPK=ChoicePK.RandomOffset?float(TrackPK->GetDuration())*FMath::FRandRange(.08f,.72f):0.f;
            Music->SetSound(TrackPK);
            Music->SetVolumeMultiplier(PK::RadioMix[Station][Song]*SongGainPK());
            Music->FadeIn(.62f,1.f,OffsetPK);
            if(ChoicePK.Announce) {
                if(auto* IdentPK=Sound(FString::Printf(TEXT("Ident%d"),Station))) {
                    constexpr float LevelsPK[]={.48f,.85f,.69f};
                    AnnouncerPK->Stop();
                    AnnouncerPK->SetSound(IdentPK);
                    IdentTimePK=float(IdentPK->GetDuration());
                    IdentLevelPK=LevelsPK[Station];
                    AnnouncerPK->SetVolumeMultiplier(IdentLevelPK*SongGainPK());
                    AnnouncerPK->FadeIn(.21f,1.f);
                }
            }
        }
    }
    if(Step)RadioCard=2.6f;
}
void APKDriver::UpdateAudio(float Dt) {
    RadioWait-=Dt;RadioCard=FMath::Max(0.f,RadioCard-Dt);
    if(RadioWait<=0&&Station<3&&!Music->IsPlaying())Tune(0);
    if(Station<3) {
        const float DuckPK=FMath::Clamp(IdentTimePK/.72f,0.f,1.f);
        Music->SetVolumeMultiplier(PK::RadioMix[Station][Song]*SongGainPK()*(1.f-.22f*DuckPK));
        if(IdentTimePK>0.f) {
            AnnouncerPK->SetVolumeMultiplier(IdentLevelPK*SongGainPK()*DuckPK);
            IdentTimePK=FMath::Max(0.f,IdentTimePK-Dt);
        }
    }
    if(Page==EPKPage::Yard) {
        const float AmountPK=float(YardPK.Speed()/30.);
        const bool StoppedPK=AmountPK<.04f;
        if(StoppedPK!=WasIdle) {
            Motor->Stop();Motor->SetSound(Sound(StoppedPK?TEXT("Idle"):TEXT("Motor")));Motor->Play();WasIdle=StoppedPK;
        }
        Motor->SetPitchMultiplier(StoppedPK?1.f:.60f+AmountPK*.87f);
        Motor->SetVolumeMultiplier((HubMenuPK?.075f:.19f+AmountPK*.12f)*PK::MotorMix*FXGainPK());
        return;
    }
    if (Page!=EPKPage::Race || Race.done)return;
    const auto& C=Race.cars[LocalSlot];
    const bool Idle=FMath::Abs(C.speed)<.75;
    if(auto* W=Sound(Idle?TEXT("Idle"):TEXT("Motor"))) {
        if(WasIdle!=Idle){Motor->Stop();Motor->SetSound(W);Motor->Play();WasIdle=Idle;}
        const float Pitch=Idle?1.f:float(.46+.88*C.rpm+(C.build.bike?.25:0)+(C.engineBrake>0?.19:0));
        Motor->SetPitchMultiplier(Pitch);
        Motor->SetVolumeMultiplier(PK::MotorMix*FXGainPK()*(Idle?.19f:float(.22+.23*C.rpm)));
    }
}
void APKDriver::Events() {
    WorldEventsPK();
    static const TCHAR* Names[]={TEXT("Go"),TEXT("Shift"),TEXT("Error"),TEXT("Drift"),TEXT("Boost"),TEXT("Pickup"),TEXT("Coin"),TEXT("Launch"),TEXT("Hit"),TEXT("Explosion"),TEXT("Swap"),TEXT("Lap"),TEXT("Finish"),TEXT("Hit"),TEXT("Error"),TEXT("Boost"),nullptr,TEXT("Rev"),nullptr,TEXT("Hit"),TEXT("Warning")};
    static_assert(int(pk::Cue::Warning)+1==int(UE_ARRAY_COUNT(Names)),"Missing sound in cue table");
    for(const auto& Ev:Race.events) {
        if (Ev.cue==pk::Cue::Pickup) {
            const auto G=Race.DrawState(Ev.car);
            UE_LOG(LogPuchi,Log,TEXT("DRAW car=%d rank=%d lap=%d item=%d gap=%.2f stalling=%.2f"),Ev.car,G.place,G.lap,int(Ev.item),G.gapSeconds,G.stalling);
        }
        if(!Names[int(Ev.cue)])continue;
        const bool MinePK=Ev.car==LocalSlot||(Partner&&Ev.car==1);
        const bool PlayerInvolved=MinePK||Ev.other==LocalSlot||(Partner&&Ev.other==1);
        if(Ev.cue==pk::Cue::Warning) {
            if(MinePK)Audio(TEXT("Warning"),.57f);
            continue;
        }
        if(Ev.cue==pk::Cue::Contact && PlayerInvolved) {
            if(Ev.car==LocalSlot||Ev.other==LocalSlot)CameraJolt=FMath::Max(CameraJolt,.33f);
            if(Partner&&(Ev.car==1||Ev.other==1))Partner->CameraJolt=.33f;
            if(ContactTimer<=0.f){Audio(TEXT("Hit"),.73f,1.17f);ContactTimer=.19f;}
            continue;
        }
        if(Ev.cue==pk::Cue::Swap && PlayerInvolved) {
            if(Ev.car==LocalSlot||Ev.other==LocalSlot){CameraCut=true;CameraJolt=.62f;}
            if(Partner&&(Ev.car==1||Ev.other==1)){Partner->CameraCut=true;Partner->CameraJolt=.62f;}
            Audio(TEXT("Swap"),.85f,.88f);
            NotifyPK(TEXT("¡Intercambio!"),.9f);
            continue;
        }
        // Hit belongs to the victim. Only the two participants hear the 1.7 s sample.
        if(Ev.cue==pk::Cue::Hit) {
            if(Ev.car==LocalSlot)CameraJolt=.64f;
            if(Partner&&Ev.car==1)Partner->CameraJolt=.64f;
            if(PlayerInvolved&&Ev.other>=0&&Ev.item!=pk::Item::None&&ItemHitTimer<=0.f) {
                Audio(TEXT("ItemHit"),1.40f);
                ItemHitTimer=.25f;
            }
            continue;
        }
        if(!MinePK && Ev.cue!=pk::Cue::Go) {
            if (Ev.cue==pk::Cue::Explosion||Ev.cue==pk::Cue::Contact||Ev.cue==pk::Cue::Swap) {
                const auto& C=Race.cars[LocalSlot];
                const double Gap=FMath::Abs(FMath::Fmod(Ev.distance-C.distance,Race.length));
                const double Distance=FMath::Min(Gap,Race.length-Gap);
                if(Distance<24. && (Ev.cue!=pk::Cue::Contact||ContactTimer<=0.f)) {
                    Audio(Names[int(Ev.cue)],float(.42*(1.-Distance/24.)));
                    if(Ev.cue==pk::Cue::Contact)ContactTimer=.14f;
                }
            }
            continue;
        }
        const float Level=(Ev.cue==pk::Cue::Error||Ev.cue==pk::Cue::Penalty)?.085f:
            Ev.cue==pk::Cue::EngineBrake?.32f:Ev.cue==pk::Cue::Shift?.30f:Ev.cue==pk::Cue::Drift?.24f:.60f;
        Audio(Names[int(Ev.cue)],Level);
        if(Ev.cue==pk::Cue::Launch)NoticeLeft=0;
        if(Ev.cue==pk::Cue::Penalty)Audio(TEXT("Brake"),.16f,.86f);
        if(Ev.cue==pk::Cue::Error){NotifyPK(TEXT("Revisa la marcha"),.7f);Audio(TEXT("Rev"),.28f*PK::MotorMix);ShiftWarn=.8f;}

        if(Ev.cue==pk::Cue::Boost&&WindTimer<=0){Audio(TEXT("Air"),.23f);WindTimer=1;}
    }
}
void APKDriver::PlayerTick(float Dt) {
    Super::PlayerTick(Dt);
    if(!IsLocalController()||!Cam||PrimaryPK||!Stage)return;
    TickInternetPK(Dt);
    // Continue servicing both sides while the scoreboard is on screen.
    if(OnlinePK){
        SessionPK.Poll(Dt,Pilot,Vehicle,Map,Cup?SeriesPK:0);
        if(!SessionPK.Active()){
            const FString ErrorPK=UTF8_TO_TCHAR(SessionPK.Error());
            Garage();NotifyPK(ErrorPK,5.f);return;
        }
        if(Page==EPKPage::Results||Page==EPKPage::Cup){
            if(Cup&&SessionPK.ScoresReady())TablePK=SessionPK.Scores();
            const auto& HeatPK=SessionPK.Setup();
            if(MoreHeatsPK()&&SessionPK.Started()&&HeatPK.heat==Round+1) {
                Round=HeatPK.heat;Map=HeatPK.map;TablePK=SessionPK.Scores();
                BeginRace();return;
            }
            if(Cup&&!MoreHeatsPK()&&Page==EPKPage::Results&&ResultsDelayPK<=9.f)Page=EPKPage::Cup;
            ResultsDelayPK=FMath::Max(0.f,ResultsDelayPK-Dt);
            if(ResultsDelayPK<=0.f&&!SessionPK.Started()){Garage(true);return;}
        }else if(Page==EPKPage::Race&&!SessionPK.Started()){
            Garage(true);NotifyPK(TEXT("El anfitrión cerró la carrera. Seguís en la sala."),5.f);return;
        }else if(Page==EPKPage::Garage){
            if(SessionPK.Started()){BeginRace();return;}
            if(!SessionPK.Server()&&SessionPK.Slot()>0){
                Map=SessionPK.Setup().map;Cup=SessionPK.Setup().series!=0;
                if(Cup)SeriesPK=SessionPK.Setup().series;
            }
        }
    }
    SmoothedFpsPK=FMath::Lerp(SmoothedFpsPK,1.f/FMath::Max(.001f,Dt),.065f);
    Clock+=Dt;NoticeLeft-=Dt;ShiftWarn-=Dt;BrakeTimer-=Dt;WindTimer-=Dt;
    ContactTimer-=Dt;ItemHitTimer-=Dt;
    CameraJolt=FMath::Max(0.f,CameraJolt-Dt*2.9f);
    Keys(Dt);
    UpdateAudio(Dt);
    if(Page==EPKPage::Yard)YardViewPK(Dt);
    else if(Page==EPKPage::Garage||Page==EPKPage::Results||(Page==EPKPage::Race&&!Dev))View(Dt);
    if(Partner&&Page==EPKPage::Race){
        Partner->CameraJolt=FMath::Max(0.f,Partner->CameraJolt-Dt*2.9f);
        Partner->RaceViewPK(Dt,*this);
    }
}
