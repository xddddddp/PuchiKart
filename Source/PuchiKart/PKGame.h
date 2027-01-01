#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/HUD.h"
#include "Sim/Network.h"
#include "PKPad.h"
#include "Sim/Paddock.h"
#include "PKRadio.h"
#include "PKGame.generated.h"

class UProceduralMeshComponent;
class UTexture;
class UTexture2D;
class UPlanarReflectionComponent;
class UAudioComponent;
class USoundWave;
class ACameraActor;
class UPointLightComponent;
class UMaterialInstanceDynamic;
struct FPKModel;
struct FPKStreetFX;
namespace pk { class EOSRoom; }

DECLARE_LOG_CATEGORY_EXTERN(LogPuchi, Log, All);

enum class EPKPage : uint8 { Yard, Garage, Race, Pause, Results, Cup };
namespace PK {
    struct Vehicle { const TCHAR* Id; const TCHAR* Name; pk::Build Stats; double SeatX,SeatZ; };
    struct Pilot { const TCHAR* Id; const TCHAR* Name; int Bias; };
    struct Circuit { const TCHAR* Id; const TCHAR* Name; const TCHAR* Sky; };
    extern const Vehicle Vehicles[pk::VehicleCount];
    extern const Pilot Pilots[pk::PilotCount];
    extern const Circuit Maps[pk::TrackCount];
    extern const TCHAR* const Items[pk::ItemCount];
    extern const TCHAR* const Rewards[pk::ItemCount];
    extern const TCHAR* const Stations[4];
    pk::Build Specs(int PilotId,int VehicleId);
    FVector Position(const pk::Pose& P,double Height=0);
    FRotator Facing(const pk::Pose& P);
    FString DataPath(const FString& Path);
}

UCLASS()
class APKGameMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    APKGameMode();
};

UCLASS()
class APKDriver : public APlayerController
{
    GENERATED_BODY()
public:
    APKDriver();
    virtual void BeginPlay() override;
    virtual void PlayerTick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

    pk::Race Race;
    TSharedPtr<pk::EOSRoom> InternetPK;
    // SessionPK holds non-owning links into InternetPK and must close first.
    pk::Network SessionPK;
    void* EOSRuntimePK=nullptr;
    bool InternetModePK=false,InternetPendingPK=false;
    FString InternetStatusPK,RoomCodePK;
    float ResultsDelayPK=0;
    void OpenInternetPK(const FString& Code);
    void TickInternetPK(float Dt);
    int LocalSlot=0;
    UPROPERTY() TObjectPtr<APKDriver> PrimaryPK;
    UPROPERTY() TObjectPtr<APKDriver> Partner;
    void RaceViewPK(float Dt,APKDriver& World);
    bool SplitPK=false;
    int PilotTwo=1,VehicleTwo=1,PortPK=7777;
    int OldStation=3;
    float RadioCard=0;
    FPKRadio RadioPK;
    int GraphicsPK=3,VolumePK[3]={100,85,85};
    float FXGainPK() const {return VolumePK[0]*VolumePK[2]*.0001f;}
    float SongGainPK() const {return VolumePK[0]*VolumePK[1]*.0001f;}
    int SettingsPK=0,OptionPK=0,InputColumnPK=0,ConnectedPK=0;
    bool CapturePK=false;
    static constexpr int ActionsPK=12;
    FKey BindKeysPK[ActionsPK];
    unsigned BindPadPK[ActionsPK]={};
    FString BindingPK(int Action,int Column) const;
    void SettingsKeysPK(int Vertical,int Horizontal,bool Accept,bool Back);
    void DefaultKeysPK();
    void LoadSettingsPK();
    void SaveSettingsPK();
    void ApplyQualityPK();
    UTexture2D* GraphicPK(const FString& Key);
    EPKPage Page=EPKPage::Garage;
    int Pilot=0,Vehicle=0,Map=0,Row=0,Round=0,Station=0,Song=0;
    int Grid[8]={},Cars[8]={},SeriesPK=1;
    pk::Standings TablePK;
    pk::Paddock YardPK;
    pk::Gesture GesturesPK[8];
    bool HubMenuPK=false;
    int HubChoicePK=0;
    int CoursePK() const {return pk::Course(Cup?SeriesPK:0,Round,Map);}
    const TCHAR* CupTitlePK() const {return SeriesPK==2?TEXT("Copa Horizonte"):TEXT("Copa de Medianoche");}
    bool MoreHeatsPK() const {return Cup && Round+1<pk::HeatCount;}
    int PauseRow=0,DevRow=0,DevItem=1;
    bool Cup=true,Auto=false,Dev=false,Low=false,UsePad=false,CameraCut=true;
    float Clock=0,NoticeLeft=0,ShiftWarn=0,SmoothedFpsPK=60,MenuStick=0,RadioWait=0;
    float IntroLeft=0,FinishAge=0;
    FString Notice,Failure;
    uint32 Seed=0;
    TArray<FVector2D> Outline;
    FVector2D MapCenterPK=FVector2D::ZeroVector;
    double MapSizePK=1.;
    UTexture2D* Icon(const FString& Id);
    void NotifyPK(const FString& Message,float Duration=1.6f);
    int Overall(int Id) const;
    FString RaceName() const;
    FVector EmoteAnchorPK(int SeatPK) const;
    void Audio(const FString& Key,float Gain=0.75f,float Pitch=1.0f);
private:
    UPROPERTY() TArray<TObjectPtr<UObject>> Pins;
    UPROPERTY() TMap<FString,TObjectPtr<UTexture2D>> Icons;
    UPROPERTY() TMap<FString,TObjectPtr<USoundWave>> Sounds;
    UPROPERTY() TObjectPtr<ACameraActor> Cam;
    UPROPERTY() TObjectPtr<AActor> Stage;
    UPROPERTY() TObjectPtr<UAudioComponent> Motor;
    UPROPERTY() TObjectPtr<UAudioComponent> Music;
    UPROPERTY() TObjectPtr<UAudioComponent> RainPK;
    UPROPERTY() TObjectPtr<UAudioComponent> FadingPK;
    UPROPERTY() TObjectPtr<UAudioComponent> AnnouncerPK;
    float IdentLevelPK=0,IdentTimePK=0;
    FPKPad PadsPK[2];
    TSharedPtr<FPKStreetFX> StreetFX;
    void WorldEventsPK();
    void DancePK(int Id,double T);
    void WeatherPK(const FVector& Eye,const FRotator& Aim,double Cover,APKDriver& Viewer);
    void DisconnectPK();
    void OpenPK(const FString& HostAddress,int Port);
    void StartPK();
    void RemoveSplitPK();
    void StepPK(double Dt,const std::array<pk::Input,8>& Inputs,unsigned Mask);
    bool OnlinePK=false,ExitArmedPK=false;
    float CancelPK=0;
    int IntroTicksPK=0;
    TMap<FString,TSharedPtr<FPKModel>> Models;
    TMap<FString,UMaterialInstanceDynamic*> Mats;
    TArray<UProceduralMeshComponent*> Bodies,Heads,Tokens,Missiles,Posts,Halos;
    TArray<int> MissileType;
    TArray<UProceduralMeshComponent*> Blobs,Trails,Sparks;
    TArray<UProceduralMeshComponent*> ShotGlows,CastProps,Impacts,Confirms,Portals,Links;
    // The arrays and components reference materials retained by Pins for each stage.
    TArray<UMaterialInstanceDynamic*> Paint[16],BrightPaint[16];
    bool Bright[8]={};
    TArray<int> CastType;
    TArray<int> LampSides;
    UPlanarReflectionComponent* WetMirror=nullptr;
    TArray<UPointLightComponent*> Lights;
    TArray<FVector2D> Ceilings;
    TArray<double> LampS;
    UProceduralMeshComponent* Sky=nullptr;
    double ArmPK[8]={}, NodPK[8]={};
    TArray<UProceduralMeshComponent*> LampsPK,SpeedLinesPK,ShotRibbonsPK;
    void PosePK(int Id,double Arm,double Nod);
    float ItemHitTimer=0;
    float BrakeTimer=0,WindTimer=0,ContactTimer=0,CameraJolt=0;
    UTexture* Probe=nullptr;
    bool Lod[8]={};
    FRotator ViewRotationPK=FRotator::ZeroRotator;
    int Sector=-1;
    bool Bot=false,GodMode=false,LookBack=false,WasIdle=true;
    void Garage(bool KeepRoom=false);
    void FreeDrivePK();
    void BuildYardPK();
    void YardViewPK(float Dt);
    void HubActionPK();
    void BeginRace(bool Restart=false);
    void Advance();
    void Finish();
    void Keys(float Dt);
    void DevKeys(int Step,bool Accept);
    void Events();
    void UpdateAudio(float Dt);
    void Tune(int Step);
    USoundWave* Sound(const FString& Name);
    void Journal(const FString& What,bool Snapshot=false);
    void Scene(bool Racing);
    void Geometry();
    void View(float Dt);
    void TokensView();
    void ShowPilot(int Id);
    void VehicleFX(int Id);
    void UpdateVehicleFX(int Id,const FVector& Ground,const FRotator& SurfaceDir,bool Visible);
    void Lighting();
    void PrepareLights(bool Racing);
    void SwapPreview();
    UMaterialInstanceDynamic* Mat(const FString& Kind,UTexture2D* Texture=nullptr,float Brightness=1,bool Flash=false);
    UProceduralMeshComponent* Piece();
    TSharedPtr<FPKModel> ReadModel(const FString& Key);
    UProceduralMeshComponent* Model(const FString& Key,const FString& Kind=TEXT("Shell"),UProceduralMeshComponent* Reuse=nullptr);
};

UCLASS()
class APKDisplay : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
private:
    float K=1,OX=0,OY=0;
    int ViewerPK=0;
    UTexture2D* FacesPK[2]={};
    void StationPK(APKDriver& D,float X,float Y);
    void LoadingPK(APKDriver& D);
    void Rect(float X,float Y,float W,float H,FLinearColor Color);
    void Bar(float X,float Y,float X2,float Y2,float W,FLinearColor Color);
    void Disk(float X,float Y,float R,FLinearColor Color);
    void Label(const FString& S,float X,float Y,float H,FLinearColor Color,float Align=0,bool Shadow=true,float Width=0,bool Title=false);
    void Photo(UTexture2D* T,float X,float Y,float W);
    void Route(APKDriver& D,float X,float Y,float W,float H,bool Live);
    void OptionsPK(APKDriver& D);
    void Workshop(APKDriver& D);
    void HubPK(APKDriver& D);
    void ReactionsPK(APKDriver& D);
    void Dashboard(APKDriver& D);
    void Results(APKDriver& D);
    void Overlay(APKDriver& D);
};
