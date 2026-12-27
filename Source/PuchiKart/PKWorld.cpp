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
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureCube.h"
#include "ImageUtils.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Serialization/MemoryReader.h"
#include "Misc/Paths.h"

struct FPKPart {
    int32 Texture=-1;
    uint32 Flags=0;
    FProcMeshSection Mesh;
};
struct FPKModel {
    TArray<UTexture2D*> Images;
    TArray<FPKPart> Parts;
};

namespace {
constexpr double Surface=.12;
constexpr double Ride=.16;
constexpr double RaceScale=.84;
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
    if(!Base)Base=UMaterial::GetDefaultMaterial(MD_Surface);
    auto* M=UMaterialInstanceDynamic::Create(Base,Stage.Get());
    if(Texture)M->SetTextureParameterValue(TEXT("Albedo"),Texture);
    if(Probe&&(Kind==TEXT("Shell")||Kind==TEXT("Road")))M->SetTextureParameterValue(TEXT("NightProbe"),Probe);
    M->SetScalarParameterValue(TEXT("Energy"),Brightness);
    if(Flash)M->SetScalarParameterValue(TEXT("Flash"),1.f);
    if(Kind==TEXT("Shell")||Kind==TEXT("Road"))
        M->SetScalarParameterValue(TEXT("ProbeScale"),Low?.018f:(Kind==TEXT("Road")?.104f:.071f));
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
        if((Part.Flags&1u)&&Kind!=TEXT("Glow"))Mode=TEXT("Cutout");
        auto* Tex=Pack->Images.IsValidIndex(Part.Texture)?Pack->Images[Part.Texture]:nullptr;
        P->SetMaterial(Slot,Mat(Mode,Tex,Kind==TEXT("Sky")?.25f:1.f));
    }
    if(WorldModel)Models.Remove(Key);
    return Node;
}
void APKDriver::Scene(bool Racing) {
    if(Stage) Stage->Destroy();
    Models.Reset();Mats.Reset();Pins.Reset();Outline.Reset();
    Bodies.Reset();Heads.Reset();Tokens.Reset();Missiles.Reset();MissileType.Reset();
    Blobs.Reset();Trails.Reset();Sparks.Reset();WetMirror=nullptr;
    CastProps.Reset();CastType.Reset();Impacts.Reset();Confirms.Reset();
    ShotGlows.Reset();Portals.Reset();Links.Reset();LampSides.Reset();
    for(int i=0;i<16;++i){Paint[i].Reset();BrightPaint[i].Reset();}
    Lights.Reset();Ceilings.Reset();Posts.Reset();Halos.Reset();LampS.Reset();
    Sky=nullptr;Probe=nullptr;
    Stage=GetWorld()->SpawnActor<AActor>();
    auto* Root=NewObject<USceneComponent>(Stage.Get());
    Stage->SetRootComponent(Root);Root->RegisterComponent();
    const int Id=Racing?(Cup?Round:Map):0;
    FString ProbePath=FString::Printf(TEXT("/Game/PKGenerated/Probes/%s.%s"),PK::Maps[Id].Id,PK::Maps[Id].Id);
    Probe=LoadObject<UTextureCube>(nullptr,*ProbePath);
    if(Probe)Pins.Add(Probe);
    if(!Racing) {
        Model(TEXT("Garage"),TEXT("Track"));
        SwapPreview();
    } else {
        Model(PK::Maps[Id].Id,TEXT("Track"));
        Sky=Model(PK::Maps[Id].Sky,TEXT("Sky"));
        Sky->SetWorldScale3D(FVector(480000./100.));
        TArray<FString> Lines;
        FFileHelper::LoadFileToStringArray(Lines,*PK::DataPath(FString(TEXT("Tracks/"))+PK::Maps[Id].Id+TEXT("_ceiling.csv")));
        for(const auto& Line:Lines) {
            FString A,B;
            if(Line.Split(TEXT(","),&A,&B))Ceilings.Add(FVector2D(FCString::Atod(*A),FCString::Atod(*B)));
        }
        Geometry();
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
    Bright[Id]=false;
    Bodies[Id]->SetRelativeScale3D(FVector(Racing?RaceScale:1.));
    Heads[Id]->AttachToComponent(Bodies[Id],FAttachmentTransformRules::KeepRelativeTransform);
    Heads[Id]->SetRelativeLocationAndRotation(FVector(V.SeatX*100.,0,V.SeatZ*100.),FRotator(V.Stats.bike?-11.:0,0,0));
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
    // Warm streaks follow the rear tires. Reserve the long blue plume for actual boost.
    FProcMeshSection Streaks;
    for(int Side:{-1,1})for(int j=0;j<5;++j) {
        const double Y=Side*(49.+j*4.);
        const FVector A(-j*21.,Y,4.+4.*(j%3));
        const FVector B=A+FVector(-31.-j*8.,Side*(4.+j*2.),7.+(j%2)*11.);
        const FVector R(0,2.4,1.3);
        QuadPK(Streaks,A-R,A+R,B+R*.25,B-R*.25,
               j%2?FColor(255,127,32,211):FColor(255,218,112,240),0,1,0);
    }
    auto* Scrape=Piece();
    Scrape->SetProcMeshSection(0,Streaks);
    Scrape->SetMaterial(0,Mat(TEXT("Haze"),nullptr,2.4f));
    Scrape->AttachToComponent(Bodies[Id],FAttachmentTransformRules::KeepRelativeTransform);
    Scrape->SetRelativeLocation(FVector(-98.,0.,2.));
    Scrape->SetVisibility(false);Sparks.Add(Scrape);
    // Create all short-lived interaction effects once. No frame-by-frame recooking.
    auto FX=[&](FProcMeshSection& Mesh,float Energy) {
        auto* P=Piece();P->SetProcMeshSection(0,Mesh);
        P->SetMaterial(0,Mat(TEXT("Haze"),nullptr,Energy));
        P->SetVisibility(false);return P;
    };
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
    const bool Link=Visible&&C.swap>0&&C.partner>=0&&C.partner<pk::Drivers&&
                    (Id<C.partner||!Bodies[C.partner]->IsVisible());
    auto Toggle=[](UProceduralMeshComponent* P,bool On){if(P->IsVisible()!=On)P->SetVisibility(On);};
    Toggle(Blobs[Id],Visible);
    Toggle(Impacts[Id],Visible&&C.impact>0);
    Toggle(Confirms[Id],Visible&&C.confirm>0);
    Toggle(Portals[Id],Visible&&C.swap>0);
    Toggle(Links[Id],Link);
    // The thrown hats and pineapple already move in Race.shots. Show them only once.
    const bool Hand=C.thrown!=pk::Item::None&&C.thrown!=pk::Item::Gorra&&
                    C.thrown!=pk::Item::Gorro&&C.thrown!=pk::Item::Pina;
    Toggle(CastProps[Id],Visible&&C.cast>0&&Hand);
    if(!Visible)return;
    const double Phase=FMath::Max(C.invincible,C.shield);
    const bool Flash=Phase>0&&FMath::Fmod(Phase,.36)>.18;
    if(Flash!=Bright[Id]) {
        Bright[Id]=Flash;
        for(int Index:{Id,Id+8}){
            auto* Part=Index==Id?Bodies[Id]:Heads[Id];
            const auto& Set=Flash?BrightPaint[Index]:Paint[Index];
            for(int j=0;j<Set.Num();++j)Part->SetMaterial(j,Set[j]);
        }
    }
    const double Scale=RaceScale*(1.-.88*EnvelopePK(C.swap,.70));
    Bodies[Id]->SetRelativeScale3D(FVector(Scale));
    Blobs[Id]->SetWorldScale3D(FVector(Scale,Scale*(C.build.bike?.72:1.),1.));
    Blobs[Id]->SetWorldLocationAndRotation(Ground,SurfaceDir);
    auto FX=[&](UProceduralMeshComponent* P,double Radius,double Z,double Spin) {
        auto Dir=SurfaceDir;Dir.Yaw+=Spin;
        P->SetWorldLocationAndRotation(Ground+FVector(0,0,Z),Dir);
        P->SetWorldScale3D(FVector(RaceScale*Radius));
    };
    if(C.impact>0)FX(Impacts[Id],.36+1.17*EnvelopePK(C.impact,.40),50.,C.impact*270.);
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
void APKDriver::Geometry() {
    const auto Start=Race.Sample(0);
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
    for(int Block=0;Block<Count;Block+=70) {
        FProcMeshSection Road,Edge,Line;
        for(int i=Block;i<FMath::Min(Count,Block+70);++i) {
            const auto A=Race.Sample(i*Span),B=Race.Sample((i+1)*Span);
            const auto L=PK::Position(A,Surface),R=PK::Position(B,Surface);
            const FVector RA=PK::Facing(A).RotateVector(FVector::RightVector)*100.;
            const FVector RB=PK::Facing(B).RotateVector(FVector::RightVector)*100.;
            float S0=float(i*Span*.16),S1=float((i+1)*Span*.16);
            QuadPK(Road,L+RA*A.halfWidth,L-RA*A.halfWidth,R-RB*B.halfWidth,R+RB*B.halfWidth,
                FColor(27,31,37),S0,S1);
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
    Moon->SetIntensity(Racing?1.06f:2.7f);
    Moon->SetLightColor(FLinearColor(.54f,.69f,1.f));Moon->SetWorldRotation(FRotator(-53.,54.,0.));Moon->RegisterComponent();
    for(int i=0;i<4;++i) {
        auto* L=NewObject<UPointLightComponent>(Stage.Get());
        L->SetupAttachment(Stage->GetRootComponent()); L->SetMobility(EComponentMobility::Movable);
        L->SetCastShadows(false);L->SetAttenuationRadius(Racing?1270.f:750.f);
        L->SetIntensity(Racing?2800.f:480.f);
        L->SetLightColor(i%2?FLinearColor(.30f,.75f,1.f):FLinearColor(1.f,.65f,.35f));
        L->SetWorldLocation(FVector(i<2?210:-210,i%2?180:-180,260));
        L->RegisterComponent();Lights.Add(L);
    }
    if(!Racing)return;
    // Only a short stretch of lamps needs real geometry and gradients at one time.
    for(double M=0;M<Race.length-12.;M+=33.)LampS.Add(M);
    for(int i=0;i<14;++i) {
        auto* P=Model(TEXT("Farola"),TEXT("Glow"));
        Posts.Add(P);LampSides.Add(0);
        FProcMeshSection Beam;
        for (int j=0;j<10;j++) {
            const double A=j*2.*UE_PI/10., B=(j+1)*2.*UE_PI/10.;
            auto V=[](double T,double R,double H){return FVector(110.+R*FMath::Cos(T),R*FMath::Sin(T),H);};
            QuadPK(Beam,V(A,15,310),V(B,15,310),V(B,162,4),V(A,162,4),FColor(255,255,255,31),0,1,0);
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
        Pair.Value->SetScalarParameterValue(TEXT("ProbeScale"),Low?.018f:(Pair.Key.StartsWith(TEXT("Road"))?.104f:.071f));
}
void APKDriver::TokensView() {
    const double S=Race.cars[0].distance;
    for(int i=0;i<Tokens.Num();++i) {
        const auto& T=Race.pickups[i];auto* P=Tokens[i];
        const double Ahead=PKWrap(T.distance-S,Race.length);
        const bool Active=T.cooldown<=0&&(Ahead<(Low?88.:165.)||Ahead>Race.length-(LookBack?130.:21.));
        if(P->IsVisible()!=Active)P->SetVisibility(Active);
        if(!Active)continue;
        auto Pose=Race.Sample(T.distance,T.lateral);auto Dir=PK::Facing(Pose);
        const bool IsPad=T.kind==pk::PickupKind::Pad;
        const double Height=IsPad?.215:1.12+.095*FMath::Sin(Clock*3.f+i);
        if(!IsPad){Dir.Yaw+=Clock*72.+i*51.;Dir.Roll=T.kind==pk::PickupKind::Box?13.:0.;}
        P->SetWorldLocationAndRotation(PK::Position(Pose,Height),Dir);
    }
    for(int i=0;i<int(Race.shots.size());++i) {
        const auto& Shot=Race.shots[i];int Id=int(Shot.item);
        if(!Missiles.IsValidIndex(i)){Missiles.Add(Piece());ShotGlows.Add(Piece());MissileType.Add(-1);}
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
            FProcMeshSection Trace;
            const auto Tint=ShotTintPK(Shot.item);
            RingPK(Trace,42.,0.,24.,Tint);
            for(const FVector& Offset:{FVector(0,25,0),FVector(0,0,25)})
                QuadPK(Trace,-Offset,Offset,FVector(-210,0,0)+Offset*.24,FVector(-210,0,0)-Offset*.24,Tint,0,1,0);
            ShotGlows[i]->SetProcMeshSection(0,Trace);
            ShotGlows[i]->SetMaterial(0,Mat(TEXT("Haze"),nullptr,3.4f));
        }
        auto Pose=Race.Sample(Shot.distance,Shot.lateral);auto Dir=PK::Facing(Pose);
        Dir.Yaw+=FMath::RadiansToDegrees(FMath::Atan2(Shot.lateralSpeed,Shot.speed));
        auto Origin=PK::Position(Pose,(Wand?1.26:.85)+.075*FMath::Sin(Shot.age*16.));
        ShotGlows[i]->SetWorldLocationAndRotation(Origin,Dir);
        const double Glow=1.+.14*FMath::Sin(Shot.age*24.);
        ShotGlows[i]->SetWorldScale3D(FVector(Glow*(FMath::Abs(Shot.speed)<1.?.44:1.),Glow,Glow));
        ShotGlows[i]->SetVisibility(true);
        if(Wand)Dir.Roll+=Shot.age*460.;
        else Dir.Yaw+=Shot.age*480.;
        Missiles[i]->SetWorldScale3D(FVector(Wand?1.:1.40));
        Missiles[i]->SetWorldLocationAndRotation(Origin,Dir);Missiles[i]->SetVisibility(true);
    }
    for(int i=int(Race.shots.size());i<Missiles.Num();++i){
        Missiles[i]->SetVisibility(false);ShotGlows[i]->SetVisibility(false);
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
void APKDriver::View(float Dt) {
    if(Page==EPKPage::Garage) {
        const float Azimuth=32.f+FMath::Sin(Clock*.40f)*22.f;
        Bodies[0]->SetWorldLocationAndRotation(FVector(0,0,6),FRotator(0,Azimuth,0));
        const FVector Eye(490.,-235.,187.);
        const auto R=(FVector(0,0,Vehicle==3?97:70)-Eye).Rotation();
        Cam->SetActorLocationAndRotation(Eye,FRotator(R.Pitch,R.Yaw-7.,0));
        Cam->GetCameraComponent()->SetFieldOfView(54.f);
        return;
    }
    const auto& Me=Race.cars[0];
    const auto P=Race.Sample(Me.distance,Me.lateral);
    const FVector Pos=PK::Position(P,Ride);
    for(int i=0;i<8;++i) {
        const auto& C=Race.cars[i];
        auto Pose=Race.Sample(C.distance,C.lateral);auto Dir=PK::Facing(Pose);
        auto* Body=Bodies[i];const double D=FVector::Distance(PK::Position(Pose),Pos);
        const bool Reduced=i>0&&D>(Low?1650.:(Lod[i]?3000.:3850.));
        const bool Visible=i==0||(!C.finished&&D<(Low?10300.:19400.));
        if(Body->IsVisible()!=Visible)Body->SetVisibility(Visible,true);
        if(!Visible){UpdateVehicleFX(i,FVector::ZeroVector,Dir,false);continue;}
        if(Lod[i]!=Reduced){Lod[i]=Reduced;ShowPilot(i);}
        Trails[i]->SetVisibility(C.boost>0);
        if(C.boost>0)Trails[i]->SetRelativeScale3D(FVector(1.2+.18*FMath::Cos(Clock*36.),.93,1.));
        Sparks[i]->SetVisibility(C.drifting);
        if(C.drifting)Sparks[i]->SetRelativeScale3D(FVector(.99+.23*FMath::Sin(Clock*35.+i)+C.kick*1.9,
            C.build.bike?.37:1.,.84+.26*FMath::Cos(Clock*46.+i)));
        Dir.Yaw+=FMath::RadiansToDegrees(C.yaw);
        const double Kick=EnvelopePK(C.kick,.28);
        const double Impact=EnvelopePK(C.impact,.40);
        const double Recoil=FMath::Sin(C.impact*33.)*Impact;
        const double Throw=EnvelopePK(C.cast,.4);
        const double Win=EnvelopePK(C.confirm,.55);
        const double Stagger=C.stun>0.?FMath::Sin(C.stun*18.):0.;
        // Leave the silhouette close to the Sim footprint, even during a spin reaction.
        Dir.Yaw+=(C.steer>=0?1.:-1.)*Kick*2.6+1.4*Recoil;
        UpdateVehicleFX(i,PK::Position(Pose,Surface+.024),Dir,true);
        Dir.Roll=FMath::RadiansToDegrees(C.lean)+Kick*5.*C.steer+8.*Recoil;
        Dir.Pitch+=4.*Recoil-C.penalty*2.7;
        const double Bounce=.009*FMath::Sin(C.distance*1.5)+.06*FMath::Abs(C.lean)+.112*Kick+.18*Impact;
        Body->SetWorldLocationAndRotation(PK::Position(Pose,Ride+Bounce),Dir);
        const auto& V=PK::Vehicles[Cars[i]];
        Heads[i]->SetRelativeRotation(FRotator((V.Stats.bike?-11.:0.)+(C.boost>0?-5.:0.)+
            15.*Impact-11.*Throw+9.*Win,C.steer*11.+29.*Throw-10.*Win+29.*Stagger,
            C.steer*7.+11.*Recoil-8.*Throw+5.*Stagger));
    }
    const double Frac=PKWrap(Me.distance,Race.length)/Race.length;
    if(WetMirror) {
        const bool IsNear=!Low&&FMath::Min(Frac,1.-Frac)*Race.length<45.;
        if(WetMirror->IsVisible()!=IsNear)WetMirror->SetVisibility(IsNear);
    }
    bool LowCeiling=false;
    for(const auto& Z:Ceilings)if(Frac>=Z.X&&Frac<=Z.Y){LowCeiling=true;break;}
    const double Pull=FMath::Clamp(Me.speed/46.,0.,1.);
    const int Backwards=LookBack?-1:1;
    FRotator Look=PK::Facing(P);Look.Yaw+=FMath::RadiansToDegrees(Me.yaw)*.36+(LookBack?180.:0.);
    Look.Pitch=FMath::Clamp(Look.Pitch,-18.,18.)*Backwards;
    ViewRotationPK=CameraCut?Look:FMath::RInterpTo(ViewRotationPK,Look,Dt,13.f);
    const double Kick=EnvelopePK(Me.kick,.28),Warp=EnvelopePK(Me.swap,.70);
    const FVector Focus=Pos+FVector(0.,0.,97.);
    const FVector Side=ViewRotationPK.RotateVector(FVector::RightVector);
    FVector Eye=Focus-ViewRotationPK.Vector()*(LowCeiling?405.:(500.+Pull*105.))+FVector(0.,0.,LowCeiling?88.:162.);
    Eye+=Side*(CameraJolt*7.*FMath::Sin(Clock*53.)-Kick*12.*Me.steer);
    Eye.Z+=CameraJolt*4.*FMath::Cos(Clock*45.)+Kick*4.;
    FHitResult Hit;
    if(GetWorld()->SweepSingleByChannel(Hit,Focus,Eye,FQuat::Identity,ECC_Camera,FCollisionShape::MakeSphere(14.f))) {
        if(Hit.Time>.15f)Eye=Hit.Location+Hit.Normal*5.;
    }
    auto Target=Focus+ViewRotationPK.Vector()*315.+FVector(0,0,21);
    auto Aim=(Target-Eye).Rotation();Aim.Roll=CameraJolt*1.4*FMath::Sin(Clock*33.)+Kick*Me.steer*1.3;
    Cam->SetActorLocationAndRotation(Eye,Aim);
    auto* Camera=Cam->GetCameraComponent();
    const float Fov=72.f+float(Pull)*10.f+(Me.boost>0?7.f:0)+float(Warp)*8.f;
    Camera->SetFieldOfView(CameraCut?Fov:FMath::FInterpTo(Camera->FieldOfView,Fov,Dt,6.f));
    Sky->SetWorldLocation(Eye);CameraCut=false;
    TokensView();
}
