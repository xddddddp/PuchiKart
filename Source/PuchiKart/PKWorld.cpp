#include "PKGame.h"

#include "ProceduralMeshComponent.h"
#include "CollisionShape.h"
#include "Components/PlanarReflectionComponent.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/Scene.h"
#include "Engine/World.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureCube.h"
#include "ImageUtils.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Serialization/MemoryReader.h"
#include "Misc/Paths.h"
#include "Math/RandomStream.h"

struct FPKSkinWeight {
    float Pos[3],Normal[3];
    uint8 Joint[4],Weight[4];
};
static_assert(sizeof(FPKSkinWeight)==32,"Wrong PKD1 vertex size");
struct FPKClipMatrix {
    float Value[12];
    FVector Apply(const float* V,bool Point) const {
        const auto Dot=[&](const float* Row){
            return Row[0]*V[0]+Row[1]*V[1]+Row[2]*V[2]+(Point?Row[3]:0.f);
        };
        return FVector(Dot(Value),Dot(Value+4),Dot(Value+8));
    }
};
static_assert(sizeof(FPKClipMatrix)==48,"Wrong PKD1 transform size");
struct FPKBlast {
    UProceduralMeshComponent* Core=nullptr;
    UProceduralMeshComponent* Wave=nullptr;
    FVector Center=FVector::ZeroVector;
    FRotator Rotation=FRotator::ZeroRotator;
    double Time=-10.;
};
// Components are owned by Stage. This cache is replaced on each map change.
struct FPKStreetFX {
    struct FLayer {
        USpotLightComponent* Headlamp=nullptr;
        UProceduralMeshComponent* Rain[2]={};
        TArray<UProceduralMeshComponent*> ExtraPosts;
        UPointLightComponent* ExtraLight=nullptr;
        bool Active=false;
    };
    FLayer Views[pk::Drivers];
    bool Wet=false,Ready=false;
    int MapId=0,NextBlast=0;
    double ResultSeconds=0.;
    int PoseFrame[pk::Drivers]={};
    int SparkLevel[pk::Drivers]={};
    UProceduralMeshComponent* Feet[pk::Drivers]={};
    UMaterialInstanceDynamic* SparkPaint[4]={};
    FPKBlast Blasts[pk::Drivers];
};

struct FPKPart {
    int32 Texture=-1;
    uint32 Flags=0;
    FProcMeshSection Mesh;
};
struct FPKModel {
    TArray<UTexture2D*> Images;
    TArray<FPKPart> Parts;
    // PKR1: two weights per driver vertex. The PKM and material sections stay shared.
    TArray<uint8> Rig;
    FVector Shoulder=FVector::ZeroVector,Neck=FVector::ZeroVector;
    bool TriedRig=false;
    bool TriedDance=false;
    TArray<FPKSkinWeight> Standing;
    TArray<FPKClipMatrix> Clip;
    int32 Bones=0,Frames=0,Fps=0;
};

namespace {
constexpr double Surface=.12;
constexpr double Ride=.16;
constexpr double RaceScale=.69;
double EasePK(double Value) {
    const double T=FMath::Clamp(Value,0.,1.);
    return T*T*(3.-2.*T);
}
struct FCameraPassPK {
    double Start,End,SideA,SideB,Z0,Z1,LookAhead,LookHeight;
};
// Distances are measured along the guide. Each establishing shot has its own
// cut, so a skipped frame never interpolates through the landscape.
FCameraPassPK EstablishPK(int MapId,double Intro) {
    static constexpr FCameraPassPK Shots[6][2]={
        {{181,214,-2.8,-1.45,2.73,1.35,23,.9},{1008,1053,3.4,1.8,1.19,2.73,26,.8}},
        {{2011,2055,-2.1,-1.,2.8,1.2,22,1.},{2244,2290,2.6,1.2,1.32,2.78,28,.81}},
        {{1623,1660,-1.7,-.8,2.8,1.4,23,.95},{4610,4662,1.72,.82,1.1,2.65,25,.81}},
        {{1084,1122,-2.65,-1.35,1.29,2.72,27,.87},{1588,1655,12.90,4.75,14.8,7.5,19,.81}},
        {{310,352,-2.6,-1.3,2.65,1.3,25,.91},{905,936,2.5,1.3,1.2,2.65,24,.85}},
        {{90,133,-1.8,-.6,2.4,1.6,23,.91},{275,314,1.8,.9,1.2,2.5,24,.85}}
    };
    return Shots[FMath::Clamp(MapId,0,5)][Intro>3.50?0:1];
}
double PassTimePK(double Intro) {
    return FMath::Clamp(((Intro>3.5?6.:3.5)-Intro)/2.50,0.,1.);
}
double EnvelopePK(double Remaining,double Duration) {
    return FMath::Sin(UE_PI*FMath::Clamp(Remaining/Duration,0.,1.));
}
struct FDiskVertexPK { float V[8]; uint8 C[4]; };
static_assert(sizeof(FDiskVertexPK)==36,"Invalid PKM layout");
void QuadPK(FProcMeshSection& Section,FVector A,FVector B,FVector C,FVector D,
            FColor Tint,float V0=0,float V1=1,uint8 Fade=255) {
    const int32 Start=Section.ProcVertexBuffer.Num();
    const FVector Normal=FVector::CrossProduct(B-A,D-A).GetSafeNormal();
    const FVector Ps[]={A,B,C,D};
    for(int32 i=0;i<4;i++) {
        FProcMeshVertex V;
        V.Position=Ps[i];V.Normal=Normal;V.Color=Tint;
        if(i>=2)V.Color.A=Fade;
        V.UV0=FVector2D(i==0||i==3?0:1,i<2?V0:V1);
        V.Tangent=FProcMeshTangent((B-A).GetSafeNormal(),false);
        Section.SectionLocalBox+=Ps[i];Section.ProcVertexBuffer.Add(V);
    }
    for(int32 i:{0,2,1,0,3,2})Section.ProcIndexBuffer.Add(Start+i);
}
void CollisionPK(UProceduralMeshComponent* Part) {
    Part->SetCollisionObjectType(ECC_WorldStatic);
    Part->SetCollisionResponseToAllChannels(ECR_Ignore);
    Part->SetCollisionResponseToChannel(ECC_Camera,ECR_Block);
    Part->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
    Part->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
}
void PierPK(FProcMeshSection& Section,const pk::Race& Race,double S) {
    const auto A=Race.Sample(S);
    // Keep the cap and a safety margin clear of any nonlocal deck. The
    // sampling margin includes 3 m for half the separation of these probes.
    for(double U=0.;U<Race.length;U+=6.) {
        if(FMath::Abs(U-S)<=25.)continue;
        const auto B=Race.Sample(U);
        if(B.z<A.z-146.||B.z>A.z+10.)continue;
        if(FMath::Square(B.x-A.x)+FMath::Square(B.y-A.y)<FMath::Square(B.halfWidth+9.))return;
    }
    const FVector Origin=PK::Position(A,Surface);
    const auto Bearing=FRotator(0.,FMath::RadiansToDegrees(A.yaw),0.);
    const FVector X=Bearing.Vector(),Y=Bearing.RotateVector(FVector::RightVector);
    auto Band=[&](double From,double To,double Width,double Depth,FColor Bright,FColor Shade) {
        const FVector Top=Origin-FVector(0.,0.,From*100.),Bottom=Origin-FVector(0.,0.,To*100.);
        const FVector U=X*(Depth*50.),V=Y*(Width*50.);
        for(int Side:{-1,1}) {
            const FVector A1=U*Side+V,A2=U*Side-V,B1=V*Side-U,B2=V*Side+U;
            QuadPK(Section,Top+A1,Top+A2,Bottom+A2,Bottom+A1,Shade);
            QuadPK(Section,Top+B1,Top+B2,Bottom+B2,Bottom+B1,Bright);
        }
        if(From==1.)QuadPK(Section,Bottom+U+V,Bottom+U-V,Bottom-U-V,Bottom-U+V,Shade);
    };
    Band(1.,3.,8.5,3.8,FColor(65,67,74),FColor(34,38,45));
    Band(3.,140.,4.,3.,FColor(43,48,57),FColor(23,29,39));
}
void RidgesPK(FProcMeshSection& S) {
    // Fixed scenery, unlike the star dome. Layered facets give parallax on
    // the return bridge. The farthest crest is still well inside the sky.
    const FVector Center(-853.,-311.,780.);
    constexpr int Segments=192;
    for(int Layer=0;Layer<2;++Layer) {
        const double Radius=Layer?1550.:1150.;
        auto Point=[&](int J,double Height) {
            const double A=(J%Segments)*2.*UE_PI/Segments;
            const double Crest=.06+.045*FMath::Sin(A*6.)+.028*FMath::Cos(A*17.)+
                .019*FMath::Sin(A*23.)+.010*FMath::Sin(A*62.)+.003*FMath::Sin(A*83.);
            const double Ridge=Layer?Crest:Crest-.07+.034*FMath::Cos(A*17.)+.041*FMath::Sin(A*7.);
            const double R=Radius-140.*(1.-Height);
            const double Z=FMath::Lerp(-295.,Ridge*Radius,Height);
            return (Center+FVector(R*FMath::Cos(A),R*FMath::Sin(A),Z))*100.;
        };
        for(int J=0;J<Segments;++J) {
            const int Luma=J%5;
            const FColor Near(uint8(18+Luma),uint8(29+Luma),uint8(48+Luma));
            const FColor Far(uint8(38+Luma),uint8(54+Luma),uint8(83+Luma));
            QuadPK(S,Point(J,1.),Point(J+1,1.),Point(J+1,0.),Point(J,0.),Layer?Far:Near);
        }
    }
    // A muted valley floor and a chain of amber pin lights below the bridge.
    auto V=[&](double X,double Y,double Z){return (Center+FVector(X,Y,Z))*100.;};
    QuadPK(S,V(-1100,-1100,-290),V(-1100,1100,-290),V(1100,1100,-290),V(1100,-1100,-290),FColor(9,14,22));
    for(int J=-55;J<=55;++J) {
        const double Y=J*17.;
        const double X=213.+64.*FMath::Sin(Y*.011)+19.*FMath::Cos(Y*.021);
        QuadPK(S,V(X-1,Y-2,-286),V(X+1,Y-2,-286),V(X+1,Y+2,-286),V(X-1,Y+2,-286),FColor(255,131,46));
    }
}
void RingPK(FProcMeshSection& S,double Radius,double Height,double Width,FColor Color,int Count=20) {
    auto V=[&](int I,double R) {
        const double A=I*2.*UE_PI/Count;
        return FVector(R*FMath::Cos(A),R*FMath::Sin(A),Height);
    };
    for(int j=0;j<Count;++j) {
        QuadPK(S,V(j,Radius),V(j+1,Radius),V(j+1,Radius+Width),V(j,Radius+Width),Color,0,1,0);
    }
}
FColor ShotTintPK(pk::Item Type) {
    switch(Type){
    case pk::Item::Varita:return FColor(157,39,255,224);
    case pk::Item::Pina:return FColor(255,113,16,210);
    case pk::Item::Gorro:return FColor(255,25,40,220);
    default:return FColor(35,255,99,206);
    }
}
double PKWrap(double A,double Len) {return A-Len*FMath::FloorToDouble(A/Len);}
}

UTexture2D* APKDriver::Icon(const FString& Id) {
    if(auto* Found=Icons.Find(Id))return Found->Get();
    TArray<uint8> Bytes;
    UTexture2D* T=nullptr;
    if(FFileHelper::LoadFileToArray(Bytes,*PK::DataPath(TEXT("Models/Icons/")+Id+TEXT(".png"))))
        T=FImageUtils::ImportBufferAsTexture2D(TArrayView64<const uint8>(Bytes.GetData(),Bytes.Num()));
    Icons.Add(Id,T);
    return T;
}

TSharedPtr<FPKModel> APKDriver::ReadModel(const FString& Key) {
    if(auto* Old=Models.Find(Key))return *Old;
    const FString File=PK::DataPath(TEXT("Models/")+Key+TEXT(".pkm"));
    TArray<uint8> Raw;
    if (!FFileHelper::LoadFileToArray(Raw,*File)||Raw.Num()<12) {
        UE_LOG(LogPuchi,Error,TEXT("Missing %s"),*File);
        return {};
    }
    FMemoryReader In(Raw);
    auto Pack=MakeShared<FPKModel>();
    uint32 Magic=0,N=0;
    In<<Magic<<N;
    if(Magic!=0x314d4b50||N>1024)return {};
    for(uint32 i=0;i<N;++i) {
        uint32 B=0;In<<B;
        if(!B||B>32*1024*1024||In.Tell()+B>Raw.Num())return {};
        auto* T=FImageUtils::ImportBufferAsTexture2D(TArrayView64<const uint8>(Raw.GetData()+In.Tell(),B));
        if(T)Pins.Add(T);
        Pack->Images.Add(T);
        In.Seek(In.Tell()+B);
    }
    In<<N;if(N>8192)return {};
    for(uint32 i=0;i<N;++i) {
        FPKPart& Part=Pack->Parts.AddDefaulted_GetRef();
        uint32 NV=0,NI=0;
        In<<Part.Texture<<Part.Flags<<NV<<NI;
        if(In.IsError()||!NV||!NI||NI%3||In.Tell()+NV*36LL+NI*4LL>Raw.Num())return {};
        auto& S=Part.Mesh;S.ProcVertexBuffer.SetNum(NV);
        for (FProcMeshVertex& V:S.ProcVertexBuffer) {
            FDiskVertexPK D;In.Serialize(&D,36);
            V.Position=FVector(D.V[0],D.V[1],D.V[2])*100.;
            V.Normal=FVector(D.V[3],D.V[4],D.V[5]);
            V.UV0=FVector2D(D.V[6],D.V[7]);
            V.Color=FLinearColor::FromSRGBColor(FColor(D.C[0],D.C[1],D.C[2],D.C[3])).ToFColor(false);
            V.Tangent=FProcMeshTangent(FVector::CrossProduct(FMath::Abs(V.Normal.Z)<.85?FVector::UpVector:FVector::RightVector,V.Normal).GetSafeNormal(),false);
            S.SectionLocalBox+=V.Position;
        }
        S.ProcIndexBuffer.SetNumUninitialized(NI);
        In.Serialize(S.ProcIndexBuffer.GetData(),NI*4LL);
        for(uint32 Index:S.ProcIndexBuffer)if(Index>=NV)return {};
    }
    if(In.IsError()||In.Tell()!=Raw.Num())return {};
    Models.Add(Key,Pack);return Pack;
}

UMaterialInstanceDynamic* APKDriver::Mat(const FString& Kind,UTexture2D* Texture,float Brightness,bool Flash) {
    const FString Key=FString::Printf(TEXT("%s_%u_%.2f_%d"),*Kind,Texture?Texture->GetUniqueID():0u,Brightness,Flash?1:0);
    if(auto* Old=Mats.Find(Key))return *Old;
    const auto Path=FString::Printf(TEXT("/Game/PKGenerated/M_%s.M_%s"),*Kind,*Kind);
    auto* Base=LoadObject<UMaterialInterface>(nullptr,*Path);
    if(!Base) {
        // Scene preflights all eight materials. A subsequently unloaded asset
        // must still leave a diagnostic rather than silently drawing as gray.
        UE_LOG(LogPuchi,Error,TEXT("PK_SHADER_MISSING %s"),*Path);
        Failure=TEXT("Falta un material de la pista. Ejecuta Preparar_y_jugar.cmd.");
        Base=UMaterial::GetDefaultMaterial(MD_Surface);
    }
    auto* M=UMaterialInstanceDynamic::Create(Base,Stage.Get());
    if(Texture)M->SetTextureParameterValue(TEXT("Albedo"),Texture);
    if(Probe&&(Kind==TEXT("Shell")||Kind==TEXT("Road")))M->SetTextureParameterValue(TEXT("NightProbe"),Probe);
    M->SetScalarParameterValue(TEXT("PKV4Energy"),Brightness);
    if(Flash)M->SetScalarParameterValue(TEXT("Flash"),1.f);
    if(Kind==TEXT("Shell")||Kind==TEXT("Road")) {
        const bool Wet=StreetFX&&StreetFX->Wet;
        M->SetScalarParameterValue(TEXT("ProbeScale"),Kind==TEXT("Road")?(Wet?.43f:.27f):.14f);
        if(Kind==TEXT("Road")) {
            M->SetScalarParameterValue(TEXT("RoughFloor"),Wet?.062f:.128f);
            M->SetScalarParameterValue(TEXT("RoughSpread"),Wet?.24f:.35f);
        }
    }
    Pins.Add(M);Mats.Add(Key,M);
    return M;
}

UProceduralMeshComponent* APKDriver::Piece() {
    auto* P=NewObject<UProceduralMeshComponent>(Stage.Get());
    P->SetupAttachment(Stage->GetRootComponent());
    P->SetMobility(EComponentMobility::Movable);
    P->SetCastShadow(false);P->bUseAsyncCooking=true;
    P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    P->SetCanEverAffectNavigation(false);
    P->RegisterComponent();
    return P;
}
UProceduralMeshComponent* APKDriver::Model(const FString& Key,const FString& Kind,UProceduralMeshComponent* Reuse) {
    auto Pack=ReadModel(Key);
    auto* Node=Reuse?Reuse:Piece();
    if(Reuse)Reuse->ClearAllMeshSections();
    if(!Pack){Failure=TEXT("Modelo inválido o ausente: ")+Key;return Node;}
    const bool WorldModel=Kind==TEXT("Track");
    for (int i=0;i<Pack->Parts.Num();++i) {
        auto& Part=Pack->Parts[i];
        auto* P=WorldModel&&i?Piece():Node;
        if(WorldModel) {
            CollisionPK(P);
            Part.Mesh.bEnableCollision=true;
            P->SetCullDistance(55000.f);
        }
        const int Slot=WorldModel?0:i;
        P->SetProcMeshSection(Slot,Part.Mesh);
        FString Mode=Kind;
        if(Kind!=TEXT("Sky") && (Part.Flags&2u)) Mode=TEXT("Glow");
        if((Part.Flags&1u)&&Kind!=TEXT("Glow")&&Kind!=TEXT("Sky"))Mode=TEXT("Cutout");
        auto* Tex=Pack->Images.IsValidIndex(Part.Texture)?Pack->Images[Part.Texture]:nullptr;
        P->SetMaterial(Slot,Mat(Mode,Tex,Kind==TEXT("Sky")?.93f:1.f));
    }
    if(WorldModel)Models.Remove(Key);
    return Node;
}
void APKDriver::Scene(bool Racing) {
    if(Stage) Stage->Destroy();
    StreetFX=MakeShared<FPKStreetFX>();
    Models.Reset();Mats.Reset();Pins.Reset();Outline.Reset();
    Bodies.Reset();Heads.Reset();Tokens.Reset();Missiles.Reset();MissileType.Reset();
    Blobs.Reset();Trails.Reset();Sparks.Reset();WetMirror=nullptr;
    CastProps.Reset();CastType.Reset();Impacts.Reset();Confirms.Reset();
    ShotGlows.Reset();Portals.Reset();Links.Reset();LampSides.Reset();
    LampsPK.Reset();SpeedLinesPK.Reset();ShotRibbonsPK.Reset();
    for(int i=0;i<16;++i){Paint[i].Reset();BrightPaint[i].Reset();}
    Lights.Reset();Ceilings.Reset();Posts.Reset();Halos.Reset();LampS.Reset();
    Sky=nullptr;Probe=nullptr;
    Stage=GetWorld()->SpawnActor<AActor>();
    auto* Root=NewObject<USceneComponent>(Stage.Get());
    Stage->SetRootComponent(Root);Root->RegisterComponent();
    const int Id=Racing?(Cup?Round:Map):0;
    StreetFX->MapId=Id;
    StreetFX->Wet=Racing&&(Id==2||Id==5);
    for(const TCHAR* Kind:{TEXT("Shell"),TEXT("Road"),TEXT("Track"),TEXT("Sky"),
                          TEXT("Glow"),TEXT("Cutout"),TEXT("Shadow"),TEXT("Haze")}) {
        const auto Path=FString::Printf(TEXT("/Game/PKGenerated/M_%s.M_%s"),Kind,Kind);
        auto* Base=LoadObject<UMaterialInterface>(nullptr,*Path);
        const FString K(Kind);
        const auto Expected=K==TEXT("Haze")?BLEND_Additive:K==TEXT("Shadow")?BLEND_Translucent:
                            K==TEXT("Cutout")?BLEND_Masked:BLEND_Opaque;
        // Check the live graph, not a file timestamp. An old editor project
        // may have materials with identical paths and compatible blend modes.
        TArray<FMaterialParameterInfo> Scalars;
        TArray<FGuid> Guids;
        if(Base)Base->GetAllScalarParameterInfo(Scalars,Guids);
        const bool Current=Scalars.ContainsByPredicate([](const FMaterialParameterInfo& Info){
            return Info.Name==FName(TEXT("PKV4Energy"));
        });
        if(!Base||!Current||Base->GetBlendMode()!=Expected) {
            Failure=FString::Printf(TEXT("Material V4 inválido M_%s. Ejecuta Preparar_y_jugar.cmd"),Kind);
            UE_LOG(LogPuchi,Error,TEXT("PK_SHADER_CHECK_FAILED %s loaded=%d v4=%d. Check Saved/PKMaterials.json"),
                *Path,int(Base!=nullptr),int(Current));
            return;
        }
        Pins.Add(Base);
    }
    FString ProbePath=FString::Printf(TEXT("/Game/PKGenerated/Probes/%s.%s"),PK::Maps[Id].Id,PK::Maps[Id].Id);
    Probe=LoadObject<UTextureCube>(nullptr,*ProbePath);
    if(!Probe) {
        Failure=TEXT("No se encontró la sonda de la pista. Ejecuta Preparar_y_jugar.cmd.");
        UE_LOG(LogPuchi,Error,TEXT("PK_PROBE_MISSING %s"),*ProbePath);
        return;
    }
    Pins.Add(Probe);
    StreetFX->Ready=true;
    UE_LOG(LogPuchi,Log,TEXT("PK_WORLD_V4 map=%s shaders=8 probe=%s rain=%d slot=%d"),
        PK::Maps[Id].Id,*ProbePath,int(StreetFX->Wet),LocalSlot);
    if(!Racing) {
        Model(TEXT("Garage"),TEXT("Track"));
        SwapPreview();
    } else {
        Model(PK::Maps[Id].Id,TEXT("Track"));
        Sky=Model(PK::Maps[Id].Sky,TEXT("Sky"));
        if(FString(PK::Maps[Id].Sky)==TEXT("Night")) {
            // Night.pkm is a hemisphere ending ten degrees below the
            // horizon. Fill the lower opening behind bridges and hills with
            // the shader's sky gradient, outside the original textured dome.
            FProcMeshSection Lower;
            auto Rim=[](int Index,double R,double Z) {
                const double A=Index*UE_PI/48.;
                return FVector(R*FMath::Cos(A),R*FMath::Sin(A),Z);
            };
            for(int j=0;j<96;++j) {
                QuadPK(Lower,Rim(j,104.,3.),Rim(j+1,104.,3.),Rim(j+1,104.,-102.),Rim(j,104.,-102.),FColor::Black);
                QuadPK(Lower,Rim(j,104.,-102.),Rim(j+1,104.,-102.),Rim(j+1,.01,-102.),Rim(j,.01,-102.),FColor::Black);
            }
            const int Section=Sky->GetNumSections();
            Sky->SetProcMeshSection(Section,Lower);
            Sky->SetMaterial(Section,Mat(TEXT("Sky"),nullptr,.93f));
        }
        Sky->SetWorldScale3D(FVector(480000./100.));
        TArray<FString> Lines;
        FFileHelper::LoadFileToStringArray(Lines,*PK::DataPath(FString(TEXT("Tracks/"))+PK::Maps[Id].Id+TEXT("_ceiling.csv")));
        for(const auto& Line:Lines) {
            FString A,B;
            if(Line.Split(TEXT(","),&A,&B))Ceilings.Add(FVector2D(FCString::Atod(*A),FCString::Atod(*B)));
        }
        Geometry();
        // Preload the mesh once. Each simultaneous explosion reuses a pool slot.
        ReadModel(TEXT("Explosion"));
        for(int i=0;i<8;++i) {
            Bodies.Add(Piece());Heads.Add(Piece());Lod[i]=false;
            ShowPilot(i);
            VehicleFX(i);
        }
        for(const auto& P:Race.pickups) {
            if(P.kind==pk::PickupKind::Pad) {
                auto* Pad=Piece();FProcMeshSection S;
                for(int j=-1;j<=1;++j)for(int Side:{-1,1}) {
                    const double X=j*135.;
                    QuadPK(S,{X-68,Side*172.,0},{X-8,Side*172.,0},{X+64,0,0},{X+4,0,0},FColor(18,227,255));
                }
                Pad->SetProcMeshSection(0,S);Pad->SetMaterial(0,Mat(TEXT("Glow"),nullptr,2.7f));
                Tokens.Add(Pad);
            } else {
                auto* T=Model(P.kind==pk::PickupKind::Box?TEXT("Box"):TEXT("Coin"),TEXT("Glow"));
                T->SetWorldScale3D(FVector(P.kind==pk::PickupKind::Box?1.95:1.25));Tokens.Add(T);
            }
            Tokens.Last()->SetCullDistance(14500.f);
            Tokens.Last()->SetVisibility(false);
        }
    }
    PrepareLights(Racing);
    Lighting();
    CameraCut=true;
}
void APKDriver::SwapPreview() {
    if(!StreetFX||!StreetFX->Ready)return;
    if(Bodies.IsEmpty()){ Bodies.Add(Piece());Heads.Add(Piece());VehicleFX(0); }
    Grid[0]=Pilot;Cars[0]=Vehicle;Lod[0]=false;
    ShowPilot(0);
}
void APKDriver::ShowPilot(int Id) {
    const auto& V=PK::Vehicles[Cars[Id]];
    const FString Postfix=Lod[Id]?TEXT("_Low"):TEXT("");
    const bool Racing=Page!=EPKPage::Garage;
    auto BuildPart=[&](int Index,UProceduralMeshComponent* Node,const FString& Key) {
        Model(Key,TEXT("Shell"),Node);
        if(!Racing)return;
        Paint[Index].Reset();BrightPaint[Index].Reset();
        auto Pack=ReadModel(Key);
        if(!Pack)return;
        for(int i=0;i<Pack->Parts.Num();++i) {
            const auto& Part=Pack->Parts[i];
            auto* Tex=Pack->Images.IsValidIndex(Part.Texture)?Pack->Images[Part.Texture]:nullptr;
            Paint[Index].Add(Cast<UMaterialInstanceDynamic>(Node->GetMaterial(i)));
            const TCHAR* Mode=(Part.Flags&1u)?TEXT("Cutout"):TEXT("Shell");
            BrightPaint[Index].Add(Mat(Mode,Tex,1.35f,true));
        }
    };
    BuildPart(Id,Bodies[Id],FString(V.Id)+Postfix);
    BuildPart(Id+8,Heads[Id],FString(PK::Pilots[Grid[Id]].Id)+Postfix);
    ArmPK[Id]=NodPK[Id]=0.;
    StreetFX->PoseFrame[Id]=-1;
    if(Racing) {
        const FString Key=FString(PK::Pilots[Grid[Id]].Id)+Postfix;
        auto Pack=ReadModel(Key);
        if(Pack&&!Pack->TriedRig) {
            Pack->TriedRig=true;
            int32 Count=0;
            for(const auto& Section:Pack->Parts)Count+=Section.Mesh.ProcVertexBuffer.Num();
            TArray<uint8> Bytes;
            if(FFileHelper::LoadFileToArray(Bytes,*PK::DataPath(TEXT("Models/")+Key+TEXT(".pkr")))&&
               Bytes.Num()==32+Count*2) {
                FMemoryReader In(Bytes);
                uint32 Magic=0,N=0;
                In<<Magic<<N;
                float Pivot[6]={};
                for(float& X:Pivot)In<<X;
                if(!In.IsError()&&Magic==0x31524b50&&N==uint32(Count)) {
                    Pack->Shoulder=FVector(Pivot[0],Pivot[1],Pivot[2])*100.;
                    Pack->Neck=FVector(Pivot[3],Pivot[4],Pivot[5])*100.;
                    Pack->Rig.Append(Bytes.GetData()+32,Count*2);
                }
            }
            if(Pack->Rig.IsEmpty())UE_LOG(LogPuchi,Warning,TEXT("Missing or stale gesture weights for %s"),*Key);
        }
    }
    Bright[Id]=false;
    Bodies[Id]->SetRelativeScale3D(FVector(Racing?RaceScale:1.));
    Heads[Id]->AttachToComponent(Bodies[Id],FAttachmentTransformRules::KeepRelativeTransform);
    Heads[Id]->SetRelativeLocationAndRotation(FVector(V.SeatX*100.,0,V.SeatZ*100.),FRotator(V.Stats.bike?-11.:0,0,0));
}

void APKDriver::PosePK(int Id,double Arm,double Nod) {
    // Quantization avoids uploading the unchanged mesh on every idle frame.
    // Always start with the original bind pose, never with the last animation.
    Arm=FMath::RoundToInt(FMath::Clamp(Arm,0.,1.)*16.)/16.;
    Nod=FMath::RoundToInt(FMath::Clamp(Nod,0.,1.)*16.)/16.;
    if(ArmPK[Id]==Arm&&NodPK[Id]==Nod)return;
    ArmPK[Id]=Arm;NodPK[Id]=Nod;
    auto Pack=ReadModel(FString(PK::Pilots[Grid[Id]].Id)+(Lod[Id]?TEXT("_Low"):TEXT("")));
    if(!Pack||Pack->Rig.IsEmpty())return;
    const FQuat Raise=FQuat(FVector::ForwardVector,-.69*Arm)*FQuat(FVector::RightVector,-1.90*Arm);
    const FQuat Bow(FVector::RightVector,.49*Nod);
    int32 Offset=0;
    TArray<FVector> V,N;
    TArray<FProcMeshTangent> Tangents;
    for(int32 j=0;j<Pack->Parts.Num();++j) {
        const auto& Buffer=Pack->Parts[j].Mesh.ProcVertexBuffer;
        V.Reset(Buffer.Num());N.Reset(Buffer.Num());Tangents.Reset(Buffer.Num());
        for(const FProcMeshVertex& Base:Buffer) {
            const double A=Pack->Rig[Offset++]/255.,B=Pack->Rig[Offset++]/255.;
            auto Pos=Base.Position,Normal=Base.Normal;
            auto Apply=[&](const FQuat& Q,const FVector& Pivot,double Amount) {
                const FVector Delta=Base.Position-Pivot;
                Pos+=(Q.RotateVector(Delta)-Delta)*Amount;
                Normal+=(Q.RotateVector(Base.Normal)-Base.Normal)*Amount;
            };
            if(Arm>0.&&A>0.)Apply(Raise,Pack->Shoulder,A);
            if(Nod>0.&&B>0.)Apply(Bow,Pack->Neck,B);
            Normal=Normal.GetSafeNormal();
            V.Add(Pos);N.Add(Normal);
            Tangents.Emplace(FVector::CrossProduct(FMath::Abs(Normal.Z)<.85?FVector::UpVector:FVector::RightVector,Normal).GetSafeNormal(),false);
        }
        // Leave UV and color buffers intact. These pilot sections have no collision.
        Heads[Id]->UpdateMeshSection(j,V,N,TArray<FVector2D>(),TArray<FColor>(),Tangents);
    }
}

void APKDriver::DancePK(int Id,double T) {
    const auto& Driver=Race.cars[Id];
    const FString Key=FString(PK::Pilots[Grid[Id]].Id)+(Lod[Id]?TEXT("_Low"):TEXT(""));
    const auto Pack=ReadModel(Key);
    if(!Pack)return;
    if(!Pack->TriedDance) {
        Pack->TriedDance=true;
        int32 Count=0;
        for(const auto& Part:Pack->Parts)Count+=Part.Mesh.ProcVertexBuffer.Num();
        TArray<uint8> Bytes;
        if(FFileHelper::LoadFileToArray(Bytes,*PK::DataPath(TEXT("Models/")+Key+TEXT(".pkd")))&&Bytes.Num()>=20) {
            FMemoryReader Read(Bytes);
            uint32 Magic=0,N=0,Bones=0,Frames=0,Fps=0;
            Read<<Magic<<N<<Bones<<Frames<<Fps;
            if(!Read.IsError()&&Magic==0x31444b50&&N==uint32(Count)&&Bones>0&&Bones<=32&&
               Frames>=21&&Frames<=2048&&Fps>=1&&Fps<=120&&Bytes.Num()==20+32LL*N+48LL*Frames*Bones) {
                Pack->Standing.SetNumUninitialized(Count);
                Pack->Clip.SetNumUninitialized(Frames*Bones);
                Read.Serialize(Pack->Standing.GetData(),Count*32LL);
                Read.Serialize(Pack->Clip.GetData(),Frames*Bones*48LL);
                bool Valid=!Read.IsError();
                for(const auto& V:Pack->Standing) {
                    int Total=0;
                    for(int k=0;k<4;k++) {
                        Total+=V.Weight[k];
                        if(V.Weight[k]&&V.Joint[k]>=Bones)Valid=false;
                    }
                    if(Total!=255)Valid=false;
                }
                for(const auto& M:Pack->Clip)for(float X:M.Value)if(!FMath::IsFinite(X))Valid=false;
                if(Valid) {
                    Pack->Bones=int32(Bones);Pack->Frames=int32(Frames);Pack->Fps=int32(Fps);
                }
            }
        }
        if(!Pack->Frames) {
            Failure=TEXT("Falta la animación de llegada de ")+Key;
            UE_LOG(LogPuchi,Error,TEXT("PK_DANCE_INVALID %s"),*Key);
        }
    }
    if(!Pack->Frames)return;
    // PKD1: frame 0 is neutral. Last 18 frames carry the hit and recovery.
    // Quantize the upload rate, including the offscreen/LOD path, not the game tick.
    const int32 HitStart=Pack->Frames-18;
    const double Age=FMath::Max(0.,T-.20);
    const double Remaining=Driver.runOver-StreetFX->ResultSeconds;
    const bool Hit=Remaining>0.;
    const double Strike=FMath::Clamp(1.-Remaining/pk::RunOverDuration,0.,1.);
    const int32 TickRate=Lod[Id]||Low?12:Pack->Fps;
    const int32 Code=Hit?100000+FMath::FloorToInt(Strike*pk::RunOverDuration*TickRate):
        FMath::FloorToInt(T*TickRate);
    if(StreetFX->PoseFrame[Id]==Code)return;
    StreetFX->PoseFrame[Id]=Code;
    double Frame=Hit?HitStart+17.*Strike:1.+FMath::Fmod(Age*Pack->Fps,double(HitStart-1));
    if(!Hit&&T<.20)Frame=EasePK(T/.20);
    const int32 First=FMath::FloorToInt(Frame);
    const int32 Next=Hit?FMath::Min(First+1,Pack->Frames-1):(First+1>=HitStart?1:First+1);
    const float Weight=float(Frame-First);
    FPKClipMatrix BonesNow[32];
    for(int32 b=0;b<Pack->Bones;b++) {
        const auto& A=Pack->Clip[First*Pack->Bones+b];
        const auto& B=Pack->Clip[Next*Pack->Bones+b];
        for(int j=0;j<12;j++)BonesNow[b].Value[j]=FMath::Lerp(A.Value[j],B.Value[j],Weight);
    }
    int32 Offset=0;
    TArray<FVector> Positions,Normals;
    TArray<FProcMeshTangent> Tangents;
    for(int32 j=0;j<Pack->Parts.Num();++j) {
        const int32 Count=Pack->Parts[j].Mesh.ProcVertexBuffer.Num();
        Positions.Reset(Count);Normals.Reset(Count);Tangents.Reset(Count);
        for(int32 n=0;n<Count;++n) {
            const auto& V=Pack->Standing[Offset++];
            FVector Pos=FVector::ZeroVector,Normal=FVector::ZeroVector;
            for(int k=0;k<4;++k)if(V.Weight[k]) {
                const auto& M=BonesNow[V.Joint[k]];
                const double W=V.Weight[k]/255.;
                Pos+=M.Apply(V.Pos,true)*W;
                Normal+=M.Apply(V.Normal,false)*W;
            }
            Normal=Normal.GetSafeNormal();
            Positions.Add(Pos*100.);Normals.Add(Normal);
            Tangents.Emplace(FVector::CrossProduct(FMath::Abs(Normal.Z)<.85?FVector::UpVector:FVector::RightVector,Normal).GetSafeNormal(),false);
        }
        Heads[Id]->UpdateMeshSection(j,Positions,Normals,TArray<FVector2D>(),TArray<FColor>(),Tangents);
    }
}

void APKDriver::VehicleFX(int Id) {
    auto* Shade=Piece();
    auto* Trail=Piece();
    Blobs.Add(Shade);Trails.Add(Trail);
    FProcMeshSection Blob,Flare;
    for(int j=0;j<20;++j) {
        auto Edge=[](int I,double R) {
            const double A=I*2.*UE_PI/20.;
            return FVector(148.*R*FMath::Cos(A),84.*R*FMath::Sin(A),-.95);
        };
        QuadPK(Blob,Edge(j,.01),Edge(j+1,.01),Edge(j+1,.54),Edge(j,.54),FColor(0,0,0,206),0,1,161);
        QuadPK(Blob,Edge(j,.54),Edge(j+1,.54),Edge(j+1,1.),Edge(j,1.),FColor(0,0,0,161),0,1,0);
    }
    Shade->SetProcMeshSection(0,Blob);Shade->SetMaterial(0,Mat(TEXT("Shadow")));
    if(Page==EPKPage::Garage) Shade->AttachToComponent(Bodies[Id],FAttachmentTransformRules::KeepRelativeTransform);
    for(int S:{-1,1}) {
        const double Y=48.*S;
        QuadPK(Flare,{0,Y-12,5},{0,Y+12,5},{-162,Y+19,7},{-162,Y-19,7},FColor(21,211,255,228),0,1,0);
        QuadPK(Flare,{0,Y,1},{0,Y,18},{-136,Y,6},{-136,Y,2},FColor(193,254,255,247),0,1,0);
    }
    Trail->SetProcMeshSection(0,Flare);Trail->SetMaterial(0,Mat(TEXT("Haze"),nullptr,3.1f));
    Trail->AttachToComponent(Bodies[Id],FAttachmentTransformRules::KeepRelativeTransform);
    Trail->SetRelativeLocation(FVector(-105,0,6));
    Trail->SetVisibility(false);
    if(Page==EPKPage::Garage)return;
    auto* Feet=Piece();
    Feet->SetProcMeshSection(0,Blob);Feet->SetMaterial(0,Mat(TEXT("Shadow")));
    Feet->SetVisibility(false);StreetFX->Feet[Id]=Feet;
    // Warm streaks follow the rear tires. Reserve the long blue plume for actual boost.
    FProcMeshSection Streaks;
    for(int Side:{-1,1})for(int j=0;j<5;++j) {
        const double Y=Side*(49.+j*4.);
        const FVector A(-j*21.,Y,4.+4.*(j%3));
        const FVector B=A+FVector(-31.-j*8.,Side*(4.+j*2.),7.+(j%2)*11.);
        const FVector R(0,2.4,1.3);
        QuadPK(Streaks,A-R,A+R,B+R*.25,B-R*.25,FColor(255,255,255,j%2?211:240),0,1,0);
    }
    auto* Scrape=Piece();
    Scrape->SetProcMeshSection(0,Streaks);
    if(!StreetFX->SparkPaint[0]) {
        const FLinearColor Colors[]={{1.f,.54f,.12f},{.035f,.72f,1.f},{1.f,.27f,.025f},{.88f,.11f,1.f}};
        for(int n=0;n<4;++n) {
            // Independent material instances: changing one pilot's drift
            // stage must not recolor another player's trail or rain.
            auto* PaintPK=Mat(TEXT("Haze"),nullptr,2.71f+.04f*n);
            PaintPK->SetVectorParameterValue(TEXT("Tint"),Colors[n]);
            StreetFX->SparkPaint[n]=PaintPK;
        }
    }
    Scrape->SetMaterial(0,StreetFX->SparkPaint[0]);
    Scrape->AttachToComponent(Bodies[Id],FAttachmentTransformRules::KeepRelativeTransform);
    Scrape->SetRelativeLocation(FVector(-98.,0.,2.));
    Scrape->SetVisibility(false);Sparks.Add(Scrape);
    // Create all short-lived interaction effects once. No frame-by-frame recooking.
    auto FX=[&](FProcMeshSection& Mesh,float Energy) {
        auto* P=Piece();P->SetProcMeshSection(0,Mesh);
        P->SetMaterial(0,Mat(TEXT("Haze"),nullptr,Energy));
        P->SetVisibility(false);return P;
    };
    // Emissive lenses on all models. Only a local player's vehicle casts a
    // dynamic light, to keep the starting grid affordable.
    static const FVector Bulbs[]={
        {129,37,57},{126,37,46},{136,36,33},{86,0,79},{125,26,45}
    };
    FProcMeshSection Headlights,Speed;
    for(int Side:{-1,1}) {
        const FVector Lens=Bulbs[Cars[Id]]*FVector(1.,Side,1.);
        if(Side==1||Lens.Y!=0.) {
            auto Rim=[&](double Angle,double Radius) {
                return Lens+FVector(0.,Radius*FMath::Cos(Angle),Radius*.73*FMath::Sin(Angle));
            };
            for(int j=0;j<12;++j) {
                const double A=j*UE_PI/6.,B=(j+1)*UE_PI/6.;
                QuadPK(Headlights,Rim(A,.02),Rim(B,.02),Rim(B,9.),Rim(A,9.),FColor(255,243,208),0,1,234);
                QuadPK(Headlights,Rim(A,9.),Rim(B,9.),Rim(B,21.),Rim(A,21.),FColor(255,214,152,120),0,1,0);
            }
        }
        for(int j=0;j<5;++j) {
            const FVector Lead(-70.+j*13.,Side*(65.+6.*j),17.+j*9.);
            const FVector Tail=Lead+FVector(-122.-29.*(j%3),Side*(20.+j*1.8),6.);
            const FVector W(0,1.6,1.5);
            QuadPK(Speed,Lead-W,Lead+W,Tail+W*.12,Tail-W*.12,
                   j%2?FColor(255,203,131,123):FColor(121,226,255,132),0,1,0);
        }
    }
    LampsPK.Add(FX(Headlights,2.6f));
    SpeedLinesPK.Add(FX(Speed,1.9f));
    for(auto* P:{LampsPK.Last(),SpeedLinesPK.Last()})
        P->AttachToComponent(Bodies[Id],FAttachmentTransformRules::KeepRelativeTransform);
    FProcMeshSection Burst,Pulse,Portal,Beam;
    for(int j=0;j<15;++j) {
        const double A=j*2.*UE_PI/15.;
        const FVector D(FMath::Cos(A),FMath::Sin(A),.15+.16*(j%4));
        const FVector R(-D.Y,D.X,0.);
        QuadPK(Burst,D*42.-R*5.,D*42.+R*5.,D*(90.+(j%4)*19.)+R,D*(90.+(j%4)*19.)-R,
               j%2?FColor(255,63,8,244):FColor(255,210,111,243),0,1,0);
    }
    RingPK(Burst,50.,-12.,38.,FColor(255,82,20,201));
    RingPK(Pulse,69.,4.,17.,FColor(48,255,208,228));
    RingPK(Pulse,52.,26.,8.,FColor(255,235,153,212));
    for(int j=0;j<3;++j)RingPK(Portal,87.+j*9.,j*62.,21.,FColor(142,39,255,225));
    for(int j=0;j<18;++j) {
        const double A=j*UE_PI/9.;
        const FVector P(103.*FMath::Cos(A),103.*FMath::Sin(A),0.);
        const FVector R(-6.*FMath::Sin(A),6.*FMath::Cos(A),0.);
        QuadPK(Portal,P-R,P+R,P+FVector(0,0,155.+30.*(j%3))+R,P+FVector(0,0,155.+30.*(j%3))-R,
               FColor(131,40,255,197),0,1,0);
    }
    for(int k:{-1,1}) {
        auto Arc=[k](int j) {
            const double T=j/24.,A=5.*UE_PI*T;
            const double Radius=37.*k*FMath::Sin(UE_PI*T);
            return FVector(100.*T,Radius*FMath::Cos(A),94.*FMath::Sin(UE_PI*T)+Radius*FMath::Sin(A));
        };
        for(int j=0;j<24;++j) {
            const auto A=Arc(j),B=Arc(j+1);
            for(const FVector& D:{FVector(0,5,0),FVector(0,0,5)})
                QuadPK(Beam,A-D,A+D,B+D,B-D,k>0?FColor(151,36,255,169):FColor(238,129,255,158),0,1,153);
        }
    }
    Impacts.Add(FX(Burst,3.f));Confirms.Add(FX(Pulse,2.5f));
    Portals.Add(FX(Portal,3.8f));Links.Add(FX(Beam,3.6f));
    auto* Prop=Piece();Prop->SetVisibility(false);CastProps.Add(Prop);CastType.Add(-1);
}
void APKDriver::UpdateVehicleFX(int Id,const FVector& Ground,const FRotator& SurfaceDir,bool Visible) {
    const auto& C=Race.cars[Id];
    const bool Link=Visible&&!Race.done&&C.swap>0&&C.partner>=0&&C.partner<pk::Drivers&&
                    (Id<C.partner||!Bodies[C.partner]->IsVisible());
    auto Toggle=[](UProceduralMeshComponent* P,bool On){if(P->IsVisible()!=On)P->SetVisibility(On);};
    Toggle(Blobs[Id],Visible);
    const bool NearPlayer=Id==LocalSlot||StreetFX->Views[Id].Active;
    Toggle(LampsPK[Id],Visible&&!C.dismounted&&(!Low||NearPlayer||Race.countdown>0));
    const bool Rush=Visible&&!C.finished&&C.speed>10.&&(C.driftBlend>.08||C.boost>0.)&&(!Low||NearPlayer);
    Toggle(SpeedLinesPK[Id],Rush);
    if(Rush) {
        const double Amount=FMath::Max(C.driftBlend,C.boost>0.?1.:0.);
        SpeedLinesPK[Id]->SetRelativeScale3D(FVector(.18+Amount*(1.+.18*FMath::Cos(Clock*32.+Id)),
            (C.build.bike?.61:1.)*(1.+Amount*.15),.6+.4*Amount));
    }
    Toggle(Impacts[Id],Visible&&!Race.done&&C.impact>0);
    Toggle(Confirms[Id],Visible&&!Race.done&&C.confirm>0);
    Toggle(Portals[Id],Visible&&!Race.done&&C.swap>0);
    Toggle(Links[Id],Link);
    Toggle(StreetFX->Feet[Id],Visible&&C.dismounted);
    // The thrown hats and pineapple already move in Race.shots. Show them only once.
    const bool Hand=C.thrown!=pk::Item::None&&C.thrown!=pk::Item::Gorra&&
                    C.thrown!=pk::Item::Gorro&&C.thrown!=pk::Item::Pina;
    Toggle(CastProps[Id],Visible&&!Race.done&&C.cast>0&&Hand);
    if(!Visible)return;
    const double Phase=FMath::Max(C.invincible,C.shield);
    const bool Flash=!Race.done&&Phase>0&&FMath::Fmod(Phase,.36)>.18;
    if(Flash!=Bright[Id]) {
        Bright[Id]=Flash;
        for(int Index:{Id,Id+8}){
            auto* Part=Index==Id?Bodies[Id]:Heads[Id];
            const auto& Set=Flash?BrightPaint[Index]:Paint[Index];
            for(int j=0;j<Set.Num();++j)Part->SetMaterial(j,Set[j]);
        }
    }
    const double Scale=RaceScale*(1.-(Race.done?0.:.88*EnvelopePK(C.swap,.70)));
    Bodies[Id]->SetRelativeScale3D(FVector(Scale));
    const double GroundScale=Scale*(1.-FMath::Clamp(C.hop*.78,0.,.2));
    Blobs[Id]->SetWorldScale3D(FVector(GroundScale,GroundScale*(C.build.bike?.72:1.),1.));
    Blobs[Id]->SetWorldLocationAndRotation(Ground,SurfaceDir);
    auto FX=[&](UProceduralMeshComponent* P,double Radius,double Z,double Spin) {
        auto Dir=SurfaceDir;Dir.Yaw+=Spin;
        P->SetWorldLocationAndRotation(Ground+FVector(0,0,Z),Dir);
        P->SetWorldScale3D(FVector(RaceScale*Radius));
    };
    if(C.impact>0) {
        const double Burst=EnvelopePK(C.impact,.40);
        // Position the sparks at the shared bumper edge of each contact.
        if(C.contactSide!=0.) {
            FX(Impacts[Id],.22+.72*Burst,26.+27.*Burst,C.impact*315.);
            Impacts[Id]->AddWorldOffset(SurfaceDir.RotateVector(FVector(0.,C.contactSide*C.build.width*47.,0.)));
        } else FX(Impacts[Id],.36+1.17*Burst,50.,C.impact*270.);
    }
    if(C.confirm>0)FX(Confirms[Id],.72+.73*EnvelopePK(C.confirm,.55),12.+69.*(.55-C.confirm),0.);
    if(C.swap>0)FX(Portals[Id],.75+.57*EnvelopePK(C.swap,.70),5.,C.swap*420.);
    if(Link) {
        const auto& Target=Race.cars[C.partner];
        const FVector Origin=Ground+FVector(0,0,75);
        const FVector Delta=PK::Position(Race.Sample(Target.distance,Target.lateral),Surface+.77)-Origin;
        auto Dir=Delta.Rotation();Dir.Roll+=17.*FMath::Sin(C.swap*21.);
        Links[Id]->SetWorldLocationAndRotation(Origin,Dir);
        Links[Id]->SetWorldScale3D(FVector(Delta.Size()/100.,1.,1.));
    }
    if(CastProps[Id]->IsVisible()) {
        auto* Prop=CastProps[Id];
        if(CastType[Id]!=int(C.thrown)){
            CastType[Id]=int(C.thrown);
            Model(PK::Items[CastType[Id]],TEXT("Glow"),Prop);
        }
        const bool Sweep=C.thrown==pk::Item::Escoba;
        const double T=FMath::Clamp(1.-C.cast/.40,0.,1.),Lift=EnvelopePK(C.cast,.40);
        const double A=UE_PI*(.93-1.76*T);
        const FVector V=Sweep?FVector(129.*FMath::Cos(A),129.*FMath::Sin(A),78.+28.*Lift):
            FVector(-43.+165.*T,67.+32.*Lift,92.+69.*Lift);
        auto Dir=SurfaceDir;Dir.Yaw+=Sweep?FMath::RadiansToDegrees(A):T*135.;
        Dir.Pitch+=Sweep?78.:-25.+52.*Lift;
        Prop->SetWorldLocationAndRotation(Ground+SurfaceDir.RotateVector(V*RaceScale),Dir);
        Prop->SetWorldScale3D(FVector((Sweep?1.65:1.21)*(.36+.64*Lift)));
    }
}
void APKDriver::WorldEventsPK() {
    if(!StreetFX||!StreetFX->Ready||!Stage||Race.length<=0.)return;
    for(const auto& Event:Race.events) {
        if(Event.cue!=pk::Cue::Explosion||Event.item!=pk::Item::Pina)continue;
        auto& B=StreetFX->Blasts[StreetFX->NextBlast];
        StreetFX->NextBlast=(StreetFX->NextBlast+1)%pk::Drivers;
        if(!B.Core) {
            B.Core=Model(TEXT("Explosion"),TEXT("Glow"));
            B.Wave=Piece();
            FProcMeshSection Mesh;
            RingPK(Mesh,93.,0.,7.,FColor(255,96,20,171),32);
            RingPK(Mesh,87.,0.,3.,FColor(255,217,111,182),32);
            for(int k=0;k<17;++k) {
                const double A=UE_PI*2.*k/17.;
                const FVector Start(FMath::Cos(A)*17.,FMath::Sin(A)*17.,8.);
                const FVector End=Start*(2.+k%4)+FVector(0,0,8.+4.*(k%5));
                const FVector W(2.*FMath::Sin(A),-2.*FMath::Cos(A),0.);
                QuadPK(Mesh,Start-W,Start+W,End+W*.12,End-W*.12,FColor(255,182,82,232),0,1,0);
            }
            B.Wave->SetProcMeshSection(0,Mesh);
            B.Wave->SetMaterial(0,Mat(TEXT("Haze"),nullptr,2.2f));
        }
        const auto Ground=Race.Sample(Event.distance,Event.lateral);
        B.Time=Race.time;B.Center=PK::Position(Ground,Surface+.08);B.Rotation=PK::Facing(Ground);
        B.Wave->SetWorldLocationAndRotation(B.Center,B.Rotation);
        B.Core->SetVisibility(true);B.Wave->SetVisibility(true);
    }
}

void APKDriver::Geometry() {
    const auto Start=Race.Sample(0);
    if((Cup?Round:Map)==3) {
        FProcMeshSection Backdrop;
        RidgesPK(Backdrop);
        auto* Ridges=Piece();
        Ridges->SetProcMeshSection(0,Backdrop);
        Ridges->SetMaterial(0,Mat(TEXT("Glow"),nullptr,.36f));
        // Do not inherit the 420 m per-road-block cutoff.
        Ridges->SetCullDistance(0.f);
    }
    // An optional short, flat reflection zone. The low-end path uses the baked probe only.
    const auto* Clip=IConsoleManager::Get().FindConsoleVariable(TEXT("r.AllowGlobalClipPlane"));
    if(Clip&&Clip->GetInt()!=0&&FParse::Param(FCommandLine::Get(),TEXT("PKPlanar"))) {
        WetMirror=NewObject<UPlanarReflectionComponent>(Stage.Get());
        WetMirror->SetupAttachment(Stage->GetRootComponent());
        WetMirror->ScreenPercentage=25;
        WetMirror->DistanceFromPlaneFadeoutStart=6.f;
        WetMirror->DistanceFromPlaneFadeoutEnd=36.f;
        WetMirror->SetRelativeLocationAndRotation(PK::Position(Start,Surface),PK::Facing(Start));
        WetMirror->SetRelativeScale3D(FVector(3.,1.5,1.));
        WetMirror->RegisterComponent();
    }
    auto* Banner=Model(TEXT("Start"),TEXT("Glow"));
    Banner->SetWorldLocationAndRotation(PK::Position(Start,Surface),PK::Facing(Start));
    Banner->SetWorldScale3D(FVector(1.,(2.*Start.halfWidth+1.)/6.616,1.36));
    Banner->SetCullDistance(22500);
    const int Count=FMath::CeilToInt(Race.length/1.65);
    const double Span=Race.length/Count;
    const bool City=(Cup?Round:Map)==0;
    const bool Viaduct=(Cup?Round:Map)==3;
    double NextPier=1500.;
    for(int Block=0;Block<Count;Block+=70) {
        FProcMeshSection Road,Edge,Line,Supports;
        for(int i=Block;i<FMath::Min(Count,Block+70);++i) {
            const auto A=Race.Sample(i*Span),B=Race.Sample((i+1)*Span);
            const auto L=PK::Position(A,Surface),R=PK::Position(B,Surface);
            const FVector RA=PK::Facing(A).RotateVector(FVector::RightVector)*100.;
            const FVector RB=PK::Facing(B).RotateVector(FVector::RightVector)*100.;
            if(Viaduct&&NextPier<3060.&&i*Span>=NextPier) {
                PierPK(Supports,Race,NextPier);
                NextPier+=40.;
            }
            if(Viaduct&&i*Span>=1500.&&i*Span<=3060.&&i%4==0) {
                // Amber retroreflectors identify the actual turn direction.
                // Batch them with the existing line/edge sections on this block.
                const auto Before=Race.Sample(i*Span-7.),After=Race.Sample(i*Span+7.);
                const double Bend=FMath::Sin(After.yaw-Before.yaw);
                const FVector Forward=PK::Facing(A).Vector(),Right=RA*.01;
                const FVector Up(0.,0.,1.);
                for(int Side:{-1,1}) {
                    const bool Arrow=FMath::Abs(Bend)>.092&&Side*Bend<0.;
                    if(!Arrow&&i%12!=0)continue;
                    const FVector Pole=L+RA*(Side*(A.halfWidth+.10));
                    const FVector W=Forward*5.;
                    QuadPK(Edge,Pole-W,Pole+W,Pole+W+Up*131.,Pole-W+Up*131.,FColor(41,46,53));
                    const FVector Face=(Right*.54+Forward*(Side*.84)).GetSafeNormal();
                    const FVector Mid=Pole+Up*(Arrow?145.:111.);
                    if(Arrow) {
                        const FVector H=Face*54.,V=Up*55.;
                        QuadPK(Edge,Mid-H-V,Mid+H-V,Mid+H+V,Mid-H+V,FColor(12,17,23));
                        const FVector Center=Mid-(Forward*.84-Right*(Side*.54))*2.;
                        const FVector To=Face*(Bend>0.?1.:-1.);
                        for(int Half:{-1,1}) {
                            const FVector Tip=Center+To*33.,Tail=Center-To*8.+Up*(Half*41.);
                            QuadPK(Line,Tip,Tip-To*27.,Tail-To*27.,Tail,FColor(255,161,35));
                        }
                    } else {
                        const FVector M=Mid-Right*(Side*5.)-Forward*5.;
                        QuadPK(Line,M-Face*9.,M+Face*9.,M+Face*9.+Up*27.,M-Face*9.+Up*27.,
                               Side>0?FColor(245,81,33):FColor(224,235,246));
                    }
                }
            }
            float S0=float(i*Span*.16),S1=float((i+1)*Span*.16);
            QuadPK(Road,L+RA*A.halfWidth,L-RA*A.halfWidth,R-RB*B.halfWidth,R+RB*B.halfWidth,
                StreetFX->Wet?FColor(24,29,37):FColor(31,35,43),S0,S1);
            const bool Fast=City&&i*Span>=946.&&i*Span<=1024.;
            if(Fast&&i*Span>=956.&&i%3!=0) {
                const FVector Lane0=L+RA*(A.halfWidth*.40)+FVector(0,0,3);
                const FVector Lane1=R+RB*(B.halfWidth*.40)+FVector(0,0,3);
                QuadPK(Line,Lane0,Lane1,Lane1+RB*.1,Lane0+RA*.1,FColor(246,160,48));
            }
            if(Fast&&i*Span>=960.&&i%4==1) {
                const FVector Mark=L+RA*(A.halfWidth*.68)+FVector(0,0,3);
                const FVector Face=PK::Facing(A).Vector();
                for(int Side:{1,-1}) {
                    const FVector Tail=Mark+RA*(Side*.91)-Face*45.;
                    QuadPK(Line,Tail,Tail+Face*23.,Mark+Face*34.,Mark+Face*11.,FColor(176,121,45));
                }
            }
            for (int Side:{1,-1}) {
                auto P=L+RA*(Side*A.halfWidth),Q=R+RB*(Side*B.halfWidth);
                const FVector Up(0,0,2),Top(0,0,52);
                if(Side==1&&Fast) {
                    const FVector U=L+RA*(A.halfWidth*1.02),V=R+RB*(B.halfWidth*1.02),High(0,0,255);
                    QuadPK(Edge,U,V,V+High,U+High,FColor(36,38,41));
                    const FVector StripeA=U-RA*.02,StripeB=V-RB*.02;
                    QuadPK(Line,StripeA+FVector(0,0,142),StripeB+FVector(0,0,142),StripeB+FVector(0,0,146),StripeA+FVector(0,0,146),FColor(165,92,23));
                }
                QuadPK(Edge,P,Q,Q+Top,P+Top,(i/3)%2?FColor(18,20,27):FColor(46,46,45));
                QuadPK(Edge,P,Q,Q-FVector(0,0,175),P-FVector(0,0,175),FColor(13,14,18));
                QuadPK(Line,P+Up,P-RA*(Side*.18)+Up,Q-RB*(Side*.18)+Up,Q+Up,
                    (i/3)%2?FColor(32,42,48):FColor(102,100,91));
                P-=RA*(Side*.016);Q-=RB*(Side*.016);
                if(i%4==0)QuadPK(Line,P+Top,Q+Top,Q+Top-FVector(0,0,9),P+Top-FVector(0,0,9),
                                Side>0?FColor(207,91,25):FColor(54,108,166));
            }
            if(i%6==1||i%6==2)QuadPK(Line,L+RA*.056+FVector(0,0,1),L-RA*.056+FVector(0,0,1),
                R-RB*.056+FVector(0,0,1),R+RB*.056+FVector(0,0,1),FColor(65,67,70));
            if(i==0)for(int y=0;y<2;++y)for(int x=0;x<22;++x) {
                auto P=L+RA*(A.halfWidth*(1.-x/11.))+FVector(0,0,3)+PK::Facing(A).Vector()*(60.*y);
                auto Q=P-RA*(A.halfWidth/11.);
                FVector Offset=PK::Facing(A).Vector()*60.;
                QuadPK(Line,P,Q,Q+Offset,P+Offset,((x+y)%2)?FColor(235,235,250):FColor(8,9,18));
            }
        }
        auto* Strip=Piece();Strip->SetCullDistance(42000);
        CollisionPK(Strip);
        Road.bEnableCollision=true;Edge.bEnableCollision=true;
        Strip->SetProcMeshSection(0,Road);Strip->SetMaterial(0,Mat(TEXT("Road")));
        Strip->SetProcMeshSection(1,Edge);Strip->SetMaterial(1,Mat(TEXT("Shell")));
        Strip->SetProcMeshSection(2,Line);Strip->SetMaterial(2,Mat(TEXT("Glow"),nullptr,.86f));
        if(!Supports.ProcIndexBuffer.IsEmpty()) {
            Supports.bEnableCollision=false;
            Strip->SetProcMeshSection(3,Supports);Strip->SetMaterial(3,Mat(TEXT("Shell")));
        }
    }
    FBox2D Box(ForceInit);
    for(int i=0;i<200;i++) {
        auto P=Race.Sample(i*Race.length/200.);
        Outline.Add(FVector2D(P.x,P.y));Box+=Outline.Last();
    }
    MapCenterPK=Box.GetCenter();MapSizePK=FMath::Max(1.,Box.GetSize().GetMax());
    for(auto& P:Outline)P=(P-MapCenterPK)/MapSizePK;
}
void APKDriver::PrepareLights(bool Racing) {
    auto* Moon=NewObject<UDirectionalLightComponent>(Stage.Get());
    Moon->SetupAttachment(Stage->GetRootComponent());
    Moon->SetMobility(EComponentMobility::Movable);Moon->SetCastShadows(false);
    Moon->SetIntensity(Racing?1.21f:2.7f);
    Moon->SetLightColor(FLinearColor(.54f,.69f,1.f));Moon->SetWorldRotation(FRotator(-53.,54.,0.));Moon->RegisterComponent();
    for(int i=0;i<4;++i) {
        auto* L=NewObject<UPointLightComponent>(Stage.Get());
        L->SetupAttachment(Stage->GetRootComponent()); L->SetMobility(EComponentMobility::Movable);
        L->SetCastShadows(false);L->SetAttenuationRadius(Racing?1390.f:750.f);
        // Explicit units avoid project-default changes between editor and cook.
        L->SetIntensityUnits(ELightUnits::Candelas);
        L->SetIntensity(Racing?133.f:37.f);
        L->SetLightColor(i%2?FLinearColor(.30f,.75f,1.f):FLinearColor(1.f,.65f,.35f));
        L->SetWorldLocation(FVector(i<2?210:-210,i%2?180:-180,260));
        L->RegisterComponent();Lights.Add(L);
    }
    if(!Racing)return;
    auto* Fog=NewObject<UExponentialHeightFogComponent>(Stage.Get());
    Fog->SetupAttachment(Stage->GetRootComponent());
    Fog->SetMobility(EComponentMobility::Movable);
    Fog->SetRelativeLocation(PK::Position(Race.Sample(0),3.));
    Fog->RegisterComponent();
    const bool Mist=StreetFX->MapId==5;
    Fog->SetFogDensity(Mist?.063f:StreetFX->Wet?.045f:.022f);
    Fog->SetFogHeightFalloff(.015f);
    Fog->SetFogMaxOpacity(Mist?.65f:StreetFX->Wet?.52f:.35f);
    Fog->SetStartDistance(Mist?1100.f:StreetFX->Wet?1800.f:3000.f);
    Fog->SetFogInscatteringColor(Mist?FLinearColor(.061f,.096f,.131f):FLinearColor(.033f,.055f,.091f));
    // Only a short stretch of lamps needs real geometry and gradients at one time.
    for(double M=0;M<Race.length-12.;M+=33.)LampS.Add(M);
    for(int i=0;i<14;++i) {
        auto* P=Model(TEXT("Farola"),TEXT("Glow"));
        Posts.Add(P);LampSides.Add(0);
        FProcMeshSection Beam;
        // Compact luminous bulbs. The pool of light is real shading from the
        // point light. In particular, no overlapping translucent cones.
        const FVector Center(110.,0.,310.);
        for(int j=0;j<12;++j) {
            auto V=[&](int K,double Radius){
                const double A=K*UE_PI/6.;
                return Center+FVector(0.,Radius*FMath::Cos(A),Radius*FMath::Sin(A));
            };
            QuadPK(Beam,V(j,.05),V(j+1,.05),V(j+1,38.),V(j,38.),FColor(255,255,255,141),0,1,0);
        }
        auto* H=Piece();H->SetProcMeshSection(0,Beam);H->SetMaterial(0,Mat(TEXT("Haze")));
        H->AttachToComponent(P,FAttachmentTransformRules::KeepRelativeTransform);Halos.Add(H);
    }
}
void APKDriver::Lighting() {
    for(int i=0;i<Lights.Num();++i)Lights[i]->SetVisibility(!Low||i<2);
    for(int i=0;i<Posts.Num();++i) {
        Posts[i]->SetVisibility(!Low||i<8);
        Halos[i]->SetVisibility(!Low&&i<7);
    }
    for(auto& Pair:Mats)if(Pair.Key.StartsWith(TEXT("Road"))||Pair.Key.StartsWith(TEXT("Shell")))
        Pair.Value->SetScalarParameterValue(TEXT("ProbeScale"),Pair.Key.StartsWith(TEXT("Road"))?
            (StreetFX&&StreetFX->Wet?.43f:.27f):.14f);
}
void APKDriver::TokensView() {
    const auto Pass=EstablishPK(Cup?Round:Map,IntroLeft);
    const double S=IntroLeft>1.f?FMath::Lerp(Pass.Start,Pass.End,PassTimePK(IntroLeft)):Race.cars[LocalSlot].distance;
    for(auto& B:StreetFX->Blasts)if(B.Core) {
        const double T=(Race.time+StreetFX->ResultSeconds-B.Time)/.44;
        if(T>=1.||T<0.) {
            B.Core->SetVisibility(false);B.Wave->SetVisibility(false);
            continue;
        }
        const double Radius=pk::PineappleRadius*EasePK((T+.15)/.92);
        B.Wave->SetWorldScale3D(FVector(Radius,Radius,.95+.66*FMath::Sin(UE_PI*T)));
        const double Scale=(.46+1.44*EasePK(T/.38))*(1.-EasePK((T-.48)/.52));
        B.Core->SetWorldScale3D(FVector(Scale));
        B.Core->SetWorldLocationAndRotation(B.Center+FVector(0.,0.,54.+T*71.),B.Rotation+FRotator(21.*T,145.*T,0.));
    }
    for(int i=0;i<Tokens.Num();++i) {
        const auto& T=Race.pickups[i];auto* P=Tokens[i];
        const double Ahead=PKWrap(T.distance-S,Race.length);
        bool Active=Ahead<(Low?88.:165.)||Ahead>Race.length-(LookBack?130.:21.);
        for(int Slot=0;Slot<pk::Drivers&&!Active;++Slot)if(Slot!=LocalSlot&&StreetFX->Views[Slot].Active) {
            const double Gap=PKWrap(T.distance-Race.cars[Slot].distance,Race.length);
            Active=Gap<(Low?88.:165.)||Gap>Race.length-130.;
        }
        Active=Active&&T.cooldown<=0;
        if(P->IsVisible()!=Active)P->SetVisibility(Active);
        if(!Active)continue;
        auto Pose=Race.Sample(T.distance,T.lateral);auto Dir=PK::Facing(Pose);
        const bool IsPad=T.kind==pk::PickupKind::Pad;
        const double Height=IsPad?.215:1.12+.095*FMath::Sin(Clock*3.f+i);
        if(!IsPad){Dir.Yaw+=Clock*72.+i*51.;Dir.Roll=T.kind==pk::PickupKind::Box?13.:0.;}
        P->SetWorldLocationAndRotation(PK::Position(Pose,Height),Dir);
    }
    const int LiveShots=Race.done?0:int(Race.shots.size());
    for(int i=0;i<LiveShots;++i) {
        const auto& Shot=Race.shots[i];int Id=int(Shot.item);
        if(!Missiles.IsValidIndex(i)){
            Missiles.Add(Piece());ShotGlows.Add(Piece());ShotRibbonsPK.Add(Piece());MissileType.Add(-1);
        }
        const bool Wand=Shot.item==pk::Item::Varita;
        if(MissileType[i]!=Id){
            MissileType[i]=Id;
            if(Wand) {
                // The wand stays in the driver's hand. Only the bolt travels the shot path.
                FProcMeshSection Bolt;
                for(int j=0;j<6;++j) {
                    const double A=j*UE_PI/3.;
                    const FVector Wing(0.,16.*FMath::Cos(A),16.*FMath::Sin(A));
                    QuadPK(Bolt,{34,0,0},Wing,{-95,0,0},-Wing,FColor(235,171,255,242),0,1,144);
                    const FVector Root=Wing*1.6;
                    QuadPK(Bolt,Root+FVector(5,0,0),Root-FVector(5,0,0),Root*1.9-FVector(2,0,0),
                           Root*1.9+FVector(2,0,0),FColor(167,55,255,211),0,1,0);
                }
                Missiles[i]->ClearAllMeshSections();Missiles[i]->SetProcMeshSection(0,Bolt);
                Missiles[i]->SetMaterial(0,Mat(TEXT("Haze"),nullptr,3.6f));
            } else Model(PK::Items[Id],TEXT("Glow"),Missiles[i]);
            FProcMeshSection Trace,Ribbon;
            const auto Tint=ShotTintPK(Shot.item);
            RingPK(Trace,53.,0.,13.,Tint);
            for(int k:{-1,1}) {
                const FVector Root(-51.,k*22.,6.);
                const FVector End(-318.,k*6.,-11.);
                for(const FVector& Offset:{FVector(0,7,0),FVector(0,0,7)})
                    QuadPK(Ribbon,Root-Offset,Root+Offset,End+Offset*.18,End-Offset*.18,Tint,0,1,0);
            }
            ShotGlows[i]->SetProcMeshSection(0,Trace);
            ShotGlows[i]->SetMaterial(0,Mat(TEXT("Haze"),nullptr,2.1f));
            ShotRibbonsPK[i]->SetProcMeshSection(0,Ribbon);
            ShotRibbonsPK[i]->SetMaterial(0,Mat(TEXT("Haze"),nullptr,2.8f));
        }
        auto Pose=Race.Sample(Shot.distance,Shot.lateral);auto Dir=PK::Facing(Pose);
        const bool Drop=Shot.item==pk::Item::Pina&&Shot.speed==0.;
        // Keep the real silhouette clear of the glow and in the chase camera.
        // During wind-up it rises over the driver's right shoulder.
        const double Lift=Wand?0.:1.-EasePK((Shot.age-.19)/(Drop?.22:.32));
        const double DrawUp=EasePK(Shot.age/.14);
        const double Height=(Wand?1.25:(Drop?.74:.93))+.055*FMath::Sin(Shot.age*16.)+Lift*(.83+.50*DrawUp);
        const FVector Origin=PK::Position(Pose,Height)+Dir.RotateVector(FVector(0.,Lift*49.*(1.-DrawUp),0.));
        ShotGlows[i]->SetWorldLocationAndRotation(PK::Position(Pose,Surface+.065),Dir);
        const double Glow=1.+.09*FMath::Sin(Shot.age*24.);
        ShotGlows[i]->SetWorldScale3D(FVector(Glow));
        ShotGlows[i]->SetVisibility(true);
        Dir.Yaw+=FMath::RadiansToDegrees(FMath::Atan2(Shot.lateralSpeed,Shot.speed));
        if(Shot.speed<0.)Dir.Pitch=-Dir.Pitch;
        ShotRibbonsPK[i]->SetVisibility(!Drop&&(Wand||Shot.age>=.20));
        ShotRibbonsPK[i]->SetWorldLocationAndRotation(Origin,Dir);
        ShotRibbonsPK[i]->SetWorldScale3D(FVector(.36+FMath::Min(1.,FMath::Abs(Shot.speed)/65.),1.,1.));
        if(Wand)Dir.Roll+=Shot.age*460.;
        else {Dir.Yaw+=Shot.age*(Drop?90.:335.);Dir.Roll+=14.*FMath::Sin(Shot.age*17.);}
        Missiles[i]->SetWorldScale3D(FVector(Wand?1.34:(Drop?1.48:1.77)));
        Missiles[i]->SetWorldLocationAndRotation(Origin,Dir);Missiles[i]->SetVisibility(true);
    }
    for(int i=LiveShots;i<Missiles.Num();++i){
        Missiles[i]->SetVisibility(false);ShotGlows[i]->SetVisibility(false);ShotRibbonsPK[i]->SetVisibility(false);
    }
    const int Total=LampS.Num();if(Total<1)return;
    const int Mid=FMath::RoundToInt(PKWrap(S,Race.length)/33.);
    for(int i=0;i<Posts.Num();++i) {
        if(Low&&i>=8)continue;
        const int Index=(Mid+(i%2?-(i+1)/2:i/2)+Total*2)%Total;
        const double Dist=LampS[Index];const int Side=Index%2?-1:1;
        const auto P=Race.Sample(Dist,Side*Race.Sample(Dist).halfWidth);
        auto Dir=PK::Facing(P);Dir.Yaw-=Side*90.;Dir.Pitch=0.;
        const auto V=PK::Position(P,Surface)-Dir.Vector()*70.;
        Posts[i]->SetWorldLocationAndRotation(V,Dir);
        const FLinearColor Hue=Side==1?FLinearColor(1,.48f,.16f):FLinearColor(.23f,.54f,1);
        if(LampSides[i]!=Side){
            auto* Halo=Mat(TEXT("Haze"),nullptr,Side==1?1.40f:1.42f);
            Halo->SetVectorParameterValue(TEXT("Tint"),Hue);
            Halos[i]->SetMaterial(0,Halo);LampSides[i]=Side;
        }
        if(Lights.IsValidIndex(i)) {
            Lights[i]->SetWorldLocation(V+Dir.Vector()*110.+FVector(0,0,316));
            Lights[i]->SetLightColor(Hue);
        }
    }
}
void APKDriver::WeatherPK(const FVector& Eye,const FRotator& Aim,double Cover,APKDriver& Viewer) {
    // This object owns Stage for both views. The secondary controller never
    // constructs a second world or borrows the primary player's camera.
    auto& Layer=StreetFX->Views[Viewer.LocalSlot];
    Layer.Active=true;
    const auto& Me=Race.cars[Viewer.LocalSlot];
    const auto Where=Race.Sample(Me.distance,Me.lateral);
    const bool Rainy=StreetFX->Wet;
    auto& PP=Viewer.Cam->GetCameraComponent()->PostProcessSettings;
    PP.bOverride_ScreenSpaceReflectionIntensity=true;
    PP.ScreenSpaceReflectionIntensity=Rainy?(Low?54.f:96.f):36.f;
    PP.bOverride_ScreenSpaceReflectionQuality=true;
    PP.ScreenSpaceReflectionQuality=Low?28.f:61.f;
    PP.bOverride_ScreenSpaceReflectionMaxRoughness=true;
    PP.ScreenSpaceReflectionMaxRoughness=Rainy?.52f:.36f;
    PP.bOverride_VignetteIntensity=true;PP.VignetteIntensity=.27f;
    PP.bOverride_BloomIntensity=true;PP.BloomIntensity=.36f;
    if(!Layer.Headlamp) {
        auto* L=NewObject<USpotLightComponent>(Stage.Get());
        L->SetupAttachment(Stage->GetRootComponent());L->SetMobility(EComponentMobility::Movable);
        L->SetCastShadows(false);L->SetAttenuationRadius(1770.f);
        L->SetInnerConeAngle(15.f);L->SetOuterConeAngle(32.f);
        L->SetIntensityUnits(ELightUnits::Candelas);
        L->SetLightColor(FLinearColor(1.f,.87f,.72f));L->SetIntensity(147.f);
        L->RegisterComponent();Layer.Headlamp=L;
    }
    auto Bearing=PK::Facing(Where);
    Bearing.Yaw+=FMath::RadiansToDegrees(Me.yaw+Me.hitSpin);
    const FVector Nose=PK::Position(Where,.62+Me.hop)+Bearing.Vector()*(Me.build.bike?68.:88.);
    Bearing.Pitch-=8.5;
    Layer.Headlamp->SetWorldLocationAndRotation(Nose,Bearing);
    Layer.Headlamp->SetVisibility(IntroLeft<=1.f&&!Me.dismounted);
    if(Rainy) {
        // Two repeating volumes. Each layer is a single draw section, not a
        // particle component per drop. Keep the world vertical on inclines.
        for(int Index=0;Index<2;++Index) {
            auto*& Rain=Layer.Rain[Index];
            if(!Rain) {
                FRandomStream Random(7019+Index*93+Viewer.LocalSlot*283);
                FProcMeshSection Drops;
                for(int j=0;j<(Index?167:120);++j) {
                    const double X=Random.FRandRange(126.f,1090.f);
                    const double Y=Random.FRandRange(-.88f,.88f)*X;
                    const double Z=Random.FRandRange(-300.f,300.f);
                    const double Length=Random.FRandRange(19.f,37.f);
                    const FVector W(0.,.14+.00029*X,0.);
                    for(int K=0;K<2;++K) {
                        const FVector A(X,Y,Z+600.*K),B=A+FVector(2.8,-1.3,Length);
                        QuadPK(Drops,A-W,A+W,B+W*.32,B-W*.32,FColor(143,181,226,90),0,1,0);
                    }
                }
                Rain=Piece();Rain->SetCullDistance(1850.f);
                Rain->SetProcMeshSection(0,Drops);Rain->SetMaterial(0,Mat(TEXT("Haze"),nullptr,.83f));
            }
            Rain->SetVisibility(Cover<(Index?.27:.65)&&(!Low||Index==0));
            if(Rain->IsVisible()) {
                const double Fall=FMath::Fmod(Clock*(Index?1310.:1070.),600.);
                Rain->SetWorldLocationAndRotation(Eye-FVector(0,0,Fall),FRotator(0.,Aim.Yaw,0.));
            }
        }
    }
    if(&Viewer==this||LampS.IsEmpty())return;
    // Reuse the primary lamps while the cars are together. For a remote part
    // of the circuit, fill in missing posts without duplicating shared ones.
    const int Total=LampS.Num();
    const int Mid=FMath::RoundToInt(PKWrap(Me.distance,Race.length)/33.);
    const int Home=FMath::RoundToInt(PKWrap(Race.cars[LocalSlot].distance,Race.length)/33.);
    if(!Layer.ExtraLight) {
        auto* L=NewObject<UPointLightComponent>(Stage.Get());
        L->SetupAttachment(Stage->GetRootComponent());L->SetMobility(EComponentMobility::Movable);
        L->SetCastShadows(false);L->SetAttenuationRadius(1390.f);L->SetIntensityUnits(ELightUnits::Candelas);
        L->SetIntensity(133.f);
        L->RegisterComponent();Layer.ExtraLight=L;
        for(int i=0;i<8;++i)Layer.ExtraPosts.Add(Model(TEXT("Farola"),TEXT("Glow")));
    }
    for(int i=0;i<Layer.ExtraPosts.Num();++i) {
        const int Index=(Mid+(i%2?-(i+1)/2:i/2)+Total*2)%Total;
        const int Gap=(Index-Home+Total*2+Total/2)%Total-Total/2;
        const int Reach=Low?4:7;
        const bool Need=IntroLeft<=1.f&&(Gap>=Reach||Gap< -Reach)&&(!Low||i<5);
        auto* Post=Layer.ExtraPosts[i];
        Post->SetVisibility(Need);
        if(i==0)Layer.ExtraLight->SetVisibility(IntroLeft<=1.f&&FMath::Abs(Gap)>2);
        if(!Need&&i!=0)continue;
        const double Distance=LampS[Index];const int Side=Index%2?-1:1;
        const auto P=Race.Sample(Distance,Side*Race.Sample(Distance).halfWidth);
        auto Dir=PK::Facing(P);Dir.Yaw-=Side*90.;Dir.Pitch=0.;
        const auto V=PK::Position(P,Surface)-Dir.Vector()*70.;
        Post->SetWorldLocationAndRotation(V,Dir);
        if(i==0) {
            Layer.ExtraLight->SetWorldLocation(V+Dir.Vector()*110.+FVector(0,0,316));
            Layer.ExtraLight->SetLightColor(Side==1?FLinearColor(1,.48f,.16f):FLinearColor(.23f,.54f,1));
        }
    }
}

void APKDriver::View(float Dt) {
    if(!StreetFX||!StreetFX->Ready||Bodies.IsEmpty()||!Cam)return;
    if(Page==EPKPage::Garage) {
        const float Azimuth=32.f+FMath::Sin(Clock*.40f)*22.f;
        Bodies[0]->SetWorldLocationAndRotation(FVector(0,0,6),FRotator(0,Azimuth,0));
        const FVector Eye(490.,-235.,187.);
        const auto R=(FVector(0,0,Vehicle==3?97:70)-Eye).Rotation();
        Cam->SetActorLocationAndRotation(Eye,FRotator(R.Pitch,R.Yaw-7.,0));
        Cam->GetCameraComponent()->SetFieldOfView(54.f);
        return;
    }
    if(LocalSlot<0||LocalSlot>=pk::Drivers||Race.length<=0.||Bodies.Num()!=pk::Drivers)return;
    if(Page==EPKPage::Results) {
        // The authoritative simulation is now frozen. Advance presentation
        // clocks only and discard the second camera's transient components.
        StreetFX->ResultSeconds+=Dt;
        for(int Slot=0;Slot<pk::Drivers;++Slot) {
            auto& Layer=StreetFX->Views[Slot];
            if(Slot==LocalSlot||!Layer.Active)continue;
            if(Layer.Headlamp)Layer.Headlamp->DestroyComponent();
            if(Layer.ExtraLight)Layer.ExtraLight->DestroyComponent();
            for(auto* Part:Layer.ExtraPosts)Part->DestroyComponent();
            for(auto* Part:Layer.Rain)if(Part)Part->DestroyComponent();
            Layer=FPKStreetFX::FLayer{};
        }
    }
    const auto& Me=Race.cars[LocalSlot];
    const auto P=Race.Sample(Me.distance,Me.lateral);
    const FVector Pos=PK::Position(P,Ride);
    const bool Scenic=IntroLeft>1.f;
    const int Other=Partner&&Partner->LocalSlot>=0&&Partner->LocalSlot<pk::Drivers?Partner->LocalSlot:LocalSlot;
    StreetFX->Views[Other].Active=true;
    const auto& Second=Race.cars[Other];
    const FVector OtherPos=PK::Position(Race.Sample(Second.distance,Second.lateral),Ride);
    for(int i=0;i<pk::Drivers;++i) {
        const auto& C=Race.cars[i];
        const double Running=1.-EasePK(C.finishAge/.27);
        auto Pose=Race.Sample(C.distance,C.lateral);auto Dir=PK::Facing(Pose);
        auto* Body=Bodies[i];
        const double D=FMath::Min(FVector::Distance(PK::Position(Pose),Pos),FVector::Distance(PK::Position(Pose),OtherPos));
        const bool Local=i==LocalSlot||i==Other;
        const bool Reduced=!Local&&D>(Low?1650.:(Lod[i]?3000.:3850.));
        const bool Visible=!Scenic&&(Local||D<(Low?10300.:19400.));
        if(Body->IsVisible()!=Visible)Body->SetVisibility(Visible,true);
        if(!Visible){UpdateVehicleFX(i,FVector::ZeroVector,Dir,false);continue;}
        if(Lod[i]!=Reduced){Lod[i]=Reduced;ShowPilot(i);}
        Trails[i]->SetVisibility(!Race.done&&!C.finished&&C.boost>0);
        if(C.boost>0)Trails[i]->SetRelativeScale3D(FVector(1.2+.18*FMath::Cos(Clock*36.),.93,1.));
        Sparks[i]->SetVisibility(!Race.done&&!C.finished&&C.drifting&&C.hop<.03);
        if(C.drifting) {
            const int Charge=FMath::Clamp(FMath::FloorToInt(C.driftCharge),0,3);
            if(StreetFX->SparkLevel[i]!=Charge) {
                Sparks[i]->SetMaterial(0,StreetFX->SparkPaint[Charge]);
                StreetFX->SparkLevel[i]=Charge;
            }
            Sparks[i]->SetRelativeScale3D(FVector(.52+.52*C.driftBlend+.21*Charge+.15*FMath::Sin(Clock*33.+i),
                C.build.bike?.37:1.,.84+.18*Charge+.26*FMath::Cos(Clock*46.+i)));
        }
        Dir.Yaw+=FMath::RadiansToDegrees(C.yaw+C.hitSpin)*Running;
        const double Impact=EnvelopePK(C.impact,.40)*Running;
        const double Recoil=FMath::Sin(C.impact*33.)*Impact;
        const double Throw=EnvelopePK(C.cast,.4)*Running;
        const double Finish=C.finishAge;
        const double Win=C.finished?(C.place<=4?EasePK(Finish/.30)*(.89+.11*FMath::Sin(Finish*11.))*(1.-EasePK((Finish-2.)/.52)):0.):
                         EnvelopePK(C.confirm,.55);
        const double Bow=C.finished&&C.place>4?EasePK(Finish/.65)*(1.-EasePK((Finish-2.)/.52)):0.;
        const double Stagger=C.stun>0.?FMath::Sin(C.stun*18.)*Running:0.;
        UpdateVehicleFX(i,PK::Position(Pose,Surface+.024),Dir,true);
        Dir.Roll=(FMath::RadiansToDegrees(C.lean)+C.hop*13.*C.steer)*Running+8.*Recoil;
        Dir.Pitch+=4.*Recoil+(C.hop*15.-C.penalty*2.7)*Running;
        const double Bounce=(.007*FMath::Sin(C.distance*1.5)+.04*FMath::Abs(C.lean)+C.hop)*Running+
                            (C.contactSide!=0.?.083:.17)*Impact;
        Body->SetWorldLocationAndRotation(PK::Position(Pose,Ride+Bounce),Dir);
        const auto& V=PK::Vehicles[Cars[i]];
        if(C.dismounted) {
            // The car remains parked. The pilot is still its child so the
            // race scale is inherited exactly once, even after an LOD change.
            const double Age=FMath::Max(0.,Finish-pk::DismountDelay)+StreetFX->ResultSeconds;
            const double Leap=FMath::Clamp(Age/.27,0.,1.);
            const FVector Seat=Body->GetComponentTransform().TransformPosition(FVector(V.SeatX*100.,0.,V.SeatZ*100.));
            const auto Dancer=Race.Sample(C.danceDistance,C.danceLateral);
            const auto Lane=PK::Facing(Dancer);
            FVector Foot=PK::Position(Dancer,Surface+.026);
            const double Remaining=C.runOver-StreetFX->ResultSeconds;
            const double Hit=Remaining>0.?FMath::Clamp(1.-Remaining/pk::RunOverDuration,0.,1.):0.;
            const double Fall=EasePK(Hit/.27)*(1.-EasePK((Hit-.68)/.32));
            const double Knock=FMath::Sin(UE_PI*Hit);
            const double Sign=C.danceLateral<0.?-1.:1.;
            Foot+=Lane.Vector()*(128.*Knock);
            const auto Stand=FMath::Lerp(Seat,Foot,EasePK(Leap));
            const double Lift=55.*FMath::Sin(UE_PI*Leap)+48.*FMath::Sin(UE_PI*FMath::Min(1.,Hit/.41))+19.*Fall;
            Heads[i]->SetWorldLocationAndRotation(Stand+FVector(0.,0.,Lift),
                FRotator(-11.*Knock,Lane.Yaw+Sign*(23.*FMath::Sin(UE_PI*Leap)+61.*Knock),Sign*81.*Fall));
            StreetFX->Feet[i]->SetWorldLocationAndRotation(Foot,Lane);
            StreetFX->Feet[i]->SetWorldScale3D(FVector(.31*Leap,.4*Leap+.33*Fall,1.));
            DancePK(i,Age);
            continue;
        }
        if(StreetFX->PoseFrame[i]>=0)ShowPilot(i);
        Heads[i]->SetRelativeRotation(FRotator((V.Stats.bike?-11.:0.)+(C.boost>0?-5.*Running:0.)+
            15.*Impact-10.*Throw+7.*Win-6.*Bow,C.steer*11.*Running+24.*Throw-10.*Win+29.*Stagger,
            C.steer*7.*Running+11.*Recoil-8.*Throw+5.*Stagger));
        PosePK(i,FMath::Max(Win,Throw*.40),Bow);
    }
    const double Frac=PKWrap(Me.distance,Race.length)/Race.length;
    if(WetMirror) {
        const bool IsNear=!Scenic&&!Low&&FMath::Min(Frac,1.-Frac)*Race.length<45.;
        if(WetMirror->IsVisible()!=IsNear)WetMirror->SetVisibility(IsNear);
    }
    RaceViewPK(Dt,*this);
    TokensView();
}

void APKDriver::RaceViewPK(float Dt,APKDriver& World) {
    if(!Cam||!World.Stage||!World.StreetFX||!World.StreetFX->Ready||World.Race.length<=0.||
       LocalSlot<0||LocalSlot>=pk::Drivers||!World.Sky)return;
    if(GetViewTarget()!=Cam.Get())SetViewTarget(Cam.Get());
    const auto& Run=World.Race;
    const auto& Me=Run.cars[LocalSlot];
    const auto P=Run.Sample(Me.distance,Me.lateral);
    const auto Pos=PK::Position(P,Ride);
    const auto TrackDir=PK::Facing(P);
    const bool Scenic=World.IntroLeft>1.f;
    const bool RearView=LookBack&&World.IntroLeft<=0.f&&Run.countdown<=0.&&!Me.dismounted;
    // The smoothing state follows only the track. Looking back flips the
    // finished view immediately and never feeds a 180-degree error into it.
    FRotator Look=TrackDir;
    Look.Pitch=FMath::Clamp(Look.Pitch,-18.,18.);
    if(CameraCut||Run.countdown>0.||Run.time<.005||FMath::Abs(FRotator::NormalizeAxis(ViewRotationPK.Yaw-Look.Yaw))>115.)
        ViewRotationPK=Look;
    else ViewRotationPK=FMath::RInterpTo(ViewRotationPK,Look,Dt,11.f);
    const FVector Forward=ViewRotationPK.Vector()*(RearView?-1.:1.);
    // No throttle, gearbox, turbo, hop, drift or impact modulation. Only a
    // physical obstruction can shorten this arm while the race is active.
    constexpr double ChaseFov=74.;
    double Fov=ChaseFov;
    FVector Eye=Pos-Forward*585.+FVector(0.,0.,241.);
    FVector Target=Pos+Forward*325.+FVector(0.,0.,84.);
    FVector Anchor=Pos+FVector(0.,0.,83.);
    double S=Me.distance;
    const double DanceAge=Me.dismounted?FMath::Max(0.,Me.finishAge-pk::DismountDelay)+World.StreetFX->ResultSeconds:0.;
    if(Scenic) {
        const auto Pass=EstablishPK(World.StreetFX->MapId,World.IntroLeft);
        const double T=PassTimePK(World.IntroLeft);
        S=FMath::Lerp(Pass.Start,Pass.End,T);
        const auto At=Run.Sample(S);
        Eye=PK::Position(At,FMath::Lerp(Pass.Z0,Pass.Z1,T))+
            PK::Facing(At).RotateVector(FVector::RightVector)*(100.*FMath::Lerp(Pass.SideA,Pass.SideB,T));
        Target=PK::Position(Run.Sample(S+Pass.LookAhead),Pass.LookHeight);
        Fov=World.IntroLeft>3.50f?67.:63.;
    } else if(World.IntroLeft>0.f||Run.countdown>.25||Me.dismounted) {
        // Time-derived orbit. There are no latent camera actions to fight the
        // chase camera when starting, restarting or joining another player.
        const bool End=Me.dismounted;
        const double T=End?1.-EasePK(DanceAge/1.32):EasePK((3.-Run.countdown)/2.75);
        const double Around=T*UE_PI;
        const auto Dancer=End?Run.Sample(Me.danceDistance,Me.danceLateral):P;
        const auto Center=FMath::Lerp(Pos,PK::Position(Dancer,Surface+.026),EasePK(DanceAge/.45));
        Anchor=Center+FVector(0.,0.,End?64.:83.);
        const double Offset=FMath::Clamp((P.halfWidth-.39-FMath::Abs(Me.lateral))*100.,0.,226.);
        const double Sign=Me.lateral>=0.?1.:-1.;
        const auto Front=TrackDir.Vector(),Outer=TrackDir.RotateVector(FVector::RightVector)*Sign;
        const double Radius=End?315.:235.+35.*EasePK(World.IntroLeft);
        const auto Orbit=Center+Front*(Radius*FMath::Cos(Around))+
            Outer*((End?-1.:1.)*Offset*FMath::Sin(Around)-(End?80.:0.)*(1.-T))+
            FVector(0.,0.,(End?100.:90.)+T*96.);
        const FVector Focus=End?Anchor:Center+FVector(0.,0.,Me.build.bike?91.:69.)-Front*11.;
        const double Settle=EasePK((T-.53)/.47);
        Eye=FMath::Lerp(Orbit,Eye,Settle);
        Target=FMath::Lerp(Focus,Target,Settle);
        Fov=FMath::Lerp(End?54.:58.,ChaseFov,Settle);
    }
    if(!Scenic) {
        FHitResult Hit;
        if(GetWorld()->SweepSingleByChannel(Hit,Anchor,Eye,FQuat::Identity,ECC_Camera,FCollisionShape::MakeSphere(14.f))) {
            if(Hit.Time>.15f)Eye=Hit.Location+Hit.Normal*5.;
        }
    }
    if(DanceAge>1.84) {
        const FVector Ray=Target-Eye;
        const FVector ScreenRight=FVector::CrossProduct(FVector::UpVector,Ray).GetSafeNormal();
        Target-=ScreenRight*(Ray.Size()*.286*EasePK((DanceAge-1.84)/.42));
    }
    const auto Aim=(Target-Eye).Rotation();
    Cam->SetActorLocationAndRotation(Eye,Aim);
    auto* Camera=Cam->GetCameraComponent();
    // Preserve the vertical framing in a half-height horizontal split. The
    // second viewport gains peripheral vision without cropping the rear tires.
    Camera->bConstrainAspectRatio=false;
    Camera->AspectRatio=16.f/9.f;
    Camera->bOverrideAspectRatioAxisConstraint=true;
    Camera->AspectRatioAxisConstraint=AspectRatio_MaintainYFOV;
    Camera->SetFieldOfView(float(Fov));
    if(&World==this)World.Sky->SetWorldLocation(Eye);
    CameraCut=false;
    double Cover=0.;
    if(World.StreetFX->Wet) {
        const double Frac=PKWrap(S,Run.length)/Run.length;
        for(const auto& Zone:World.Ceilings) {
            const double Offset=FMath::Max(Zone.X-Frac,Frac-Zone.Y)*Run.length;
            Cover=FMath::Max(Cover,1.-EasePK(Offset/8.));
        }
    }
    World.WeatherPK(Eye,Aim,Cover,*this);
}
