#include "PKGame.h"
#include "FinishDance.h"
#include "Sim/Surface.h"

#include "ProceduralMeshComponent.h"
#include "VFX/VehicleFX.h"
#include "CollisionShape.h"
#include "Components/PlanarReflectionComponent.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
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
    UPointLightComponent* Flash=nullptr;
    FVector Center=FVector::ZeroVector;
    FRotator Rotation=FRotator::ZeroRotator;
    double Time=-10.;
};
// Components are owned by Stage. This cache is replaced on each map change.
struct FPKStreetFX {
    struct FLayer {
        USpotLightComponent* Headlamp=nullptr;
        UProceduralMeshComponent* Rain[3]={};
        UPointLightComponent* Exhaust=nullptr;
        TArray<UProceduralMeshComponent*> ExtraPosts;
        UPointLightComponent* ExtraLight=nullptr;
        bool Active=false;
        bool HasChase=false;
        bool WasRear=false;
        int LastRecovery=0;
        double ChaseZ=0.,ChaseArm=1.;
        FVector LastCar=FVector::ZeroVector;
    };
    struct FWheel {
        UProceduralMeshComponent* Mesh=nullptr;
        FVector Hub=FVector::ZeroVector;
        double Radius=0.,Angle=0.;
        bool Flicker=false;
    };
    struct FAxles {
        FWheel Wheels[4];
        int Section=-1;
        bool Enabled=false;
    };
    struct FOrbit {
        UProceduralMeshComponent* Shard=nullptr;
        FVector Home=FVector::ZeroVector;
        double Phase=0.;
    };
    pkfx::Wake Spray[pk::Drivers];
    pkfx::Sparks FirePK[pk::Drivers];
    UMaterialInstanceDynamic* JetPaint[3]={};
    FAxles Axles[pk::Drivers];
    FLayer Views[pk::Drivers];
    TArray<FOrbit> Debris;
    TArray<UProceduralMeshComponent*> TrafficBodies;
    TArray<UProceduralMeshComponent*> Freight;
    UProceduralMeshComponent* Flashers[2][2]={};
    TArray<UProceduralMeshComponent*> Wisps;
    TArray<UMaterialInstanceDynamic*> Beacons;
    TArray<int> Sides;
    TArray<pk::Pose> PolePoses;
    USpotLightComponent* RivalBeam[2]={};
    bool Wet=false,Ready=false;
    int MapId=0,NextBlast=0;
    double ResultSeconds=0.;
    double WheelTime=0.;
    int PoseFrame[pk::Drivers]={};
    int SparkLevel[pk::Drivers]={};
    UProceduralMeshComponent* Feet[pk::Drivers]={};
    UMaterialInstanceDynamic* SparkPaint[4]={};
    UMaterialInstanceDynamic* SparkGlow[4]={};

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
    int32 Bones=0,Frames=0,ClipFps=0;
    int32 DanceLengths[4]={};
};

namespace {
constexpr double Surface=.12;
constexpr double Ride=Surface+.012;
constexpr double RaceScale=.69;

// The imported PKMs are rigid single-piece vehicles. These are half-open
// triangle ranges for the disconnected rims/tires in each high-detail mesh.
// Keep the original material, winding, UVs and normals. No per-frame skinning
// or physics bodies, and no change to the shared model or garage preview.
struct FWheelLayoutPK {
    int Section,Vertices,Triangles;
    int Runs[8][2];
};
constexpr FWheelLayoutPK WheelLayoutPK[]={
    {0,2429,3050,{{0,496}}},                       // Hot Rod
    {1,1024,1792,{{0,1792}}},                      // Wild Wing
    {1,6316,9278,{{0,1344}}},                      // Speed Star
    {0,9532,18175,{{10353,18175}}},                // Moto
    {0,3419,4748,{{1492,1600},{2064,2172},{2304,2556},{3020,3128},
                   {3876,4092},{4168,4456},{4532,4748}}}, // Junior
    {0,2743,2349,{{1156,1924}}},                   // Jon Speed
    {1,1327,1804,{{574,714},{746,858},{890,962},{1364,1746}}}, // Vórtice, rims only
    {-1,0,0,{}},                                   // Bala hovers
    {1,3726,1242,{{922,1242}}} // Bullet Bike
};
static_assert(UE_ARRAY_COUNT(WheelLayoutPK)==UE_ARRAY_COUNT(PK::Vehicles));

template<class MakePiece>
void BuildAxlesPK(FPKStreetFX::FAxles& Rig,UProceduralMeshComponent* Body,int CarId,
                  const FPKModel& Model,MakePiece Spawn) {
    const auto& Layout=WheelLayoutPK[CarId];
    if(!Model.Parts.IsValidIndex(Layout.Section))return;
    const auto& Src=Model.Parts[Layout.Section].Mesh;
    if(Src.ProcVertexBuffer.Num()!=Layout.Vertices||Src.ProcIndexBuffer.Num()!=3*Layout.Triangles)return;
    const bool Bike=PK::Vehicles[CarId].Stats.bike;
    const int Count=Bike?2:4;
    FProcMeshSection Split[4];
    FProcMeshSection Shell=Src;
    Shell.ProcIndexBuffer.Reset();
    TArray<int32> Remap;
    Remap.Init(-1,Layout.Vertices);
    int Range=0;
    for(int Face=0;Face<Layout.Triangles;++Face) {
        while(Range<8&&Face>=Layout.Runs[Range][1])++Range;
        const uint32* Tri=Src.ProcIndexBuffer.GetData()+Face*3;
        if(Range>=8||Face<Layout.Runs[Range][0]) {
            Shell.ProcIndexBuffer.Append(Tri,3);
            continue;
        }
        const FVector P=Src.ProcVertexBuffer[Tri[0]].Position;
        const int Corner=(P.X>0.?1:0)+(!Bike&&P.Y>0.?2:0);
        auto& Wheel=Split[Corner];
        for(int J=0;J<3;++J) {
            const auto& V=Src.ProcVertexBuffer[Tri[J]];
            if((V.Position.X>0.)!=(P.X>0.)||(!Bike&&(V.Position.Y>0.)!=(P.Y>0.)))return;
            int32& Dest=Remap[Tri[J]];
            if(Dest<0) {
                Dest=Wheel.ProcVertexBuffer.Add(V);
                Wheel.SectionLocalBox+=V.Position;
            }
            Wheel.ProcIndexBuffer.Add(uint32(Dest));
        }
    }
    // Reject a stale layout as a whole. Never remove a wheel unless the
    // matching independent mesh can be mounted on its original axle.
    for(int J=0;J<Count;++J) {
        if(Split[J].ProcIndexBuffer.IsEmpty())return;
        const auto& Box=Split[J].SectionLocalBox;
        const FVector Size=Box.GetExtent();
        if(Size.X<18.||Size.X>33.||FMath::Abs(Size.X-Size.Z)>1.)return;
    }
    auto* Finish=Body->GetMaterial(Layout.Section);
    if(Shell.ProcIndexBuffer.IsEmpty())Body->ClearMeshSection(Layout.Section);
    else Body->SetProcMeshSection(Layout.Section,Shell);
    Rig.Section=Layout.Section;
    Rig.Enabled=true;
    for(int J=0;J<Count;++J) {
        auto& Axle=Rig.Wheels[J];
        if(!Axle.Mesh) {
            auto& Geometry=Split[J];
            Axle.Hub=Geometry.SectionLocalBox.GetCenter();
            Axle.Radius=CarId==6?40.5:Geometry.SectionLocalBox.GetExtent().Z;
            Geometry.SectionLocalBox=FBox(ForceInit);
            for(auto& V:Geometry.ProcVertexBuffer) {
                V.Position-=Axle.Hub;
                Geometry.SectionLocalBox+=V.Position;
            }
            Axle.Mesh=Spawn();
            Axle.Mesh->AttachToComponent(Body,FAttachmentTransformRules::KeepRelativeTransform);
            Axle.Mesh->SetProcMeshSection(0,Geometry);
            Axle.Mesh->SetRelativeLocation(Axle.Hub);
        }
        Axle.Mesh->SetMaterial(0,Finish);
    }
}

void RollPK(FPKStreetFX::FAxles& Rig,const pk::Car& C,int CarId,double Step,
            const FRotator& GroundDir,const FRotator& BodyDir,double SpringCM) {
    if(!Rig.Enabled)return;
    const FQuat BodyQ=BodyDir.Quaternion();
    const FQuat InPlane=GroundDir.Quaternion().Inverse()*BodyQ;
    const double Scale=RaceScale*pk::MiniScale(C);
    const double Travel=(C.reverse?-1.:1.)*C.speed*100.*Step/Scale;
    const double SlipAngle=FMath::Atan2(FMath::Sin(C.yaw-C.slip),FMath::Cos(C.yaw-C.slip));
    const double Steer=FMath::Clamp(C.steer*.35-C.driftBlend*SlipAngle*.85,-.4,.4);
    for(auto& Axle:Rig.Wheels)if(Axle.Mesh) {
        const bool RimOnly=CarId==6;
        auto Hub=Axle.Hub;
        if(!RimOnly) {
            const double Rise=InPlane.RotateVector(Hub).Z-Hub.Z;
            const double Support=C.grounded&&C.hop<.03?1.:0.;
            const double Stroke=FMath::Clamp(-Rise-SpringCM/Scale,-6.5,7.);
            Hub.Z+=FMath::Lerp(-3.5,Stroke,Support);
        }
        Axle.Angle=FMath::Fmod(Axle.Angle+Travel/Axle.Radius,2.*UE_PI);
        const FQuat Turn(FVector::UpVector,Hub.X>0.&&!RimOnly?Steer:0.);
        const FQuat Spin(FVector::RightVector,Axle.Angle);
        Axle.Mesh->SetRelativeLocationAndRotation(Hub,Turn*Spin);
        const bool Moving=C.speed>2.0 && !C.dismounted && C.buddha<=0.;
        if(Moving!=Axle.Flicker) {
            Axle.Flicker=Moving;
            Axle.Mesh->SetMeshSectionVisible(1,Moving);
        }
    }
}
// Lens centers in the unscaled PKM frame. The headlight origin follows
// the rendered body through lean, suspension, drift and item shrinking.
static const FVector BulbsPK[]={
    {129,37,57},{126,37,46},{136,36,33},{51,0,105},{125,26,45},{116,47,53},{79.7,-1.5,88.3},{104.6,52,52},{99,0,52}
};
static_assert(UE_ARRAY_COUNT(BulbsPK)==UE_ARRAY_COUNT(PK::Vehicles));
FVector BeamOriginPK(const UProceduralMeshComponent* Body,int CarId) {
    const FVector& Lens=BulbsPK[CarId];
    return Body->GetComponentTransform().TransformPosition(FVector(Lens.X+2.,CarId==6?Lens.Y:0.,Lens.Z));
}
FLinearColor BeamColorPK(int CarId) {
    if(CarId==6)return FLinearColor(.53f,.83f,1.f);
    if(CarId==7)return FLinearColor(1.f,.66f,.28f);
    return FLinearColor(.84f,.88f,1.f);
}
// Violet is reserved for a fully charged drift. Other boosts remain blue.
const FLinearColor DriftHuePK[]={{.82f,.003f,.001f},{1.f,.007f,.002f},{1.f,.006f,.032f},{.45f,.005f,1.f}};
const FLinearColor JetHuePK[]={{.04f,.34f,1.f},DriftHuePK[1],DriftHuePK[3]};
// Quality is independent of simulation. Keep one illuminated lamp nearby
// even at minimum and reserve the extra movable lights for high settings.
int LightCountPK(int Quality) {return Quality>=4?6:Quality+1;}
int PostCountPK(int Quality) {return 6+Quality*2;}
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
    static constexpr FCameraPassPK Shots[pk::TrackCount][2]={
        {{181,214,-2.8,-1.45,2.73,1.35,23,.9},{1008,1053,3.4,1.8,1.19,2.73,26,.8}},
        {{2011,2055,-2.1,-1.,2.8,1.2,22,1.},{2244,2290,2.6,1.2,1.32,2.78,28,.81}},
        {{1623,1660,-1.7,-.8,2.8,1.4,23,.95},{4610,4662,1.72,.82,1.1,2.65,25,.81}},
        {{1084,1122,-2.65,-1.35,1.29,2.72,27,.87},{1588,1655,12.90,4.75,14.8,7.5,19,.81}},
        {{310,352,-2.6,-1.3,2.65,1.3,25,.91},{905,936,2.5,1.3,1.2,2.65,24,.85}},
        {{90,133,-1.8,-.6,2.4,1.6,23,.91},{275,314,1.8,.9,1.2,2.5,24,.85}},
        {{142,185,-1.5,-.7,2.25,1.35,19,1.},{480,517,1.6,.9,1.25,2.25,19,1.}},
        {{165,201,-2.2,-1.,1.15,2.65,21,.8},{806,847,1.8,.6,2.42,1.1,22,.9}},
        {{854,898,-3.6,-1.4,3.8,2.42,29,.91},{1050,1097,1.7,3.1,2.7,3.6,26,1.}},
        {{1897,1936,-3.0,-1.7,3.5,1.5,27,.95},{2157,2202,-2.6,-.4,1.37,2.43,25,.90}},
        {{320,354,-2.8,-.8,3.3,1.58,28,.91},{578,615,3.1,.85,3.7,1.68,25,.92}},
        {{2271,2325,-3.0,-1.6,3.75,1.7,29,.92},{390,433,2.9,1.1,2.7,1.55,21,.86}}
    };
    return Shots[FMath::Clamp(MapId,0,pk::TrackCount-1)][Intro>3.50?0:1];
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
// Some imported surfaces repeat a triangle in reverse order, with another
// set of UVs or normals. World materials are already double-sided. Collapse
// exact overlaps only within each material section. Keep all other UV seams.
void CleanSurfacePK(FProcMeshSection& Section) {
    TMap<FIntVector,int32> Vertices;
    TSet<FIntVector> Faces;
    TArray<int32> Ids;
    Ids.Reserve(Section.ProcVertexBuffer.Num());
    Vertices.Reserve(Section.ProcVertexBuffer.Num());
    for(const auto& V:Section.ProcVertexBuffer) {
        const FVector P=V.Position*100.; // one tenth of a millimetre
        const FIntVector Key(FMath::RoundToInt(P.X),FMath::RoundToInt(P.Y),FMath::RoundToInt(P.Z));
        if(const int32* Existing=Vertices.Find(Key))Ids.Add(*Existing);
        else {
            const int32 Next=Vertices.Num();
            Vertices.Add(Key,Next);Ids.Add(Next);
        }
    }
    auto& Indices=Section.ProcIndexBuffer;
    Faces.Reserve(Indices.Num()/3);
    int32 Write=0;
    for(int32 j=0;j<Indices.Num();j+=3) {
        int32 A=Ids[Indices[j]],B=Ids[Indices[j+1]],C=Ids[Indices[j+2]];
        if(A>B)Swap(A,B);
        if(B>C)Swap(B,C);
        if(A>B)Swap(A,B);
        if(A==B||B==C)continue;
        bool Duplicate=false;
        Faces.Add(FIntVector(A,B,C),&Duplicate);
        if(Duplicate)continue;
        for(int32 k=0;k<3;++k)Indices[Write++]=Indices[j+k];
    }
    Indices.SetNum(Write);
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
void RidgesPK(FProcMeshSection& S,FProcMeshSection& WoodlandPK) {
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
            if(!Layer && (J*7)%13>1) {
                // Seat the alpha-tested tree line slightly behind the near crest.
                // Native foliage on the driveable canyon remains untouched.
                const FVector A=Point(J,1.),B=Point(J+1,1.);
                const FVector StepPK=(B-A)*.14;
                const FVector BackPK=((A+B)*.5-Center*100.).GetSafeNormal2D()*185.;
                const FVector RootPK=BackPK-FVector(0.,0.,830.);
                const FVector CanopyPK=BackPK+FVector(0.,0.,1370.+370.*FMath::Cos(J*4.13));
                const FVector L=J%2?A-StepPK:B+StepPK,R=J%2?B+StepPK:A-StepPK;
                QuadPK(WoodlandPK,L+RootPK,R+RootPK,R+CanopyPK,L+CanopyPK,FColor(80,103,132),1,0);
            }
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
    case pk::Item::Torta:return FColor(255,153,30,218);
    default:return FColor(35,255,99,206);
    }
}
double PKWrap(double A,double Len) {return A-Len*FMath::FloorToDouble(A/Len);}

// Patches restore only the missing walking surfaces. Reuse the material,
// texture coordinates and tint of the original GLB planks. Append after PKL
// validation so the packaged PKM and its per-vertex bake stay byte-compatible.
void RestoreDeckPK(FPKModel& Model,const pk::SurfaceMap& Course,int MapId) {
    if(Course.Patches().empty()||(MapId!=5&&MapId!=7))return;
    const int WoodTexture=MapId==5?12:16;
    auto* Planks=Model.Parts.FindByPredicate([WoodTexture](const FPKPart& Part){
        return Part.Texture==WoodTexture;
    });
    if(!Planks)return;
    struct FCorner {double X,Y,U,V;};
    static constexpr FCorner Corners[]={
        {-13.41832,161.14934,-1.15137,.87207}, {-18.08201,162.90281,-1.08789,.88379},
        {-10.72794,170.71615,-1.16895,1.00098}, {-15.59777,172.14812,-1.10156,1.01172},
        {-13.13975,181.30029,-1.12012,1.13867}, {-8.12006,179.98923,-1.18848,1.12793},
        {-500.5,-145.6,1.41404,11.78402}, {-482.3,-145.6,0.,9.42761}, {-445.9,-182.,0.,.00099}
    };
    auto& Mesh=Planks->Mesh;
    const int Original=Mesh.ProcVertexBuffer.Num();
    if(Original<=0)return;
    for(const auto& Patch:Course.Patches()) {
        if(Patch.kind!=3)continue;
        FVector P[3];
        for(int J=0;J<3;++J)P[J]=FVector(Patch.x[J],Patch.y[J],Patch.z[J]+Surface)*100.;
        const FVector N=FVector::CrossProduct(P[1]-P[0],P[2]-P[0]).GetSafeNormal();
        const uint32 Base=uint32(Mesh.ProcVertexBuffer.Num());
        for(int J=0;J<3;++J) {
            int Nearest=0;
            for(int K=1;K<Original;++K)
                if(FVector::DistSquared(P[J],Mesh.ProcVertexBuffer[K].Position)<
                   FVector::DistSquared(P[J],Mesh.ProcVertexBuffer[Nearest].Position))Nearest=K;
            FProcMeshVertex V=Mesh.ProcVertexBuffer[Nearest];
            V.Position=P[J];V.Normal=N.Z<0.?-N:N;
            V.UV0=FVector2D(Patch.x[J]*.25,Patch.y[J]*.25);
            for(const auto& Corner:Corners)
                if(FMath::Abs(Patch.x[J]-Corner.X)<.001&&FMath::Abs(Patch.y[J]-Corner.Y)<.001)
                    V.UV0=FVector2D(Corner.U,Corner.V);
            Mesh.SectionLocalBox+=V.Position;
            Mesh.ProcVertexBuffer.Add(V);
        }
        Mesh.ProcIndexBuffer.Add(Base);
        Mesh.ProcIndexBuffer.Add(Base+(N.Z<0.?1u:2u));
        Mesh.ProcIndexBuffer.Add(Base+(N.Z<0.?2u:1u));
    }
}

void DrawSpursPK(const pk::Race& Run,FProcMeshSection& Deck,FProcMeshSection& Skirt,FProcMeshSection& Paint) {
    const auto& Faces=Run.surfaces.Patches();
    for(const auto& Face:Faces) {
        if(Face.kind==3)continue; // Already merged with the imported timber above.
        const bool Ramp=Face.kind==1;
        const FColor Tint=Ramp?FColor(59,53,51):Face.kind==4?FColor(75,50,34):FColor(32,36,44);
        FVector P[3];
        for(int J=0;J<3;++J)
            P[J]=FVector(Face.x[J],Face.y[J],Face.z[J]+Surface)*100.;
        FVector Normal=FVector::CrossProduct(P[1]-P[0],P[2]-P[0]).GetSafeNormal();
        const bool Flip=Normal.Z>0.;
        if(!Flip)Normal=-Normal;
        const uint32 Base=uint32(Deck.ProcVertexBuffer.Num());
        for(const FVector& Point:P) {
            FProcMeshVertex V;
            V.Position=Point;V.Color=Tint;V.Normal=Normal;
            V.Tangent=FProcMeshTangent(FVector::CrossProduct(FVector::RightVector,Normal).GetSafeNormal(),false);
            V.UV0=FVector2D(Point.X,Point.Y)*.0015;
            V.UV1=FVector2D(.018,.028);
            V.UV2=FVector2D(.052,.92);
            Deck.SectionLocalBox+=Point;
            Deck.ProcVertexBuffer.Add(V);
        }
        Deck.ProcIndexBuffer.Add(Base);
        Deck.ProcIndexBuffer.Add(Base+(Flip?2u:1u));
        Deck.ProcIndexBuffer.Add(Base+(Flip?1u:2u));
        if(!Ramp)continue;
        // Only exposed faces receive skirting. A flat cross-edge near the
        // leading end of a raised panel carries an amber take-off chevron.
        for(int J=0;J<3;++J) {
            const int K=(J+1)%3;
            bool Internal=false;
            for(const auto& Neighbor:Faces) {
                if(&Neighbor==&Face)continue;
                auto Has=[&](int I) {
                    for(int N=0;N<3;++N)
                        if(Neighbor.x[N]==Face.x[I]&&Neighbor.y[N]==Face.y[I]&&Neighbor.z[N]==Face.z[I])return true;
                    return false;
                };
                if(Has(J)&&Has(K)){Internal=true;break;}
            }
            const FVector A=P[J],B=P[K],C=P[(J+2)%3];
            const FVector Down(0,0,150.);
            if(!Internal)QuadPK(Skirt,A,B,B-Down,A-Down,FColor(31,34,38));
            if(FMath::Abs(A.Z-B.Z)>.1||FVector::Distance(A,B)<85.)continue;
            const FVector Mid=(A+B)*.5;
            double Nearest=1.e20;
            FVector Forward=FVector::ForwardVector;
            for(double S=0.;S<Run.length;S+=4.) {
                const auto At=Run.Sample(S);
                const double D=FVector::DistSquared(PK::Position(At),Mid);
                if(D<Nearest){Nearest=D;Forward=PK::Facing(At).Vector();}
            }
            if(FVector::DotProduct(Mid-C,Forward)<100.)continue;
            const FVector Across=(B-A).GetSafeNormal();
            const FVector Ahead=FVector::CrossProduct(Across,Normal).GetSafeNormal();
            const FVector Along=FVector::DotProduct(Ahead,Forward)>0.?Ahead:-Ahead;
            const FVector Tip=Mid+Normal*1.8-Along*28.;
            for(int Sign:{-1,1}) {
                const FVector Tail=Tip-Along*47.+Across*(Sign*FMath::Min(85.,FVector::Distance(A,B)*.35));
                QuadPK(Paint,Tip,Tail,Tail-Along*20.,Tip-Along*20.,FColor(243,136,23));
            }
        }
    }
}

// The racing line is only a coordinate reference. The road can be missing
// below a kart or inclined across its direction of travel.
pk::SurfaceHit FloorPK(const pk::Race& Run,const pk::Pose& P,double S,double Lateral) {
    const auto Road=Run.Sample(S);
    const double Station=PKWrap(S,Run.length);
    auto Hit=Run.surfaces.Query(P.x,P.y,P.z,Station,Lateral,Road.z,Road.halfWidth);
    if(Hit.solid&&!Hit.custom&&Hit.kind==1) {
        // Include the crossfall below shadows, pickup pads and spray.
        const double Across=Run.surfaces.Raise(Station,1.)-Run.surfaces.Raise(Station,0.);
        const double Along=FMath::Tan(Road.pitch)+Run.surfaces.Raise(Station+.5,Lateral)-
                           Run.surfaces.Raise(Station-.5,Lateral);
        Hit.gx=Along*FMath::Cos(Road.yaw)-Across*FMath::Sin(Road.yaw);
        Hit.gy=Along*FMath::Sin(Road.yaw)+Across*FMath::Cos(Road.yaw);
        Hit.custom=true;
    }
    return Hit;
}
FRotator FloorRotationPK(const pk::SurfaceHit& Hit,const pk::Pose& Lane,double Yaw) {
    const double GX=Hit.custom?Hit.gx:FMath::Tan(Lane.pitch)*FMath::Cos(Lane.yaw);
    const double GY=Hit.custom?Hit.gy:FMath::Tan(Lane.pitch)*FMath::Sin(Lane.yaw);
    const double Pitch=FMath::Atan(GX*FMath::Cos(Yaw)+GY*FMath::Sin(Yaw));
    const double Bank=FMath::Atan((GX*FMath::Sin(Yaw)-GY*FMath::Cos(Yaw))*FMath::Cos(Pitch));
    return FRotator(FMath::RadiansToDegrees(Pitch),FMath::RadiansToDegrees(Yaw),FMath::RadiansToDegrees(Bank));
}
double RoofPK(const TArray<FVector2D>& Intervals,double S,double Length) {
    const double Frac=PKWrap(S,Length)/Length;
    double Cover=0.;
    for(const auto& Zone:Intervals) {
        const double Gap=FMath::Max(Zone.X-Frac,Frac-Zone.Y)*Length;
        Cover=FMath::Max(Cover,1.-EasePK(Gap/.85));
    }
    return Cover;
}
FRotator PoleDirPK(const pk::Pose& Pose,int Side) {
    return FRotator(0.,FMath::RadiansToDegrees(Pose.yaw)-Side*90.,0.);
}
FVector PoleBasePK(const pk::Pose& Pose,int Side) {
    return PK::Position(Pose,Surface+.035)-PoleDirPK(Pose,Side).Vector()*3.;
}
FLinearColor StreetHuePK(int Side,bool Haunted=false) {
    if(Haunted)return Side>0?FLinearColor(.19f,.93f,.61f):FLinearColor(.36f,.55f,.91f);
    return Side>0?FLinearColor(1.f,.44f,.155f):FLinearColor(.285f,.5f,1.f);
}
void MountPK(UProceduralMeshComponent* Pole) {
    // Short independent metal base anchored below the running surface.
    FProcMeshSection Shoe;
    auto Rim=[](int j,double z) {
        const double A=j*UE_PI/4.;
        return FVector(34.*FMath::Cos(A),34.*FMath::Sin(A),z);
    };
    for(int j=0;j<8;++j) {
        QuadPK(Shoe,Rim(j,-33.),Rim(j+1,-33.),Rim(j+1,.7),Rim(j,.7),FColor(18,22,30));
        QuadPK(Shoe,Rim(j,.7),Rim(j+1,.7),FVector(0,0,.7),FVector(0,0,.7),FColor(31,39,48));
    }
    // Local +X points towards the track. Keep the mounting arm below its edge.
    const FColor Steel(24,32,42);
    for(double Y:{-19.,19.}) {
        QuadPK(Shoe,{0,Y,-31},{194,Y,-16},{194,Y,-7},{0,Y,-7},Steel);
    }
    QuadPK(Shoe,{0,-19,-7},{194,-19,-7},{194,19,-7},{0,19,-7},Steel);
    QuadPK(Shoe,{0,19,-31},{194,19,-16},{194,-19,-16},{0,-19,-31},Steel);
    const int Slot=Pole->GetNumSections();
    Pole->SetProcMeshSection(Slot,Shoe);
    Pole->SetMaterial(Slot,Pole->GetMaterial(0));
}
// Procedural strips have no editor lightmap UVs. Bake the static lamp bounce
// and guardrail/roof occlusion once into separate UV channels. Direct beams
// still react to a moving car without repeating this work during racing.
void RoadLightPK(FProcMeshSection& Section,const FVector& L,const FVector& R,
                 const FVector& OffsetL,const FVector& OffsetR,float S0,float S1,
                 double StartS,double EndS,const pk::Race& Race,const TArray<int>& Sides,
                 const TArray<pk::Pose>& PolePoses,const TArray<FVector2D>& Ceilings,bool Wet,bool Haunted) {
    static constexpr double U[]={1.,.92,.52,0.,-.52,-.92,-1.};
    FLinearColor Bake[2][7];
    for(int End=0;End<2;++End) {
        const double S=End?EndS:StartS;
        const double Roof=RoofPK(Ceilings,S,Race.length);
        const int Mid=FMath::RoundToInt(S/33.);
        const int Total=Sides.Num();
        for(int j=0;j<7;++j) {
            const FVector At=End?R+OffsetR*U[j]:L+OffsetL*U[j];
            FLinearColor Color=Race.surfaces.IsKalimari()?FLinearColor(.058f,.031f,.018f):Haunted?FLinearColor(.009f,.025f,.022f):FLinearColor(.018f,.028f,.052f);
            if(Total) {
                const int Index=Mid%Total;
                const int Side=Sides[Index];
                if(Side) {
                    const auto& Pose=PolePoses[Index];
                    const auto Lens=PoleBasePK(Pose,Side)+PoleDirPK(Pose,Side).Vector()*110.+FVector(0.,0.,310.);
                    const double D2=FVector::DistSquared(Lens,At)*.0001;
                    Color+=StreetHuePK(Side,Haunted)*float(8.5*FMath::Square(FMath::Max(0.,1.-D2/225.))/(3.+D2));
                }
            }
            const double Verge=1.-EasePK((1.-FMath::Abs(U[j]))/.11);
            Color.A=float((1.-.42*Verge)*(1.-.33*Roof));
            Bake[End][j]=Color;
        }
    }
    for(int j=0;j<6;++j) {
        const int Base=Section.ProcVertexBuffer.Num();
        QuadPK(Section,L+OffsetL*U[j],L+OffsetL*U[j+1],R+OffsetR*U[j+1],R+OffsetR*U[j],
               Race.surfaces.IsKalimari()?FColor(84,59,41):Haunted?FColor(46,40,34):(Wet?FColor(22,25,34):FColor(27,30,39)),S0,S1);
        for(int n=0;n<4;++n) {
            auto& V=Section.ProcVertexBuffer[Base+n];
            const int Column=j+((n==1||n==2)?1:0);
            const FLinearColor Light=Bake[n>=2?1:0][Column];
            V.UV0.X=(1.-U[Column])*.5;
            V.UV1=FVector2D(Light.R,Light.G);
            V.UV2=FVector2D(Light.B,Light.A);
        }
    }
}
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
        const FString Asset=FString::Printf(TEXT("T_%s_%u"),*Key,i);
        const FString FilePath=TEXT("/Game/PKGenerated/Surface/")+Asset+TEXT(".")+Asset;
        auto* T=LoadObject<UTexture2D>(nullptr,*FilePath);
        if(!T) {
            // Recover the original art if a user has copied only part of a build.
            UE_LOG(LogPuchi,Warning,TEXT("PK_MIP_FALLBACK %s. Run Preparar_y_jugar.cmd."),*FilePath);
            T=FImageUtils::ImportBufferAsTexture2D(TArrayView64<const uint8>(Raw.GetData()+In.Tell(),B));
        }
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
            V.UV1=V.UV2=FVector2D::ZeroVector;
            V.Color=FLinearColor::FromSRGBColor(FColor(D.C[0],D.C[1],D.C[2],D.C[3])).ToFColor(false);
            V.Tangent=FProcMeshTangent(FVector::CrossProduct(FMath::Abs(V.Normal.Z)<.85?FVector::UpVector:FVector::RightVector,V.Normal).GetSafeNormal(),false);
            S.SectionLocalBox+=V.Position;
        }
        S.ProcIndexBuffer.SetNumUninitialized(NI);
        In.Serialize(S.ProcIndexBuffer.GetData(),NI*4LL);
        for(uint32 Index:S.ProcIndexBuffer)if(Index>=NV)return {};
    }
    if(In.IsError()||In.Tell()!=Raw.Num())return {};
    if(StreetFX&&Page!=EPKPage::Garage&&Key==PK::Maps[StreetFX->MapId].Id) {
        // The offline table is aligned with the original PKM vertex streams.
        // Never consume stale data from a differently sized mesh.
        const FString BakePath=PK::DataPath(TEXT("Baked/")+Key+TEXT(".pkb"));
        TArray<uint8> Table;
        int32 Count=0;
        for(const auto& Part:Pack->Parts)Count+=Part.Mesh.ProcVertexBuffer.Num();
        if(!FFileHelper::LoadFileToArray(Table,*BakePath)||Table.Num()!=12+4*Count) {
            UE_LOG(LogPuchi,Error,TEXT("PK_BAKE_MISSING %s"),*BakePath);
            Failure=TEXT("Falta la luz horneada. Ejecuta Preparar_y_jugar.cmd.");
            return {};
        }
        FMemoryReader LightReader(Table);
        uint32 TagPK=0,SourceBytes=0,Entries=0;
        LightReader<<TagPK<<SourceBytes<<Entries;
        if(TagPK!=0x314c4b50u||SourceBytes!=uint32(Raw.Num())||Entries!=uint32(Count)) {
            UE_LOG(LogPuchi,Error,TEXT("PK_BAKE_STALE %s"),*BakePath);
            Failure=TEXT("Luz horneada incompatible. Ejecuta Preparar_y_jugar.cmd.");
            return {};
        }
        int32 Offset=12;
        for(auto& Part:Pack->Parts)for(auto& V:Part.Mesh.ProcVertexBuffer) {
            V.UV1=FVector2D(Table[Offset]/255.,Table[Offset+1]/255.);
            V.UV2=FVector2D(Table[Offset+2]/255.,Table[Offset+3]/255.);
            Offset+=4;
        }
        RestoreDeckPK(*Pack,Race.surfaces,StreetFX->MapId);
        if(StreetFX->MapId==0&&Pack->Parts.IsValidIndex(70)) {
            // The restored P6 entrance rises under a concrete slab. It had
            // less than 80 cm to spare at the outer edge. Lift the isolated
            // roof strip, tapering to its original height at the tunnel exit.
            // Its UVs and section are shared with the rest of the tunnel.
            auto& Tunnel=Pack->Parts[70];
            auto& Mesh=Tunnel.Mesh;
            if(Tunnel.Texture==20&&Mesh.ProcVertexBuffer.Num()==1376&&
               Mesh.ProcIndexBuffer.Num()==3117&&Mesh.ProcIndexBuffer[119*3]==166u) {
                for(int J=165;J<=177;++J) {
                    auto& Point=Mesh.ProcVertexBuffer[J].Position;
                    Point.Z+=250.*(1.-EasePK((Point.X+5500.)/1450.));
                    Mesh.SectionLocalBox+=Point;
                }
            }
        }
        UE_LOG(LogPuchi,Log,TEXT("PK_BAKE_OK %s vertices=%d"),*Key,Count);
    }
    Models.Add(Key,Pack);return Pack;
}

UMaterialInstanceDynamic* APKDriver::Mat(const FString& Kind,UTexture2D* Texture,float Brightness,bool Flash) {
    const FString Key=FString::Printf(TEXT("%s_%u_%.2f_%d"),*Kind,Texture?Texture->GetUniqueID():0u,Brightness,Flash?1:0);
    if(auto* Old=Mats.Find(Key))return *Old;
    const bool Fabric=Kind==TEXT("Driver");
    const TCHAR* Style=Fabric?TEXT("Shell"):*Kind;
    const auto Path=FString::Printf(TEXT("/Game/PKGenerated/M_%s.M_%s"),Style,Style);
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
    if(Probe&&(Fabric||Kind==TEXT("Shell")||Kind==TEXT("Road")))M->SetTextureParameterValue(TEXT("NightProbe"),Probe);
    M->SetScalarParameterValue(TEXT("PKV6Energy"),Brightness);
    if(Flash)M->SetScalarParameterValue(TEXT("Flash"),1.f);
    if(Fabric||Kind==TEXT("Shell")||Kind==TEXT("Road")) {
        const bool Wet=StreetFX&&StreetFX->Wet;
        M->SetScalarParameterValue(TEXT("ProbeScale"),Kind==TEXT("Road")?(Wet?.22f:.12f):(Fabric?.006f:.043f));
        if(Kind==TEXT("Road")) {
            const bool Boards=StreetFX&&StreetFX->MapId==7;
            if(Boards) {
                if(auto* Wood=LoadObject<UTexture2D>(nullptr,TEXT("/Game/PKGenerated/Surface/PKBoards.PKBoards"))) {
                    Pins.Add(Wood);
                    M->SetTextureParameterValue(TEXT("Pavement"),Wood);
                } else Failure=TEXT("Falta PKBoards. Ejecuta Preparar_y_jugar.cmd.");
            }
            M->SetScalarParameterValue(TEXT("RoughFloor"),Boards?.46f:(Wet?.11f:.18f));
            M->SetScalarParameterValue(TEXT("RoughSpread"),Wet?.26f:.34f);
        } else {
            M->SetScalarParameterValue(TEXT("RoughFloor"),Fabric?.82f:.46f);
            M->SetScalarParameterValue(TEXT("SpecularLevel"),Fabric?.105f:.29f);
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
    if(!Pack){if(Failure.IsEmpty())Failure=TEXT("Modelo inválido o ausente: ")+Key;return Node;}
    const bool WorldModel=Kind==TEXT("Track");
    for (int i=0;i<Pack->Parts.Num();++i) {
        auto& Part=Pack->Parts[i];
        auto* P=WorldModel&&i?Piece():Node;
        if(WorldModel) {
            // Transparent areas of the tree cards must not shorten the camera arm.
            const bool FoliagePK=Key==TEXT("Chorros") && (Part.Flags&1u)!=0;
            if(!FoliagePK)CollisionPK(P);
            Part.Mesh.bEnableCollision=!FoliagePK;
            CleanSurfacePK(Part.Mesh);
            // Unreal culls around the section's centre. A large cliff can
            // extend past that centre by more than the nominal draw range.
            const double Radius=Part.Mesh.SectionLocalBox.GetExtent().Size();
            P->SetCullDistance(float((FoliagePK?31000.:55000.)+Radius));
        }
        const int Slot=WorldModel?0:i;
        P->SetProcMeshSection(Slot,Part.Mesh);
        FString Mode=Kind;
        if(Kind!=TEXT("Sky")&&Kind!=TEXT("Driver")&&(Part.Flags&2u))Mode=TEXT("Glow");
        if((Part.Flags&1u)&&Kind!=TEXT("Glow")&&Kind!=TEXT("Sky"))Mode=TEXT("Cutout");
        auto* Tex=Pack->Images.IsValidIndex(Part.Texture)?Pack->Images[Part.Texture]:nullptr;
        const float Power=Kind==TEXT("Sky")?(StreetFX->MapId==7?.125f:StreetFX->MapId==6?.19f:.245f):
            (WorldModel&&Mode==TEXT("Glow"))?.48f:(Page==EPKPage::Garage&&WorldModel?2.55f:1.f);
        auto* MaterialPK=Mat(Mode,Tex,Power);
        P->SetMaterial(Slot,MaterialPK);
        if(WorldModel&&StreetFX->MapId==6&&Mode==TEXT("Glow"))StreetFX->Beacons.AddUnique(MaterialPK);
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
    const int Id=Racing?(CoursePK()):0;
    StreetFX->MapId=Id;
    StreetFX->Wet=Racing&&Race.surfaces.Rainy();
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
            return Info.Name==FName(TEXT("PKV6Energy"));
        });
        if(!Base||!Current||Base->GetBlendMode()!=Expected) {
            Failure=FString::Printf(TEXT("Material V6 inválido M_%s. Ejecuta Preparar_y_jugar.cmd"),Kind);
            UE_LOG(LogPuchi,Error,TEXT("PK_SHADER_CHECK_FAILED %s loaded=%d v6=%d. Check Saved/PKMaterials.json"),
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
    UE_LOG(LogPuchi,Log,TEXT("PK_WORLD_V6 map=%s shaders=8 probe=%s rain=%d slot=%d"),
        PK::Maps[Id].Id,*ProbePath,int(StreetFX->Wet),LocalSlot);
    if(!Racing) {
        if(Page==EPKPage::Yard)BuildYardPK();
        else Model(TEXT("Garage"),TEXT("Track"));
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
            Sky->SetMaterial(Section,Mat(TEXT("Sky"),nullptr,.29f));
        }
        Sky->SetWorldScale3D(FVector(480000./100.));
        TArray<FString> Lines;
        FFileHelper::LoadFileToStringArray(Lines,*PK::DataPath(FString(TEXT("Tracks/"))+PK::Maps[Id].Id+TEXT("_ceiling.csv")));
        for(const auto& Line:Lines) {
            FString A,B;
            if(Line.Split(TEXT(","),&A,&B))Ceilings.Add(FVector2D(FCString::Atod(*A),FCString::Atod(*B)));
        }
        Geometry();
        // Race owns the deterministic traffic order and contacts. Each prop
        // gets one reusable mesh (including its footprint), with no UE physics.
        static const TCHAR* const TrafficKeys[]={TEXT("Cone"),TEXT("TrafficCar"),TEXT("TrafficVan"),TEXT("TrafficTruck"),TEXT("Rockfall")};
        for(const auto& Obstacle:Race.traffic) {
            auto* RoadUser=Model(TrafficKeys[FMath::Clamp(Obstacle.model,0,4)],TEXT("Shell"));
            RoadUser->SetVisibility(false);
            StreetFX->TrafficBodies.Add(RoadUser);
            const double HalfX=Obstacle.length*50.,HalfY=Obstacle.width*50.;
            FProcMeshSection Shadow;
            auto Arc=[&](int j,double K) {
                const double A=j*UE_PI/8.;
                return FVector(HalfX*K*FMath::Cos(A),HalfY*K*FMath::Sin(A),.8);
            };
            for(int j=0;j<16;++j) {
                QuadPK(Shadow,Arc(j,.01),Arc(j+1,.01),Arc(j+1,.88),Arc(j,.88),FColor(0,0,0,214),0,1,177);
                QuadPK(Shadow,Arc(j,.88),Arc(j+1,.88),Arc(j+1,1.39),Arc(j,1.39),FColor(0,0,0,177),0,1,0);
            }
            const int Footprint=RoadUser->GetNumSections();
            RoadUser->SetProcMeshSection(Footprint,Shadow);
            RoadUser->SetMaterial(Footprint,Mat(TEXT("Shadow")));
            if(!Obstacle.model||Obstacle.model==4)continue;
            FProcMeshSection Spill;
            for(int Side:{-1,1}) {
                const double Y=HalfY*.69*Side;
                QuadPK(Spill,{HalfX,Y-22.,2.},{HalfX,Y+22.,2.},{HalfX+342.,Y+103.,2.},{HalfX+342.,Y-103.,2.},
                       FColor(221,185,123,59),0,1,0);
                QuadPK(Spill,{-HalfX,Y-14.,2.},{-HalfX,Y+14.,2.},{-HalfX-157.,Y+33.,2.},{-HalfX-157.,Y-33.,2.},
                       FColor(255,24,6,58),0,1,0);
            }
            RoadUser->SetProcMeshSection(Footprint+1,Spill);
            RoadUser->SetMaterial(Footprint+1,Mat(TEXT("Haze"),nullptr,.62f));
        }
        if(Race.train.enabled) {
            for(int J=0;J<pk::Race::TrainState::Cars;++J) {
                auto* EnginePK=Model(TEXT("Train"),TEXT("Shell"));
                EnginePK->SetCullDistance(29000.f);
                StreetFX->Freight.Add(EnginePK);
            }
            for(int K=0;K<2;++K)for(int PhasePK=0;PhasePK<2;++PhasePK) {
                auto* SignalPK=Piece();
                FProcMeshSection LampsSectionPK;
                for(int SidePK:{-1,1}) {
                    const auto SignPK=Race.Sample(pk::rail::Crossings[K][0]-16.,8.30*SidePK);
                    const FVector CrossAxisPK=PK::Facing(SignPK).RotateVector(FVector::RightVector);
                    const FVector BulbPK=PK::Position(SignPK,2.44)-PK::Facing(SignPK).Vector()*22.+
                        CrossAxisPK*(PhasePK?31.:-31.);
                    const FVector WPK=CrossAxisPK*13.,HPK(0.,0.,13.);
                    QuadPK(LampsSectionPK,BulbPK-WPK-HPK,BulbPK+WPK-HPK,BulbPK+WPK+HPK,BulbPK-WPK+HPK,
                           FColor(255,29,12));
                }
                SignalPK->SetProcMeshSection(0,LampsSectionPK);
                SignalPK->SetMaterial(0,Mat(TEXT("Glow"),nullptr,3.4f));
                SignalPK->SetVisibility(false);
                StreetFX->Flashers[K][PhasePK]=SignalPK;
            }
        }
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
                T->SetWorldScale3D(FVector(P.kind==pk::PickupKind::Box?1.42:1.25));Tokens.Add(T);
            }
            Tokens.Last()->SetCullDistance(14500.f);
            Tokens.Last()->SetVisibility(false);
        }
    }
    PrepareLights(Racing);
    Lighting();
    CameraCut=true;
}
void APKDriver::BuildYardPK() {
    Sky=Model(TEXT("Night"),TEXT("Sky"));
    if(Sky)Sky->SetWorldScale3D(FVector(3800.));
    constexpr double X=pk::Paddock::HalfX*100.,Y=pk::Paddock::HalfY*100.;
    FProcMeshSection LotPK,PaintPK,StonePK,NeonPK,WindowsPK;
    const FColor Cyan(22,198,215),Warm(243,148,57),Stripe(164,177,175);
    auto PavementPK=[&](double X0,double Y0,double X1,double Y1,double Z,FColor ColorPK) {
        QuadPK(PaintPK,{X0,Y0,Z},{X1,Y0,Z},{X1,Y1,Z},{X0,Y1,Z},ColorPK);
    };
    // Concrete slabs, dotted practice lanes and a pair of concentric skid pads.
    for(int i=0;i<26;++i)for(int j=0;j<20;++j) {
        const double A=-X+600.*i,B=-Y+600.*j;
        const int StartPK=LotPK.ProcVertexBuffer.Num();
        QuadPK(LotPK,{A,B,0},{A+600.,B,0},{A+600.,B+600.,0},{A,B+600.,0},FColor(43,49,61));
        for(int v=0;v<4;++v) {
            auto& CornerPK=LotPK.ProcVertexBuffer[StartPK+v];
            CornerPK.UV1=FVector2D(.075,.096);CornerPK.UV2=FVector2D(.137,.88);
        }
    }
    for(int side:{-1,1}) {
        for(int j=-12;j<13;++j)
            PavementPK(600.*j-124,side*443.-6,600.*j+124,side*443.+6,1.,Stripe);
        for(int j=-10;j<=10;++j)
            PavementPK(635.*j,side*4970.,635.*j+9.,side*5720.,1.,Stripe);
        for(int j=0;j<10;++j) {
            const double A=3700.+210.*j;
            for(int bar=-4;bar<=4;++bar)if((bar+j)%2==0)
                PavementPK(side*A,bar*90.,side*(A+90.),bar*90.+90.,1.,Stripe);
        }
    }
    for(const auto& I:pk::Paddock::Islands) {
        const FVector Core(I.x*100.,I.y*100.,0.);
        const double R=I.r*100.;
        auto P=[&](int n,double radius,double height) {
            const double a=2.*UE_PI*n/72.;
            return Core+FVector(radius*FMath::Cos(a),radius*FMath::Sin(a),height);
        };
        for(int j=0;j<72;++j) {
            QuadPK(StonePK,P(j,R,0),P(j+1,R,0),P(j+1,R,61),P(j,R,61),j%6<3?FColor(102,112,130):FColor(24,33,50));
            QuadPK(StonePK,P(j,.01,61),P(j,R,61),P(j+1,R,61),P(j+1,.01,61),FColor(35,44,65));
            QuadPK(NeonPK,P(j,R+1,46),P(j+1,R+1,46),P(j+1,R+1,56),P(j,R+1,56),I.y>0.?Cyan:Warm);
            for(double ArcPK:{R+220.,R+232.,R+820.}) {
                if(ArcPK>R+800.&&j%4==0)continue;
                QuadPK(PaintPK,P(j,ArcPK,1.1),P(j,ArcPK+7.,1.1),P(j+1,ArcPK+7.,1.1),P(j+1,ArcPK,1.1),Stripe);
            }
        }
    }
    // Four perimeter walls share the limits used by the simulation.
    for(int edge=0;edge<4;++edge) {
        const double sign=edge<2?1.:-1.;
        const FVector Normal=edge%2?FVector(0.,sign,0.):FVector(sign,0.,0.);
        const FVector Along(-Normal.Y,Normal.X,0.);
        const double extent=edge%2?X:Y, plane=edge%2?Y:X;
        auto FacePK=[&](FProcMeshSection& S,double base,double u,double span,double low,double high,FColor color) {
            const FVector A=Normal*base+Along*u,B=A+Along*span;
            QuadPK(S,B+FVector(0,0,low),A+FVector(0,0,low),A+FVector(0,0,high),B+FVector(0,0,high),color);
        };
        for(int j=0;j<32;++j) {
            const double StartPK=extent*(j/16.-1.),WidthPK=extent/16.;
            FacePK(StonePK,plane,StartPK,WidthPK,0,92,j%2?FColor(55,62,79):FColor(72,85,96));
            FacePK(NeonPK,plane-.6,StartPK,WidthPK-9.,74,81,j%5==0?Warm:Cyan);
        }
        for(int j=-9;j<=9;++j) {
            const double T=j*1610.,H=1160.+((j+14)*(edge+11)*371)%5731;
            const double BackPK=plane+1490.+((j+9)*213)%1181;
            FacePK(StonePK,BackPK,T,1620.,-1000.,H,FColor(17,25,43));
            FacePK(NeonPK,BackPK-1.,T,1610.,H-21.,H-8.,j%3?FColor(45,92,139):Warm);
            for(int n=0;n<6;++n)for(int k=1;k*322.<H-138.;++k) {
                if(((j+10)*k+5*n+edge*7)%9<5)continue;
                FacePK(WindowsPK,BackPK-3.,T+240.*n+80.,137.,k*322.,k*322.+117.,
                    (k+j+edge)%4?FColor(84,130,167):FColor(235,156,85));
            }
        }
    }
    auto InstallPK=[&](FProcMeshSection& S,const TCHAR* Style,float PowerPK) {
        auto* PanelPK=Piece();PanelPK->SetProcMeshSection(0,S);
        PanelPK->SetMaterial(0,Mat(Style,nullptr,PowerPK));
    };
    InstallPK(LotPK,TEXT("Road"),1.15f);
    InstallPK(PaintPK,TEXT("Shell"),.82f);
    InstallPK(StonePK,TEXT("Shell"),1.f);
    InstallPK(NeonPK,TEXT("Glow"),1.65f);
    InstallPK(WindowsPK,TEXT("Glow"),.65f);
}

FVector APKDriver::EmoteAnchorPK(int SeatPK) const {
    if(Heads.IsValidIndex(SeatPK)&&Heads[SeatPK]&&Heads[SeatPK]->IsVisible()&&Race.cars[SeatPK].buddha<=0.) {
        const auto& BoxPK=Heads[SeatPK]->Bounds;
        return BoxPK.Origin+FVector(0.,0.,BoxPK.BoxExtent.Z+18.);
    }
    return PK::Position(Race.CarPose(SeatPK),3.1);
}
void APKDriver::YardViewPK(float Dt) {
    if(!StreetFX||Bodies.IsEmpty()||!Cam||!Sky)return;
    const FVector KartPK(YardPK.x*100.,YardPK.y*100.,3.);
    const double HeadingPK=FMath::RadiansToDegrees(YardPK.yaw);
    const FRotator DirPK(0.,HeadingPK,0.);
    const FVector AimPK=DirPK.Vector();
    Bodies[0]->SetWorldLocationAndRotation(KartPK,DirPK);
    pk::Car PreviewPK;
    PreviewPK.speed=YardPK.Speed();PreviewPK.steer=YardPK.turn;
    PreviewPK.reverse=YardPK.vx*AimPK.X+YardPK.vy*AimPK.Y<0.;
    RollPK(StreetFX->Axles[0],PreviewPK,Cars[0],Dt,DirPK,DirPK,0.);
    const FVector EyePK=KartPK-AimPK*493.+FVector(0.,0.,212.);
    Cam->SetActorLocationAndRotation(EyePK,FRotator(-14.,HeadingPK,0.));
    Cam->GetCameraComponent()->SetFieldOfView(70.f);
    Sky->SetWorldLocation(EyePK);
    for(int i=0;i<Lights.Num();++i) {
        const double ForwardPK=i<2?440.:-80.;
        Lights[i]->SetWorldLocation(KartPK+AimPK*ForwardPK+FVector(-AimPK.Y,AimPK.X,0.)*(i%2?108.:-108.)+FVector(0,0,i<2?160.:300.));
    }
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
        const TCHAR* BaseStyle=Index>=8?TEXT("Driver"):TEXT("Shell");
        Model(Key,BaseStyle,Node);
        if(!Racing)return;
        Paint[Index].Reset();BrightPaint[Index].Reset();
        auto Pack=ReadModel(Key);
        if(!Pack)return;
        for(int i=0;i<Pack->Parts.Num();++i) {
            const auto& Part=Pack->Parts[i];
            auto* Tex=Pack->Images.IsValidIndex(Part.Texture)?Pack->Images[Part.Texture]:nullptr;
            Paint[Index].Add(Cast<UMaterialInstanceDynamic>(Node->GetMaterial(i)));
            const TCHAR* Mode=(Part.Flags&1u)?TEXT("Cutout"):BaseStyle;
            BrightPaint[Index].Add(Mat(Mode,Tex,1.35f,true));
        }
        if(Index==Id) {
            auto& Rig=StreetFX->Axles[Id];
            Rig.Enabled=false;
            if(!Lod[Id])BuildAxlesPK(Rig,Node,Cars[Id],*Pack,[this](){return Piece();});
            for(auto& Axle:Rig.Wheels)if(Axle.Mesh) {
                Axle.Mesh->SetVisibility(Rig.Enabled&&Node->IsVisible());
                // Each pair of flecks spins with the tyre. No per-frame geometry rebuild.
                if(!Rig.Enabled||Axle.Mesh->GetNumSections()>1)continue;
                const auto* HubSectionPK=Axle.Mesh->GetProcMeshSection(0);
                if(!HubSectionPK)continue;
                const double WidthPK=HubSectionPK->SectionLocalBox.GetExtent().Y;
                FProcMeshSection OrbitPK;
                for(int ParticlePK=0;ParticlePK<2;++ParticlePK) {
                    const double PhasePK=ParticlePK?3.54:.32;
                    const double SpanPK=ParticlePK?.22:.37;
                    for(int PartPK=0;PartPK<3;++PartPK) {
                        const double A0PK=PhasePK+SpanPK*PartPK/3.;
                        const double A1PK=A0PK+SpanPK/3.;
                        auto RimPK=[](double AnglePK,double RadPK,double LatPK) {
                            return FVector(RadPK*FMath::Sin(AnglePK),LatPK,RadPK*FMath::Cos(AnglePK));
                        };
                        const FColor TintPK=ParticlePK?FColor(171,101,41):FColor(85,172,193);
                        const double RadiusPK=Axle.Radius+.66;
                        const double WidthMarkPK=(.028+.025*PartPK)*RadiusPK;
                        QuadPK(OrbitPK,RimPK(A0PK,RadiusPK,-WidthMarkPK),RimPK(A0PK,RadiusPK,WidthMarkPK),
                               RimPK(A1PK,RadiusPK,WidthMarkPK),RimPK(A1PK,RadiusPK,-WidthMarkPK),TintPK);
                        for(int SidePK:{-1,1}) {
                            const double YPK=SidePK*(WidthPK+.62);
                            QuadPK(OrbitPK,RimPK(A0PK,.87*RadiusPK,YPK),RimPK(A0PK,.94*RadiusPK,YPK),
                                   RimPK(A1PK,.94*RadiusPK,YPK),RimPK(A1PK,.87*RadiusPK,YPK),TintPK);
                        }
                    }
                }
                Axle.Mesh->SetProcMeshSection(1,OrbitPK);
                Axle.Mesh->SetMaterial(1,Mat(TEXT("Glow"),nullptr,.80f));
                Axle.Mesh->SetMeshSectionVisible(1,false);
            }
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
    Bodies[Id]->SetRelativeScale3D(FVector((Racing?RaceScale:1.)*pkfx::MeshScale(Cars[Id])));
    Heads[Id]->SetRelativeScale3D(FVector(1.));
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

// The PKD1 pose, original dance and reaction stay intact if an optional bank
// is damaged. The extra matrices are cached per pilot mesh, never per tick.
static bool LoadFinishPK(FPKModel& ModelPK,const FString& PilotKeyPK,bool SmallPK) {
    TArray<uint8> BytesPK;
    if(!FFileHelper::LoadFileToArray(BytesPK,*PK::DataPath(TEXT("Finish/")+PilotKeyPK+TEXT(".pkd")))||
       BytesPK.Num()<32)return false;
    FMemoryReader ReaderPK(BytesPK);
    uint32 MagicPK=0,BonesPK=0,RatePK=0,AuraPK=0,CrackPK=0,ScenarioPK=0,HiPK=0,LoPK=0;
    ReaderPK<<MagicPK<<BonesPK<<RatePK<<AuraPK<<CrackPK<<ScenarioPK<<HiPK<<LoPK;
    if(ReaderPK.IsError()||MagicPK!=0x32444b50||BonesPK!=uint32(ModelPK.Bones)||
       RatePK!=uint32(ModelPK.ClipFps)||(SmallPK?LoPK:HiPK)!=uint32(ModelPK.Standing.Num())||
       AuraPK<2||AuraPK>2048||CrackPK<2||CrackPK>2048||ScenarioPK<2||ScenarioPK>2048)return false;
    const int32 FramesPK=int32(AuraPK+CrackPK+ScenarioPK);
    if(BytesPK.Num()!=32+FramesPK*(48LL*BonesPK+8LL))return false;
    TArray<FPKClipMatrix> PosesPK;
    PosesPK.SetNumUninitialized(FramesPK*ModelPK.Bones);
    ReaderPK.Serialize(PosesPK.GetData(),PosesPK.Num()*48LL);
    // The final height track is authoring/QA data. Intentional hops are
    // already in the matrices. Apply just the low-detail sole adjustment.
    if(SmallPK)for(int32 IndexPK=0;IndexPK<FramesPK;++IndexPK) {
        float OffsetPK=0.f;
        ReaderPK<<OffsetPK;
        for(int32 BonePK=0;BonePK<ModelPK.Bones;++BonePK)
            PosesPK[IndexPK*ModelPK.Bones+BonePK].Value[11]+=OffsetPK;
    }
    if(ReaderPK.IsError())return false;
    for(const auto& PosePK:PosesPK)for(float XPK:PosePK.Value)
        if(!FMath::IsFinite(XPK)||FMath::Abs(XPK)>16.f)return false;
    ModelPK.Clip.Append(PosesPK);
    ModelPK.DanceLengths[1]=int32(AuraPK);
    ModelPK.DanceLengths[2]=int32(CrackPK);
    ModelPK.DanceLengths[3]=int32(ScenarioPK);
    return true;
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
            uint32 Magic=0,N=0,Bones=0,Frames=0,SampleRatePK=0;
            Read<<Magic<<N<<Bones<<Frames<<SampleRatePK;
            if(!Read.IsError()&&Magic==0x31444b50&&N==uint32(Count)&&Bones>0&&Bones<=32&&
               Frames>=21&&Frames<=2048&&SampleRatePK>=1&&SampleRatePK<=120&&Bytes.Num()==20+32LL*N+48LL*Frames*Bones) {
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
                    Pack->Bones=int32(Bones);Pack->Frames=int32(Frames);Pack->ClipFps=int32(SampleRatePK);
                }
            }
        }
        if(!Pack->Frames) {
            Failure=TEXT("Falta la animación de llegada de ")+Key;
            UE_LOG(LogPuchi,Error,TEXT("PK_DANCE_INVALID %s"),*Key);
        } else {
            Pack->DanceLengths[0]=Pack->Frames-19;
            if(!LoadFinishPK(*Pack,FString(PK::Pilots[Grid[Id]].Id),Lod[Id]))
                UE_LOG(LogPuchi,Warning,TEXT("PK_DANCE_FALLBACK %s"),*Key);
        }
    }
    if(!Pack->Frames)return;
    // PKD1: frame 0 is neutral. Last 18 frames carry the hit and recovery.
    // Quantize the upload rate, including the offscreen/LOD path, not the game tick.
    const double Remaining=Driver.runOver-StreetFX->ResultSeconds;
    const bool Hit=Remaining>0.;
    const double Strike=FMath::Clamp(1.-Remaining/pk::RunOverDuration,0.,1.);
    const int32 TickRate=Lod[Id]||Low?12:Pack->ClipFps;
    const int32 Code=Hit?100000+FMath::FloorToInt(Strike*pk::RunOverDuration*TickRate):
        FMath::FloorToInt(T*TickRate);
    if(StreetFX->PoseFrame[Id]==Code)return;
    StreetFX->PoseFrame[Id]=Code;
    const auto RoutinePK=pk::celebration::Choose(Seed+uint32(Round),StreetFX->MapId,Driver.place,Id,Grid[Id]);
    const auto SamplePK=pk::celebration::At(T,RoutinePK,Pack->DanceLengths,Pack->ClipFps,Hit?Strike:0.);
    FPKClipMatrix BonesNow[32];
    for(int32 b=0;b<Pack->Bones;b++) {
        const auto& A=Pack->Clip[SamplePK.first*Pack->Bones+b];
        const auto& B=Pack->Clip[SamplePK.second*Pack->Bones+b];
        for(int j=0;j<12;j++)BonesNow[b].Value[j]=FMath::Lerp(A.Value[j],B.Value[j],SamplePK.between);
        if(SamplePK.hitWeight>0.f) {
            const auto& H0PK=Pack->Clip[SamplePK.hitFirst*Pack->Bones+b];
            const auto& H1PK=Pack->Clip[SamplePK.hitSecond*Pack->Bones+b];
            for(int j=0;j<12;++j) {
                const float ReactionPK=FMath::Lerp(H0PK.Value[j],H1PK.Value[j],SamplePK.hitBetween);
                BonesNow[b].Value[j]=FMath::Lerp(BonesNow[b].Value[j],ReactionPK,SamplePK.hitWeight);
            }
        }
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
    if(Page==EPKPage::Garage||Page==EPKPage::Yard) Shade->AttachToComponent(Bodies[Id],FAttachmentTransformRules::KeepRelativeTransform);
    // The same jets take the colour of the released mini-turbo.
    if(!StreetFX->JetPaint[0]) {
        for(int n=0;n<3;++n) {
            auto* JetPaintPK=Mat(TEXT("Haze"),nullptr,2.84f+.03f*n);
            JetPaintPK->SetVectorParameterValue(TEXT("Tint"),JetHuePK[n]);
            StreetFX->JetPaint[n]=JetPaintPK;
        }
    }
    const bool TwoWheels=PK::Vehicles[Cars[Id]].Stats.bike;
    for(int S:{-1,1}) {
        const double Y=(TwoWheels?17.:48.)*S;
        const FVector Mouth(0.,Y,8.);
        for(const FVector& Axis:{FVector(0.,1.,0.),FVector(0.,0.,1.)}) {
            const FVector Tip=Mouth+FVector(-176.,S*4.,6.);
            const FVector W=Axis*(TwoWheels?7.5:10.);
            QuadPK(Flare,Mouth-W,Mouth+W,Tip+W*.09,Tip-W*.09,FColor(172,172,172,239),0,1,0);
            const FVector Jet=Mouth+FVector(-91.,S*2.,2.);
            QuadPK(Flare,Mouth-W*.46,Mouth+W*.46,Jet+W*.12,Jet-W*.12,FColor(255,255,255,247),0,1,0);
        }
        QuadPK(Flare,{5,Y-9,0},{5,Y+9,0},{-183,Y+33,1},{-183,Y-33,1},FColor(122,122,122,86),0,1,0);
    }
    Trail->SetProcMeshSection(0,Flare);Trail->SetMaterial(0,StreetFX->JetPaint[0]);
    Trail->AttachToComponent(Bodies[Id],FAttachmentTransformRules::KeepRelativeTransform);
    Trail->SetRelativeLocation(FVector(TwoWheels?-88.:-104.,0,4));
    Trail->SetVisibility(false);
    if(Page==EPKPage::Garage||Page==EPKPage::Yard)return;
    auto* Feet=Piece();
    Feet->SetProcMeshSection(0,Blob);Feet->SetMaterial(0,Mat(TEXT("Shadow")));
    Feet->SetVisibility(false);StreetFX->Feet[Id]=Feet;
    // One pair of pooled sections per vehicle, animated from FireBall.
    auto* Scrape=Piece();
    StreetFX->FirePK[Id].Install(Scrape);
    if(!StreetFX->SparkPaint[0]) {
        for(int n=0;n<4;++n) {
            auto* Core=Mat(TEXT("Glow"),nullptr,1.51f+.04f*n);
            auto* Veil=Mat(TEXT("Haze"),nullptr,.71f+.05f*n);
            Core->SetVectorParameterValue(TEXT("Tint"),DriftHuePK[n]);
            Veil->SetVectorParameterValue(TEXT("Tint"),DriftHuePK[n]);
            StreetFX->SparkPaint[n]=Core;StreetFX->SparkGlow[n]=Veil;
        }
    }
    Scrape->SetMaterial(0,StreetFX->SparkPaint[0]);Scrape->SetMaterial(1,StreetFX->SparkGlow[0]);
    Scrape->AttachToComponent(Bodies[Id],FAttachmentTransformRules::KeepRelativeTransform);
    Scrape->SetRelativeLocation(FVector(PK::Vehicles[Cars[Id]].Stats.bike?-83.:-98.,0.,2.));
    Scrape->SetVisibility(false);Sparks.Add(Scrape);
    if(StreetFX->Wet) {
        // M_Shadow is the unlit alpha-blend shader. Unlike additive haze,
        // the tyre spray stays visible against bright reflections.
        auto& Wake=StreetFX->Spray[Id];
        Wake.Install(Piece(),TwoWheels);
        Wake.mesh->SetMaterial(0,Mat(TEXT("Shadow"),nullptr,.81f));
    }
    // Create all short-lived interaction effects once. No frame-by-frame recooking.
    auto FX=[&](FProcMeshSection& Mesh,float Energy) {
        auto* P=Piece();P->SetProcMeshSection(0,Mesh);
        P->SetMaterial(0,Mat(TEXT("Haze"),nullptr,Energy));
        P->SetVisibility(false);return P;
    };
    // Emissive headlights and rear lamps share a draw call on each vehicle.
    static const FVector Rear[]={
        {-127,32,46},{-124,44,79},{-149,51,63},{-88,0,66},{-122,24,63},{-126,36,59},{-89,0,74},{-104,54,52},{-96,0,65}
    };
    static_assert(UE_ARRAY_COUNT(Rear)==UE_ARRAY_COUNT(BulbsPK));
    const bool Neon=Cars[Id]==6;
    const bool Cart=Cars[Id]==7;
    const double CoreRadius=Neon?2.8:(Cart?6.:9.);
    const double HaloRadius=Neon?8.:(Cart?14.:21.);
    FProcMeshSection Headlights,Speed;
    for(int Side:{-1,1}) {
        const FVector Lens=BulbsPK[Cars[Id]]*FVector(1.,Side,1.);
        if(Side==1||!TwoWheels) {
            auto Rim=[&](double Angle,double Radius) {
                return Lens+FVector(0.,Radius*FMath::Cos(Angle),Radius*.73*FMath::Sin(Angle));
            };
            for(int j=0;j<12;++j) {
                const double A=j*UE_PI/6.,B=(j+1)*UE_PI/6.;
                QuadPK(Headlights,Rim(A,.02),Rim(B,.02),Rim(B,CoreRadius),Rim(A,CoreRadius),
                       Neon?FColor(164,222,250):(Cart?FColor(255,164,43):FColor(226,230,255)),0,1,215);
                QuadPK(Headlights,Rim(A,CoreRadius),Rim(B,CoreRadius),Rim(B,HaloRadius),Rim(A,HaloRadius),
                       Neon?FColor(41,154,255,57):(Cart?FColor(255,108,15,81):FColor(165,182,255,124)),0,1,0);
                const FVector Tail=Rear[Cars[Id]]*FVector(1.,Side,1.);
                const FVector Shift=Tail-Lens;
                QuadPK(Headlights,Rim(A,.01)+Shift,Rim(B,.01)+Shift,Rim(B,8.)+Shift,Rim(A,8.)+Shift,
                       FColor(255,6,1,231),0,1,211);
                QuadPK(Headlights,Rim(A,8.)+Shift,Rim(B,8.)+Shift,Rim(B,20.)+Shift,Rim(A,20.)+Shift,
                       FColor(255,3,0,114),0,1,0);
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
    if(Cart) {
        for(int Side:{-1,1}) {
            const double Y=71.*Side;
            QuadPK(Headlights,{87,Y,-2},{-87,Y,-2},{-85,Y,-20},{85,Y,-20},FColor(255,114,10,94),0,1,0);
        }
    }
    LampsPK.Add(FX(Headlights,Neon?1.54f:2.6f));
    SpeedLinesPK.Add(FX(Speed,1.9f));
    for(auto* P:{LampsPK.Last(),SpeedLinesPK.Last()})
        P->AttachToComponent(Bodies[Id],FAttachmentTransformRules::KeepRelativeTransform);
    FProcMeshSection Burst,Pulse,Portal,Beam;
    // Uneven fans of hot metal rather than a symmetric explosion ring.
    FRandomStream FanPK(3103+Id);
    for(int j=0;j<28;++j) {
        const double A=FanPK.FRandRange(-2.4f,2.4f);
        const FVector D(-FMath::Cos(A),FMath::Sin(A),FanPK.FRandRange(.06f,.84f));
        const FVector R(-D.Y,D.X,.30);
        const double StartAt=FanPK.FRandRange(7.f,60.f);
        const double EndAt=StartAt+FanPK.FRandRange(27.f,87.f);
        const FVector W=R*FanPK.FRandRange(1.8f,4.1f);
        const FVector Hot=D*StartAt,Tip=D*EndAt;
        QuadPK(Burst,Hot-W,Hot+W,Tip+W*.16,Tip-W*.16,
               j%3?FColor(255,68,7,233):FColor(255,192,78,248),0,1,12);
        const FVector Splinter=Tip+12.*D;
        QuadPK(Burst,Splinter-R,Splinter+R,Splinter+6.*D+R,Splinter+6.*D-R,FColor(255,169,28,206),0,1,70);
    }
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
    if(StreetFX->Wet) {
        auto& Wake=StreetFX->Spray[Id];
        const bool ActivePK=Visible&&!Race.done&&!C.dismounted&&C.buddha<=0.&&!C.falling&&C.swap<=0.;
        const double FilmPK=pkfx::WaterAmount(ActivePK,C.grounded,C.hop,C.speed,
            ActivePK?RoofPK(Ceilings,C.distance,Race.length):1.);
        const double SprayScalePK=pk::MiniScale(C)*pkfx::MeshScale(Cars[Id]);
        const FVector AxlePK=Ground-SurfaceDir.Vector()*(C.build.length*SprayScalePK*44.);
        Wake.Tick(Race.time+StreetFX->ResultSeconds,Id,AxlePK,SurfaceDir,FilmPK,SprayScalePK,
                  C.build.bike,!NearPlayer&&(Low||Lod[Id]),C.recoveries);
    }
    Toggle(LampsPK[Id],Visible&&C.buddha<=0.&&!C.dismounted&&(!Low||NearPlayer||Race.countdown>0));
    const bool Rush=Visible&&!C.finished&&C.speed>10.&&(C.boost>0.||C.draft>.14)&&(!Low||NearPlayer);
    Toggle(SpeedLinesPK[Id],Rush);
    if(Rush) {
        const double Amount=C.boost>0.?1.:C.draft*.73;
        SpeedLinesPK[Id]->SetRelativeScale3D(FVector(.14+Amount*(1.+.14*FMath::Cos(Clock*32.+Id)),
            (C.build.bike?.61:1.)*(1.+Amount*.15),.6+.4*Amount));
    }
    Toggle(Impacts[Id],Visible&&!Race.done&&C.impact>0);
    Toggle(Confirms[Id],Visible&&!Race.done&&C.confirm>0);
    Toggle(Portals[Id],Visible&&!Race.done&&C.swap>0);
    Toggle(Links[Id],Link);
    Toggle(StreetFX->Feet[Id],Visible&&C.dismounted);
    // The thrown hats and pineapple already move in Race.shots. Show them only once.
    const bool Hand=C.thrown!=pk::Item::None&&C.thrown!=pk::Item::Gorra&&
                    C.thrown!=pk::Item::Gorro&&C.thrown!=pk::Item::Pina&&C.thrown!=pk::Item::Torta;
    Toggle(CastProps[Id],Visible&&!Race.done&&(C.buddha>0.||(C.cast>0&&Hand)));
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
        const auto& Rig=StreetFX->Axles[Id];
        if(Rig.Enabled)for(const auto& Axle:Rig.Wheels)
            if(Axle.Mesh)Axle.Mesh->SetMaterial(0,Bodies[Id]->GetMaterial(Rig.Section));
    }
    const double Scale=RaceScale*pk::MiniScale(C)*(1.-(Race.done?0.:.88*EnvelopePK(C.swap,.70)));
    Bodies[Id]->SetRelativeScale3D(FVector(Scale*pkfx::MeshScale(Cars[Id])));
    const double Air=FMath::Max(0.,C.hop+C.bodyZ-C.groundZ);
    const double GroundScale=Scale*pkfx::MeshScale(Cars[Id])*(1.-FMath::Clamp(Air*.22,0.,.58));
    Blobs[Id]->SetWorldScale3D(FVector(GroundScale,GroundScale*(C.build.bike?.72:1.),1.));
    Blobs[Id]->SetWorldLocationAndRotation(Ground,SurfaceDir);
    const FVector Carrier=PK::Position(Race.CarPose(Id),Surface+.024+C.hop);
    auto FX=[&](UProceduralMeshComponent* P,double Radius,double Z,double Spin) {
        auto Dir=SurfaceDir;Dir.Yaw+=Spin;
        P->SetWorldLocationAndRotation(Carrier+FVector(0,0,Z),Dir);
        P->SetWorldScale3D(FVector(RaceScale*Radius));
    };
    if(C.impact>0) {
        const double Burst=EnvelopePK(C.impact,.40);
        const double Age=FMath::Clamp(.40-C.impact,0.,.4);
        const double Spray=25.+150.*Age-490.*Age*Age;
        const double Side=C.contactSide*47.*C.build.width*pk::MiniScale(C);
        const double TrailBack=FMath::Min(155.,C.speed*Age*19.);
        FX(Impacts[Id],(.25+.84*Burst)*pk::MiniScale(C),Spray,C.contactSide*(28.+Age*66.));
        Impacts[Id]->AddWorldOffset(SurfaceDir.RotateVector(FVector(-TrailBack,Side,0.)));
    }
    if(C.confirm>0)FX(Confirms[Id],.72+.73*EnvelopePK(C.confirm,.55),12.+69.*(.55-C.confirm),0.);
    if(C.swap>0)FX(Portals[Id],.75+.57*EnvelopePK(C.swap,.70),5.,C.swap*420.);
    if(Link) {
        const auto& Target=Race.cars[C.partner];
        const FVector Origin=Carrier+FVector(0,0,75);
        const FVector Delta=PK::Position(Race.CarPose(C.partner),Surface+.77+Target.hop)-Origin;
        auto Dir=Delta.Rotation();Dir.Roll+=17.*FMath::Sin(C.swap*21.);
        Links[Id]->SetWorldLocationAndRotation(Origin,Dir);
        Links[Id]->SetWorldScale3D(FVector(Delta.Size()/100.,1.,1.));
    }
    if(CastProps[Id]->IsVisible()) {
        auto* Prop=CastProps[Id];
        if(C.buddha>0.) {
            // Reuse the hand prop component. A single four-sided scan is
            // turned so the rolled expression faces the chase camera.
            const int TokenPK=int(pk::Item::Buddha);
            if(CastType[Id]!=TokenPK) {
                CastType[Id]=TokenPK;
                Model(PK::Items[TokenPK],TEXT("Driver"),Prop);
            }
            static constexpr double FaceYawPK[]={45.,135.,-45.,-135.};
            const double ElapsedPK=pk::BuddhaDuration-C.buddha;
            const double EntryPK=EasePK(ElapsedPK/.19);
            const double WavePK=FMath::Sin(ElapsedPK*9.);
            auto SpinPK=SurfaceDir;
            SpinPK.Yaw+=FaceYawPK[FMath::Clamp(C.activeFace,0,3)]+360.*(1.-EntryPK);
            SpinPK.Pitch*=.38;
            SpinPK.Roll=WavePK*3.5;
            Prop->SetWorldLocationAndRotation(Carrier+FVector(0.,0.,106.+7.*WavePK),SpinPK);
            Prop->SetWorldScale3D(FVector(1.70*(.57+.43*EntryPK)*(.71+.29*EasePK(C.buddha/.14))));
            return;
        }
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
        Prop->SetWorldLocationAndRotation(Carrier+SurfaceDir.RotateVector(V*RaceScale),Dir);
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
            const auto BlastModel=ReadModel(TEXT("Explosion"));
            if(BlastModel)for(int j=0;j<BlastModel->Parts.Num();++j) {
                const int Slot=BlastModel->Parts[j].Texture;
                auto* Tex=BlastModel->Images.IsValidIndex(Slot)?BlastModel->Images[Slot]:nullptr;
                B.Core->SetMaterial(j,Mat(TEXT("Glow"),Tex,2.12f));
            }
            B.Flash=NewObject<UPointLightComponent>(Stage.Get());
            B.Flash->SetupAttachment(Stage->GetRootComponent());
            B.Flash->SetMobility(EComponentMobility::Movable);B.Flash->SetCastShadows(false);
            B.Flash->SetAttenuationRadius(492.f);B.Flash->SetIntensityUnits(ELightUnits::Candelas);
            B.Flash->SetLightColor(FLinearColor(1.f,.17f,.015f));B.Flash->SetIntensity(0.f);
            B.Flash->RegisterComponent();
            B.Wave=Piece();
            FProcMeshSection Mesh;
            RingPK(Mesh,89.,0.,11.,FColor(255,62,8,221),32);
            RingPK(Mesh,87.,0.,3.,FColor(255,217,111,182),32);
            for(int k=0;k<17;++k) {
                const double A=UE_PI*2.*k/17.;
                const FVector Start(FMath::Cos(A)*17.,FMath::Sin(A)*17.,21.);
                const FVector End=Start*(2.+k%4)+FVector(0,0,23.+17.*(k%5));
                const FVector W(4.*FMath::Sin(A),-4.*FMath::Cos(A),0.);
                QuadPK(Mesh,Start-W,Start+W,End+W*.12,End-W*.12,FColor(255,182,82,232),0,1,0);
            }
            B.Wave->SetProcMeshSection(0,Mesh);
            B.Wave->SetMaterial(0,Mat(TEXT("Haze"),nullptr,2.2f));
        }
        auto Ground=Race.Sample(Event.distance,Event.lateral);
        const auto Hit=FloorPK(Race,Ground,Event.distance,Event.lateral);
        if(Event.blastHeight>0.)Ground.z+=Event.blastHeight;
        else if(Hit.solid)Ground.z=Hit.z;
        B.Time=Race.time;B.Center=PK::Position(Ground,Surface+.08);B.Rotation=PK::Facing(Ground);
        B.Flash->SetWorldLocation(B.Center+FVector(0,0,82));
        B.Wave->SetWorldLocationAndRotation(B.Center,B.Rotation);
        B.Core->SetVisibility(true);B.Wave->SetVisibility(true);
    }
}

void APKDriver::Geometry() {
    const auto Start=Race.Sample(0);
    if(StreetFX->MapId==6) {
        // Non-colliding, distant mineral shards. Each has an independent
        // orbital phase and an amber or violet luminous fracture.
        FRandomStream OrbitSeed(27182);
        for(double S=35.;S<Race.length;S+=87.) {
            const auto At=Race.Sample(S);
            const int Side=FMath::RoundToInt(S/87.)%2?1:-1;
            const auto Right=PK::Facing(At).RotateVector(FVector::RightVector);
            const auto Center=PK::Position(At,OrbitSeed.FRandRange(8.f,16.f))+
                Right*(Side*100.*(At.halfWidth+OrbitSeed.FRandRange(6.f,15.f)));
            bool Clear=true;
            for(double U=0.;U<Race.length;U+=3.) {
                const auto Test=Race.Sample(U);
                const FVector Gap=Center-PK::Position(Test);
                if(FMath::Abs(Gap.Z)<710.&&Gap.SizeSquared2D()<FMath::Square((Test.halfWidth+5.)*100.)) {
                    Clear=false;break;
                }
            }
            if(!Clear)continue;
            auto& Rock=StreetFX->Debris.AddDefaulted_GetRef();
            Rock.Home=Center;
            Rock.Phase=OrbitSeed.FRandRange(0.f,6.28f);
            Rock.Shard=Piece();Rock.Shard->SetCullDistance(26000.f);
            FProcMeshSection Chunk,Seam;
            FVector Corners[8];
            for(int j=0;j<8;++j) {
                const double A=j*UE_PI/4.,Radius=OrbitSeed.FRandRange(48.f,95.f);
                Corners[j]=FVector(Radius*FMath::Cos(A),Radius*FMath::Sin(A),OrbitSeed.FRandRange(-24.f,21.f));
            }
            for(int j=0;j<8;++j) {
                const FVector A=Corners[j],B=Corners[(j+1)%8],Z(0,0,3.);
                const FVector Peak(19.,-9.,129.),Foot(-14.,24.,-102.);
                QuadPK(Chunk,A,B,Peak,Peak,FColor(57,65,99));
                QuadPK(Chunk,B-Z,A-Z,Foot,Foot,FColor(29,26,48));
                QuadPK(Seam,A,A-Z,B-Z,B,Side>0?FColor(129,16,255):FColor(255,74,9));
            }
            Rock.Shard->SetProcMeshSection(0,Chunk);Rock.Shard->SetMaterial(0,Mat(TEXT("Shell")));
            Rock.Shard->SetProcMeshSection(1,Seam);Rock.Shard->SetMaterial(1,Mat(TEXT("Glow"),nullptr,1.26f));
        }
    } else {
        for(double S=0;S<Race.length-12.;S+=33.) {
            const bool Haunted=StreetFX->MapId==7;
            const int Side=(LampS.Num()/(Haunted?2:1))%2?-1:1;
            const bool Skip=Haunted&&LampS.Num()%2;
            LampS.Add(S);
            double Offset=0.,Height=0.;
            const bool Clear=!Skip&&RoofPK(Ceilings,S,Race.length)<=.01&&
                Race.surfaces.LampSite(S,Side,Race.Sample(S).halfWidth,Offset,Height);
            auto Pole=Race.Sample(S,Offset);
            Pole.z+=Height;
            StreetFX->PolePoses.Add(Pole);
            StreetFX->Sides.Add(Clear?Side:0);
        }
    }
    if(StreetFX->MapId==9) {
        // Valley haze stays behind the left guardrail. The two soft bands
        // follow elevation, even through bends and when viewed in reverse.
        // Shared world geometry avoids camera-relative fog on split screen.
        constexpr int ValleyStepsPK=384;
        auto* ValleyMatPK=Mat(TEXT("Haze"),nullptr,.48f);
        for(int BlockPK=0;BlockPK<ValleyStepsPK;BlockPK+=32) {
            FProcMeshSection ValleyPK;
            for(int LayerPK=0;LayerPK<2;++LayerPK) {
                auto BandPK=[&](int J) {
                    const double PhasePK=2.*UE_PI*(J%ValleyStepsPK)/ValleyStepsPK;
                    const double AtPK=Race.length*(J%ValleyStepsPK)/ValleyStepsPK;
                    const double SidePK=(LayerPK?-24.:-14.2)+1.05*FMath::Cos(PhasePK*11.);
                    const double HeightPK=(LayerPK?2.55:1.12)+1.32*FMath::Sin(PhasePK*8.+LayerPK)+.58*FMath::Sin(PhasePK*19.);
                    return PK::Position(Race.Sample(AtPK,SidePK),Surface+HeightPK);
                };
                for(int J=BlockPK;J<BlockPK+32;++J) {
                    const FVector L=BandPK(J),R=BandPK(J+1);
                    const FVector UpPK(0.,0.,LayerPK?1430.:665.);
                    const FColor MistPK(53,84,105,LayerPK?55:43);
                    QuadPK(ValleyPK,L,R,R+UpPK,L+UpPK,MistPK,0,1,0);
                    QuadPK(ValleyPK,L,R,R-UpPK,L-UpPK,MistPK,0,1,0);
                }
            }
            auto* BankPK=Piece();
            BankPK->SetProcMeshSection(0,ValleyPK);
            BankPK->SetMaterial(0,ValleyMatPK);
        }
    }
    if(StreetFX->MapId==7) {
        // Ground mist rolls across the planks in the gaps between lamps.
        // Several soft lobes share a single mesh section per bank.
        FProcMeshSection Bank;
        for(int k=0;k<4;++k) {
            const FVector Base(-66.*k,83.*k-105.,35.+(k%2)*31.);
            auto Rim=[&](int n,double R) {
                const double T=n*UE_PI/10.;
                return Base+FVector((k%2?1.:-1.)*64.*FMath::Cos(T)*R,243.*FMath::Cos(T)*R,51.*FMath::Sin(T)*R);
            };
            for(int j=0;j<20;++j) {
                QuadPK(Bank,Rim(j,.01),Rim(j+1,.01),Rim(j+1,1.),Rim(j,1.),FColor(103,179,157,40),0,1,0);
            }
        }
        for(int i=0;i<7;++i) {
            auto* Wisp=Piece();
            Wisp->SetProcMeshSection(0,Bank);Wisp->SetMaterial(0,Mat(TEXT("Haze"),nullptr,.33f));
            Wisp->SetVisibility(false);StreetFX->Wisps.Add(Wisp);
        }
    }
    if((CoursePK())==3) {
        FProcMeshSection Backdrop,WoodlandPK;
        RidgesPK(Backdrop,WoodlandPK);
        auto* Ridges=Piece();
        Ridges->SetProcMeshSection(0,Backdrop);
        Ridges->SetMaterial(0,Mat(TEXT("Glow"),nullptr,.18f));
        // Do not inherit the 420 m per-road-block cutoff.
        Ridges->SetCullDistance(0.f);
        if(auto* TreesPK=LoadObject<UTexture2D>(nullptr,TEXT("/Game/PKGenerated/Surface/T_Chorros_11.T_Chorros_11"))) {
            Pins.Add(TreesPK);
            Ridges->SetProcMeshSection(1,WoodlandPK);
            Ridges->SetMaterial(1,Mat(TEXT("Cutout"),TreesPK,.65f));
        }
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
    if(!Race.surfaces.Patches().empty()) {
        FProcMeshSection Deck,Skirt,PaintMark;
        DrawSpursPK(Race,Deck,Skirt,PaintMark);
        if(!Deck.ProcIndexBuffer.IsEmpty()) {
            auto* Extension=Piece();
            CollisionPK(Extension);
            Deck.bEnableCollision=true;
            Extension->SetProcMeshSection(0,Deck);Extension->SetMaterial(0,Mat(TEXT("Road")));
            if(!Skirt.ProcIndexBuffer.IsEmpty()) {
                Extension->SetProcMeshSection(1,Skirt);Extension->SetMaterial(1,Mat(TEXT("Shell")));
            }
            if(!PaintMark.ProcIndexBuffer.IsEmpty()) {
                Extension->SetProcMeshSection(2,PaintMark);
                Extension->SetMaterial(2,Mat(TEXT("Glow"),nullptr,1.16f));
            }
        }
    }
    const int Count=FMath::CeilToInt(Race.length/1.65);
    const double Span=Race.length/Count;
    const bool City=(CoursePK())==0;
    const bool Viaduct=(CoursePK())==3;
    double NextPier=1500.;
    for(int Block=0;Block<Count;Block+=70) {
        FProcMeshSection Road,Edge,Line,Supports;
        for(int i=Block;i<FMath::Min(Count,Block+70);++i) {
            // Neither paint nor asphalt should span a real drop.
            double From=i*Span,To=(i+1)*Span;
            const bool BeginRoad=Race.surfaces.Road(From),EndRoad=Race.surfaces.Road(To);
            if(!BeginRoad&&!EndRoad)continue;
            if(BeginRoad!=EndRoad) {
                double Left=From,Right=To;
                for(int ProbeIndex=0;ProbeIndex<14;++ProbeIndex) {
                    const double MidS=(Left+Right)*.5;
                    if(Race.surfaces.Road(MidS)==BeginRoad)Left=MidS;else Right=MidS;
                }
                if(BeginRoad)To=Left;else From=Right;
                if(To-From<.001)continue;
            }
            const auto A=Race.Sample(From),B=Race.Sample(To);
            // Apply the same transverse profile to every strip vertex and
            // pavement marking. The lane width remains a horizontal measure.
            const double Z0=Race.surfaces.Raise(From,0.),Z1=Race.surfaces.Raise(To,0.);
            const auto L=PK::Position(A,Surface+Z0),R=PK::Position(B,Surface+Z1);
            FVector RA=PK::Facing(A).RotateVector(FVector::RightVector)*100.;
            FVector RB=PK::Facing(B).RotateVector(FVector::RightVector)*100.;
            RA.Z=100.*(Race.surfaces.Raise(From,A.halfWidth)-Z0)/A.halfWidth;
            RB.Z=100.*(Race.surfaces.Raise(To,B.halfWidth)-Z1)/B.halfWidth;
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
                    if(!Race.surfaces.Furniture(From,Side))continue;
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
                        const FVector ArrowDir=Face*(Bend>0.?1.:-1.);
                        for(int Half:{-1,1}) {
                            const FVector Tip=Center+ArrowDir*33.,Tail=Center-ArrowDir*8.+Up*(Half*41.);
                            QuadPK(Line,Tip,Tip-ArrowDir*27.,Tail-ArrowDir*27.,Tail,FColor(255,161,35));
                        }
                    } else {
                        const FVector M=Mid-Right*(Side*5.)-Forward*5.;
                        QuadPK(Line,M-Face*9.,M+Face*9.,M+Face*9.+Up*27.,M-Face*9.+Up*27.,
                               Side>0?FColor(245,81,33):FColor(224,235,246));
                    }
                }
            }
            float S0=float(From*.16),S1=float(To*.16);
            RoadLightPK(Road,L,R,RA*A.halfWidth,RB*B.halfWidth,S0,S1,From,To,
                        Race,StreetFX->Sides,StreetFX->PolePoses,Ceilings,StreetFX->Wet,StreetFX->MapId==7);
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
                const FVector P=L+RA*(Side*A.halfWidth),Q=R+RB*(Side*B.halfWidth);
                const FVector Up(0,0,1.1);
                // A narrow painted line replaces the continuous parapet. Only
                // short guarded bends have amber paint. The deck still has depth.
                const bool DropPK=Race.surfaces.Cliff((From+To)*.5,Side);
                const bool Guard=!DropPK&&Race.surfaces.Wall((From+To)*.5,Side);
                if(Guard && StreetFX->MapId!=9) {
                    // Low double-fold steel rail with amber reflectors. The bottom
                    // gap leaves the shoulder and the line visible from the cockpit.
                    const FVector BasePK=P+RA*(Side*.045),EndPK=Q+RB*(Side*.045);
                    const FVector H0PK(0.,0.,27.),H1PK(0.,0.,52.),H2PK(0.,0.,59.);
                    QuadPK(Edge,BasePK+H0PK,EndPK+H0PK,EndPK+H1PK,BasePK+H1PK,FColor(68,84,96));
                    QuadPK(Edge,BasePK+H1PK,EndPK+H1PK,EndPK+H2PK,BasePK+H2PK,FColor(141,157,166));
                    QuadPK(Edge,BasePK+H2PK,EndPK+H2PK,EndPK+H2PK+RB*(Side*.12),BasePK+H2PK+RA*(Side*.12),FColor(105,118,133));
                    const auto StrutPK=(EndPK-BasePK).GetSafeNormal()*10.;
                    if(i%2==0) {
                        QuadPK(Edge,BasePK,BasePK+StrutPK,BasePK+StrutPK+H0PK,BasePK+H0PK,FColor(71,79,85));
                        const FVector MarkerPK=BasePK+H0PK+FVector(0.,0.,6.)-RA*(Side*.018);
                        QuadPK(Line,MarkerPK,MarkerPK+StrutPK*2.,MarkerPK+StrutPK*2.+Up*12.,MarkerPK+Up*12.,FColor(242,133,29));
                    }
                }
                const double PaintWidth=DropPK?.32:Guard?.19:.105;
                const FVector Down(0.,0.,Viaduct?106.:32.);
                QuadPK(Edge,P,Q,Q-Down,P-Down,FColor(13,14,18));
                if(!DropPK||i%4!=3)QuadPK(Line,P+Up,P-RA*(Side*PaintWidth)+Up,Q-RB*(Side*PaintWidth)+Up,Q+Up,
                       DropPK?(i%2?FColor(255,40,20):FColor(255,172,28)):Guard?(i%2?FColor(232,124,27):FColor(49,39,28)):FColor(74,80,86));
            }
            if((i%6==1||i%6==2)&&StreetFX->MapId!=7) {
                const bool ThreeLanesPK=StreetFX->MapId==9;
                const int Extra=StreetFX->MapId==8||ThreeLanesPK?1:0;
                for(int Lane=-Extra;Lane<=Extra;++Lane) {
                    if(ThreeLanesPK&&Lane==0)continue;
                    const double StripePK=Lane*(ThreeLanesPK?1./3.:.5);
                    const FVector X=L+RA*(StripePK*A.halfWidth)+FVector(0,0,1.5);
                    const FVector Y=R+RB*(StripePK*B.halfWidth)+FVector(0,0,1.5);
                    QuadPK(Line,X+RA*.056,X-RA*.056,Y-RB*.056,Y+RB*.056,
                        ThreeLanesPK&&Lane<0?FColor(229,163,40):FColor(113,125,136));
                }
            }
            if(i==0)for(int y=0;y<2;++y)for(int x=0;x<22;++x) {
                auto P=L+RA*(A.halfWidth*(1.-x/11.))+FVector(0,0,3)+PK::Facing(A).Vector()*(60.*y);
                auto Q=P-RA*(A.halfWidth/11.);
                FVector Offset=PK::Facing(A).Vector()*60.;
                QuadPK(Line,P,Q,Q+Offset,P+Offset,((x+y)%2)?FColor(235,235,250):FColor(8,9,18));
            }
        }
        if(Road.ProcIndexBuffer.IsEmpty())continue;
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
    Moon->SetIntensity(Racing?(StreetFX->MapId==7?.29f:StreetFX->MapId==6?.49f:.387f):1.48f);
    Moon->SetLightColor(FLinearColor(.54f,.69f,1.f));Moon->SetWorldRotation(FRotator(-53.,54.,0.));Moon->RegisterComponent();
    const int Pool=Racing?(LampS.IsEmpty()?0:6):4;
    for(int i=0;i<Pool;++i) {
        auto* L=NewObject<UPointLightComponent>(Stage.Get());
        L->SetupAttachment(Stage->GetRootComponent()); L->SetMobility(EComponentMobility::Movable);
        L->SetCastShadows(false);L->SetAttenuationRadius(Racing?1390.f:750.f);
        // Explicit units avoid project-default changes between editor and cook.
        L->SetIntensityUnits(ELightUnits::Candelas);
        L->SetIntensity(Racing?87.f:21.f);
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
    // Density in the far field is independent of quality so that the
    // missing valley beyond the canyon and distant seams stay obscured.
    struct FFogPK {
        float Density,Ceiling,StartCM;
        FLinearColor Tint;
    };
    static const FFogPK Profiles[]={
        {.067f,.78f,2160.f,{.010f,.015f,.030f}}, // Chavoltepec
        {.089f,.84f,1730.f,{.014f,.016f,.033f}}, // Castillo
        {.125f,.92f,1260.f,{.013f,.021f,.035f}}, // Rocky Pass
        {.129f,.94f,1270.f,{.008f,.012f,.022f}}, // Cañón
        {.065f,.75f,1880.f,{.013f,.012f,.028f}}, // Galaxy
        {.159f,.93f, 960.f,{.017f,.026f,.045f}}, // Polvito
        {.089f,.83f,1580.f,{.013f,.008f,.032f}}, // Meteoro
        {.322f,.98f, 730.f,{.011f,.033f,.033f}}, // Banshee
        {.131f,.92f,1390.f,{.015f,.021f,.039f}}, // Turnpike
        {.147f,.91f,1430.f,{.015f,.026f,.035f}}, // Chorros
        {.082f,.77f,1750.f,{.058f,.032f,.027f}}, // Kalimari
        {.129f,.89f,1560.f,{.022f,.030f,.046f}}  // London
    };
    static_assert(UE_ARRAY_COUNT(Profiles)==UE_ARRAY_COUNT(PK::Maps));
    const auto& Profile=Profiles[StreetFX->MapId];
    Fog->SetFogDensity(Profile.Density);
    Fog->SetFogHeightFalloff(.005f);
    Fog->SetFogMaxOpacity(Profile.Ceiling);
    Fog->SetStartDistance(Profile.StartCM);
    Fog->SetFogInscatteringColor(Profile.Tint);
    // Two reused spotlights for the nearest opponents. Bright lenses are
    // visible on all cars, including those outside the local lighting budget.
    for(auto*& Beam:StreetFX->RivalBeam) {
        Beam=NewObject<USpotLightComponent>(Stage.Get());
        Beam->SetupAttachment(Stage->GetRootComponent());Beam->SetMobility(EComponentMobility::Movable);
        Beam->SetCastShadows(false);Beam->SetAttenuationRadius(1170.f);
        Beam->SetInnerConeAngle(11.f);Beam->SetOuterConeAngle(26.f);
        Beam->SetIntensityUnits(ELightUnits::Candelas);Beam->SetIntensity(59.f);
        Beam->SetVisibility(false);Beam->RegisterComponent();
    }
    // Only a short stretch of lamps needs real geometry and gradients at one time.
    if(LampS.IsEmpty())return;
    for(int i=0;i<14;++i) {
        auto* P=Model(TEXT("Farola"),TEXT("Shell"));
        MountPK(P);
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
    for(int i=0;i<Lights.Num();++i)Lights[i]->SetVisibility(i<(Page==EPKPage::Garage?GraphicsPK+2:LightCountPK(GraphicsPK)));
    for(int i=0;i<Posts.Num();++i) {
        Posts[i]->SetVisibility(i<PostCountPK(GraphicsPK));
        Halos[i]->SetVisibility(i<GraphicsPK*2);
    }
    for(auto& Pair:Mats)if(Pair.Key.StartsWith(TEXT("Road"))||Pair.Key.StartsWith(TEXT("Shell")))
        Pair.Value->SetScalarParameterValue(TEXT("ProbeScale"),Pair.Key.StartsWith(TEXT("Road"))?
            (StreetFX&&StreetFX->Wet?.22f:.12f):.043f);
}
void APKDriver::TokensView() {
    const auto Pass=EstablishPK(CoursePK(),IntroLeft);
    const double S=IntroLeft>1.f?FMath::Lerp(Pass.Start,Pass.End,PassTimePK(IntroLeft)):Race.cars[LocalSlot].distance;
    if(Race.train.enabled) {
        for(int J=0;J<StreetFX->Freight.Num();++J) {
            const auto TrainPK=pk::rail::Sample(Race.train.lead-J*pk::Race::TrainState::Spacing);
            const pk::Pose EnginePK{TrainPK.x,TrainPK.y,TrainPK.z,TrainPK.yaw,0.,0.};
            StreetFX->Freight[J]->SetWorldLocationAndRotation(PK::Position(EnginePK),PK::Facing(EnginePK));
        }
        for(int K=0;K<2;++K)for(int PhasePK=0;PhasePK<2;++PhasePK) {
            auto* SignalPK=StreetFX->Flashers[K][PhasePK];
            if(SignalPK)SignalPK->SetVisibility(Race.train.Warn(K)&&PhasePK==(int(Race.time*4.)%2));
        }
    }
    for(int i=0;i<StreetFX->TrafficBodies.Num();++i) {
        auto* RoadUser=StreetFX->TrafficBodies[i];
        if(size_t(i)>=Race.traffic.size()){RoadUser->SetVisibility(false);continue;}
        const auto& Obstacle=Race.traffic[i];
        const bool RockPK=Obstacle.model==4;
        // Keep both fragments visible throughout their descent on every preset.
        const double Reach=RockPK?225.:105.+GraphicsPK*35.;
        const auto& SlidePK=Race.rockSlide;
        const double FallAgePK=RockPK?SlidePK.Elapsed(Obstacle):0.;
        if(RockPK&&FallAgePK<0.) { RoadUser->SetVisibility(false);continue; }
        const double FallPK=RockPK?FMath::Clamp(FallAgePK/pk::Race::RockSlide::FallSeconds,0.,1.):1.;
        const double SidePK=RockPK?FMath::Lerp(9.2,Obstacle.lateral,FallPK):Obstacle.lateral;
        const auto Pose=Race.Sample(Obstacle.distance,SidePK);
        const auto InView=[&](double Origin,const APKDriver& Viewer) {
            const double Ahead=PKWrap(Obstacle.distance-Origin+Race.length*.5,Race.length)-Race.length*.5;
            if(FMath::Abs(Ahead)>Reach)return false;
            if(IntroLeft>1.f||Obstacle.model<1||FMath::Abs(Ahead)>16.)return true;
            // Test the actual chase arm in vehicle coordinates. After turning
            // off the racing line, progress alone no longer describes "behind".
            const auto DriverPose=Race.CarPose(Viewer.LocalSlot);
            const bool Rear=Viewer.LookBack&&IntroLeft<=0.f&&Race.countdown<=0.&&
                            !Race.cars[Viewer.LocalSlot].dismounted;
            const double Heading=FMath::DegreesToRadians(Viewer.ViewRotationPK.Yaw);
            const double DX=Pose.x-DriverPose.x,DY=Pose.y-DriverPose.y;
            const double Behind=(Rear?1.:-1.)*(DX*FMath::Cos(Heading)+DY*FMath::Sin(Heading));
            const double Across=DY*FMath::Cos(Heading)-DX*FMath::Sin(Heading);
            const double Sin=FMath::Abs(FMath::Sin(Pose.yaw-Heading));
            const double Cos=FMath::Abs(FMath::Cos(Pose.yaw-Heading));
            const bool Blocks=Behind>0.&&Behind<5.85+.5*(Obstacle.length*Cos+Obstacle.width*Sin)&&
                FMath::Abs(Across)<.5*(Obstacle.width*Cos+Obstacle.length*Sin)+.18&&
                DriverPose.z<Pose.z+(Obstacle.model==3?2.75:1.8);
            return !Blocks;
        };
        bool Draw=InView(S,*this);
        if(!Draw&&Partner&&Partner->LocalSlot>=0&&Partner->LocalSlot<pk::Drivers&&Partner->LocalSlot!=LocalSlot) {
            const auto& Second=Race.cars[Partner->LocalSlot];
            Draw=InView(Second.distance,*Partner.Get());
        }
        Draw=Draw&&(RockPK||Obstacle.cooldown<=0.);
        if(RoadUser->IsVisible()!=Draw)RoadUser->SetVisibility(Draw);
        if(!Draw)continue;
        auto FacingPK=PK::Facing(Pose);
        double LiftPK=0.;
        if(Obstacle.speed<0.||(Race.chorros&&!RockPK&&Obstacle.model>0&&Obstacle.lateral<0.)) FacingPK.Yaw+=180.;
        if(RockPK) {
            const double BouncePK=FMath::Clamp((FallAgePK-pk::Race::RockSlide::FallSeconds)/.31,0.,1.);
            LiftPK=9.4*(1.-FallPK*FallPK)+1.27*BouncePK*(1.-BouncePK);
            const bool CentrePK=Obstacle.lateral<2.;
            RoadUser->SetWorldScale3D(FVector(Obstacle.length/3.50,Obstacle.width/3.30,(CentrePK?2.75:3.05)/2.12));
            FacingPK.Yaw+=(CentrePK?180.:0.)+12.*FMath::Sin(SlidePK.roll);
            FacingPK.Roll+=(1.-FallPK)*318.;
            if(RoadUser->GetNumSections()>0)
                RoadUser->SetMeshSectionVisible(RoadUser->GetNumSections()-1,Obstacle.cooldown<=0.);
        }
        RoadUser->SetWorldLocationAndRotation(PK::Position(Pose,Surface+.012+LiftPK),FacingPK);
    }
    for(auto& B:StreetFX->Blasts)if(B.Core) {
        const double T=(Race.time+StreetFX->ResultSeconds-B.Time)/.61;
        if(T>=1.||T<0.) {
            B.Core->SetVisibility(false);B.Wave->SetVisibility(false);B.Flash->SetVisibility(false);
            continue;
        }
        B.Flash->SetVisibility(!Low&&T<.56);
        B.Flash->SetIntensity(float(161.*(1.-EasePK(T/.56))));
        const double Radius=pk::PineappleRadius*EasePK((T+.21)/.82);
        B.Wave->SetWorldScale3D(FVector(Radius,Radius,.95+.66*FMath::Sin(UE_PI*T)));
        const double Scale=(1.17+1.41*EasePK(T/.26))*(1.-EasePK((T-.47)/.53));
        B.Core->SetWorldScale3D(FVector(Scale));
        B.Core->SetWorldLocationAndRotation(B.Center+FVector(0.,0.,74.+T*93.),B.Rotation+FRotator(21.*T,145.*T,0.));
    }
    for(int i=0;i<Tokens.Num();++i) {
        const auto& T=Race.pickups[i];auto* P=Tokens[i];
        const double Ahead=PKWrap(T.distance-S,Race.length);
        bool Active=Ahead<(88.+GraphicsPK*24.)||Ahead>Race.length-(LookBack?130.:21.);
        for(int Slot=0;Slot<pk::Drivers&&!Active;++Slot)if(Slot!=LocalSlot&&StreetFX->Views[Slot].Active) {
            const double Gap=PKWrap(T.distance-Race.cars[Slot].distance,Race.length);
            Active=Gap<(88.+GraphicsPK*24.)||Gap>Race.length-130.;
        }
        Active=Active&&T.cooldown<=0;
        if(P->IsVisible()!=Active)P->SetVisibility(Active);
        if(!Active)continue;
        auto Pose=Race.Sample(T.distance,T.lateral);
        const auto Ground=FloorPK(Race,Pose,T.distance,T.lateral);
        if(Ground.solid)Pose.z=Ground.z;
        auto Dir=FloorRotationPK(Ground,Pose,Pose.yaw);
        const bool IsPad=T.kind==pk::PickupKind::Pad;
        const bool Barrel=T.kind==pk::PickupKind::Box;
        const double Idle=Clock*3.38+i*.75;
        const double Height=IsPad?.215:(Barrel?1.025:1.12)+(Barrel?.136:.095)*FMath::Sin(Idle);
        if(Barrel) {
            Dir.Yaw+=Clock*48.+i*32.;
            Dir.Roll=5.*FMath::Cos(Idle);Dir.Pitch+=4.*FMath::Sin(Idle*.67);
        } else if(!IsPad)Dir.Yaw+=Clock*72.+i*51.;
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
        auto Pose=Race.ShotPose(Shot);
        const auto Ground=FloorPK(Race,Pose,Shot.distance,Shot.lateral);
        if(Ground.solid&&!Shot.released&&!Shot.aimed)Pose.z=Ground.z;
        const auto GroundDirPK=FloorRotationPK(Ground,Pose,Pose.yaw);
        auto Dir=Shot.airborne?PK::Facing(Pose):GroundDirPK;
        const bool Drop=Shot.item==pk::Item::Pina&&Shot.speed==0.;
        // Keep the real silhouette clear of the glow and in the chase camera.
        // During wind-up it rises over the driver's right shoulder.
        const double Lift=Wand?0.:1.-EasePK((Shot.age-.19)/(Drop?.22:.32));
        const double DrawUp=EasePK(Shot.age/.14);
        const double Height=Shot.item==pk::Item::Torta?pk::TortaHeight(Shot):(Wand?1.25:(Drop?.74:.93))+.055*FMath::Sin(Shot.age*16.)+Lift*(.83+.50*DrawUp);
        const FVector Origin=PK::Position(Pose,Height)+Dir.RotateVector(FVector(0.,Lift*49.*(1.-DrawUp),0.));
        auto FootprintPK=Pose;
        FootprintPK.z=Ground.z;
        ShotGlows[i]->SetWorldLocationAndRotation(PK::Position(FootprintPK,Surface+.065),GroundDirPK);
        const double Glow=1.+.09*FMath::Sin(Shot.age*24.);
        ShotGlows[i]->SetWorldScale3D(FVector(Glow));
        ShotGlows[i]->SetVisibility(Ground.solid);
        Dir.Yaw+=FMath::RadiansToDegrees(FMath::Atan2(Shot.lateralSpeed,Shot.speed));
        if(Shot.speed<0.)Dir.Pitch=-Dir.Pitch;
        ShotRibbonsPK[i]->SetVisibility(!Drop&&(Wand||Shot.age>=.20));
        ShotRibbonsPK[i]->SetWorldLocationAndRotation(Origin,Dir);
        ShotRibbonsPK[i]->SetWorldScale3D(FVector(.36+FMath::Min(1.,FMath::Abs(Shot.speed)/65.),1.,1.));
        if(Wand)Dir.Roll+=Shot.age*460.;
        else if(Shot.item==pk::Item::Torta){Dir.Roll+=18.*FMath::Sin(Shot.age*7.);Dir.Yaw+=Shot.age*75.;}
        else {Dir.Yaw+=Shot.age*(Drop?90.:335.);Dir.Roll+=14.*FMath::Sin(Shot.age*17.);}
        Missiles[i]->SetWorldScale3D(FVector(Wand?1.34:Shot.item==pk::Item::Torta?2.1:(Drop?1.48:1.77)));
        Missiles[i]->SetWorldLocationAndRotation(Origin,Dir);Missiles[i]->SetVisibility(true);
    }
    for(int i=LiveShots;i<Missiles.Num();++i){
        Missiles[i]->SetVisibility(false);ShotGlows[i]->SetVisibility(false);ShotRibbonsPK[i]->SetVisibility(false);
    }
    if(StreetFX->MapId==6) {
        for(auto* Accent:StreetFX->Beacons)
            Accent->SetScalarParameterValue(TEXT("PKV6Energy"),float(.55+.19*FMath::Sin(Clock*1.7f)));
        for(const auto& Rock:StreetFX->Debris) {
            const double A=Clock*.35+Rock.Phase;
            const FVector Shift(180.*FMath::Cos(A),95.*FMath::Sin(A),63.*FMath::Sin(A*2.));
            Rock.Shard->SetWorldLocationAndRotation(Rock.Home+Shift,FRotator(19.*A,43.*A,37.*A));
        }
    }
    for(int i=0;i<StreetFX->Wisps.Num();++i) {
        auto* Wisp=StreetFX->Wisps[i];
        if(Low){Wisp->SetVisibility(false);continue;}
        const int Count=FMath::Max(1,int(FMath::RoundToInt(Race.length/42.)));
        const double Spacing=Race.length/Count;
        const int Index=(FMath::RoundToInt(PKWrap(S,Race.length)/Spacing)+i-3+Count)%Count;
        const double PositionS=Index*Spacing;
        const double Phase=Clock*.45+Index*2.2;
        const double Offset=(Index%2?1.:-1.)*(3.25+1.4*FMath::Sin(Phase));
        auto Pose=Race.Sample(PositionS,Offset);
        const auto Ground=FloorPK(Race,Pose,PositionS,Offset);
        if(Ground.solid)Pose.z=Ground.z;
        const double D=FMath::Abs(PKWrap(PositionS-S+Race.length*.5,Race.length)-Race.length*.5);
        const double Fade=(1.-EasePK((D-71.)/57.))*EasePK((D-2.)/9.);
        Wisp->SetVisibility(Fade>.01);
        if(Fade>.01) {
            Wisp->SetWorldLocationAndRotation(PK::Position(Pose,Surface+.17+.13*FMath::Cos(Phase)),PK::Facing(Pose));
            Wisp->SetWorldScale3D(FVector(1.,Fade*(1.+.13*FMath::Cos(Phase)),Fade));
        }
    }
    const int Total=LampS.Num();if(Total<1)return;
    const int Mid=FMath::RoundToInt(PKWrap(S,Race.length)/33.);
    for(int i=0;i<Posts.Num();++i) {
        if(i>=PostCountPK(GraphicsPK))continue;
        const int Index=(Mid+(i%2?-(i+1)/2:i/2)+Total*2)%Total;
        const int Side=StreetFX->Sides[Index];
        Posts[i]->SetVisibility(Side!=0);
        Halos[i]->SetVisibility(Side!=0&&i<GraphicsPK*2);
        if(Lights.IsValidIndex(i))Lights[i]->SetVisibility(Side!=0&&i<LightCountPK(GraphicsPK));
        if(!Side)continue;
        const auto& P=StreetFX->PolePoses[Index];
        const auto Dir=PoleDirPK(P,Side);
        const auto V=PoleBasePK(P,Side);
        Posts[i]->SetWorldLocationAndRotation(V,Dir);
        const FLinearColor Hue=StreetHuePK(Side,StreetFX->MapId==7);
        if(LampSides[i]!=Side){
            auto* Halo=Mat(TEXT("Haze"),nullptr,Side==1?1.40f:1.42f);
            Halo->SetVectorParameterValue(TEXT("Tint"),Hue);
            Halos[i]->SetMaterial(0,Halo);LampSides[i]=Side;
        }
        if(Lights.IsValidIndex(i)) {
            Lights[i]->SetWorldLocation(V+Dir.Vector()*110.+FVector(0,0,310));
            Lights[i]->SetLightColor(Hue);
            if(StreetFX->MapId==7) {
                const float PhasePK=Clock*2.8f+Index*1.4f;
                Lights[i]->SetIntensity(53.f+14.f*FMath::Sin(PhasePK)+4.f*FMath::Sin(PhasePK*3.6f));
            }
        }
    }
}
void APKDriver::WeatherPK(const FVector& Eye,const FRotator& Aim,double Cover,APKDriver& Viewer) {
    // This object owns Stage for both views. The secondary controller never
    // constructs a second world or borrows the primary player's camera.
    auto& Layer=StreetFX->Views[Viewer.LocalSlot];
    Layer.Active=true;
    const auto& Me=Race.cars[Viewer.LocalSlot];
    const bool Rainy=StreetFX->Wet;
    auto& PP=Viewer.Cam->GetCameraComponent()->PostProcessSettings;
    PP.bOverride_ScreenSpaceReflectionIntensity=true;
    PP.ScreenSpaceReflectionIntensity=GraphicsPK==0?0.f:(Rainy?44.f+14.f*GraphicsPK:20.f+6.f*GraphicsPK);
    PP.bOverride_ScreenSpaceReflectionQuality=true;
    PP.ScreenSpaceReflectionQuality=15.f+20.f*GraphicsPK;
    PP.bOverride_ScreenSpaceReflectionMaxRoughness=true;
    PP.ScreenSpaceReflectionMaxRoughness=Rainy?.52f:.36f;
    PP.bOverride_VignetteIntensity=true;PP.VignetteIntensity=StreetFX->MapId==7?.43f:.28f;
    PP.bOverride_BloomIntensity=true;PP.BloomIntensity=.18f+.054f*GraphicsPK;
    PP.bOverride_AmbientOcclusionIntensity=true;PP.AmbientOcclusionIntensity=GraphicsPK==0?0.f:.26f+.145f*GraphicsPK;
    PP.bOverride_AmbientOcclusionRadius=true;PP.AmbientOcclusionRadius=87.f;
    PP.bOverride_AutoExposureBias=true;PP.AutoExposureBias=-.16f;
    if(!Layer.Headlamp) {
        auto* RearBeam=NewObject<UPointLightComponent>(Stage.Get());
        RearBeam->SetupAttachment(Stage->GetRootComponent());
        RearBeam->SetMobility(EComponentMobility::Movable);RearBeam->SetCastShadows(false);
        RearBeam->SetIntensityUnits(ELightUnits::Candelas);RearBeam->SetAttenuationRadius(250.f);
        RearBeam->SetVisibility(false);RearBeam->RegisterComponent();Layer.Exhaust=RearBeam;
        auto* L=NewObject<USpotLightComponent>(Stage.Get());
        L->SetupAttachment(Stage->GetRootComponent());L->SetMobility(EComponentMobility::Movable);
        L->SetCastShadows(false);L->SetAttenuationRadius(2200.f);
        L->SetInnerConeAngle(14.f);L->SetOuterConeAngle(31.f);
        L->SetIntensityUnits(ELightUnits::Candelas);
        L->SetLightColor(BeamColorPK(Cars[Viewer.LocalSlot]));L->SetIntensity(197.f);
        L->RegisterComponent();Layer.Headlamp=L;
    }
    const auto* Chassis=Bodies[Viewer.LocalSlot];
    auto Bearing=Chassis->GetComponentRotation();
    const double Mini=pk::MiniScale(Me);
    const FVector Nose=BeamOriginPK(Chassis,Cars[Viewer.LocalSlot]);
    Layer.Headlamp->SetIntensity(float(197.*Mini));
    Bearing.Pitch-=8.5;
    Layer.Headlamp->SetWorldLocationAndRotation(Nose,Bearing);
    Layer.Headlamp->SetVisibility(IntroLeft<=1.f&&!Me.dismounted);
    const bool Jet=Me.boost>0.;
    const bool Slide=Me.drifting&&Me.grounded&&Me.hop<.03;
    const bool Hot=GraphicsPK>=2&&IntroLeft<=1.f&&!Me.finished&&(Jet||Slide||Me.impact>.08);
    Layer.Exhaust->SetVisibility(Hot);
    if(Hot) {
        // Spill is shadowless and limited to local cars. Trail geometry is visible
        // on all eight vehicles, also on the lowest settings.
        const int Tier=FMath::Clamp(FMath::FloorToInt(Me.driftCharge),0,3);
        const bool Clash=Me.impact>.08;
        const FVector Local=Clash?FVector(0.,Me.contactSide*Me.build.width*72.,32.):FVector(-163.,0.,32.);
        Layer.Exhaust->SetWorldLocation(Chassis->GetComponentTransform().TransformPosition(Local));
        Layer.Exhaust->SetLightColor(Clash?FLinearColor(1.f,.24f,.02f):Jet?JetHuePK[StreetFX->FirePK[Viewer.LocalSlot].charge.jet]:DriftHuePK[Tier]);
        Layer.Exhaust->SetIntensity(float((Clash?9.:Jet?6.8:3.6)*Mini*(.89+.11*FMath::Sin(Clock*33.f))));
    }
    if(Rainy) {
        if(Viewer.LocalSlot==LocalSlot&&RainPK)RainPK->SetVolumeMultiplier(.22f*FXGainPK()*(1.f-.86f*float(Cover)));
        // Repeating volumes. Each layer is a single draw section, not a
        // particle component per drop. Keep the world vertical on inclines.
        const int RainLayerCount=GraphicsPK>=4?3:GraphicsPK>=2?2:1;
        for(int Index=0;Index<3;++Index) {
            auto*& Rain=Layer.Rain[Index];
            if(Index>=RainLayerCount) {
                if(Rain)Rain->SetVisibility(false);
                continue;
            }
            if(!Rain) {
                FRandomStream Random(7019+Index*93+Viewer.LocalSlot*283);
                FProcMeshSection Drops;
                for(int j=0;j<(Index==2?267:Index?421:358);++j) {
                    const double X=Index==2?Random.FRandRange(920.f,2350.f):Random.FRandRange(120.f,1670.f);
                    const double Y=Random.FRandRange(-1.03f,1.03f)*X;
                    const double Z=Random.FRandRange(-300.f,300.f);
                    const double Length=Random.FRandRange(13.f,34.f);
                    const FVector W(0.,.13+.00039*X,0.);
                    for(int K=0;K<2;++K) {
                        const FVector A(X,Y,Z+600.*K),B=A+FVector(Length*(Index?.35:.17),-2.,Length);
                        QuadPK(Drops,A-W,A+W,B+W*.32,B-W*.32,FColor(145,177,230,111),0,1,0);
                    }
                }
                Rain=Piece();Rain->SetCullDistance(2800.f);
                Rain->SetProcMeshSection(0,Drops);Rain->SetMaterial(0,Mat(TEXT("Haze"),nullptr,.83f));
            }
            Rain->SetVisibility(Cover<(Index?.27:.65));
            if(Rain->IsVisible()) {
                const double Fall=FMath::Fmod(Clock*(1070.+Index*240.),600.);
                const double A=Clock*(3.6+.6*Index)+Index;
                const auto Tilt=FRotator(0.,Aim.Yaw,0.);
                const FVector Drift(-28.*FMath::Sin(A),12.*FMath::Cos(.7*A),-Fall);
                Rain->SetWorldLocationAndRotation(Eye+Tilt.RotateVector(Drift),Tilt);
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
        L->SetIntensity(87.f);
        L->RegisterComponent();Layer.ExtraLight=L;
        for(int i=0;i<8;++i) {
            auto* Post=Model(TEXT("Farola"),TEXT("Shell"));
            MountPK(Post);
            Layer.ExtraPosts.Add(Post);
        }
    }
    for(int i=0;i<Layer.ExtraPosts.Num();++i) {
        const int Index=(Mid+(i%2?-(i+1)/2:i/2)+Total*2)%Total;
        const int Gap=(Index-Home+Total*2+Total/2)%Total-Total/2;
        const int Reach=PostCountPK(GraphicsPK)/2;
        const int Side=StreetFX->Sides[Index];
        const bool Need=Side!=0&&IntroLeft<=1.f&&(Gap>=Reach||Gap< -Reach)&&(!Low||i<5);
        auto* Post=Layer.ExtraPosts[i];
        Post->SetVisibility(Need);
        if(i==0)Layer.ExtraLight->SetVisibility(Side!=0&&IntroLeft<=1.f&&FMath::Abs(Gap)>2);
        if(!Side||(!Need&&i!=0))continue;
        const auto& P=StreetFX->PolePoses[Index];
        const auto Dir=PoleDirPK(P,Side);
        const auto V=PoleBasePK(P,Side);
        Post->SetWorldLocationAndRotation(V,Dir);
        if(i==0) {
            Layer.ExtraLight->SetWorldLocation(V+Dir.Vector()*110.+FVector(0,0,310));
            Layer.ExtraLight->SetLightColor(StreetHuePK(Side,StreetFX->MapId==7));
        }
    }
}

void APKDriver::View(float Dt) {
    if(!StreetFX||!StreetFX->Ready||Bodies.IsEmpty()||!Cam)return;
    if(Page==EPKPage::Garage) {
        const float Azimuth=32.f+FMath::Sin(Clock*.40f)*22.f;
        Bodies[0]->SetWorldLocationAndRotation(FVector(0,0,6),FRotator(0,Azimuth,0));
        const FVector Eye(490.,-235.,187.);
        const auto R=(FVector(0,0,PK::Vehicles[Vehicle].Stats.bike?86:70)-Eye).Rotation();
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
            if(Layer.Exhaust)Layer.Exhaust->DestroyComponent();
            for(auto* Part:Layer.ExtraPosts)Part->DestroyComponent();
            for(auto* Part:Layer.Rain)if(Part)Part->DestroyComponent();
            Layer=FPKStreetFX::FLayer{};
        }
    }
    const auto& Me=Race.cars[LocalSlot];
    const auto P=Race.CarPose(LocalSlot);
    const FVector Pos=PK::Position(P,Ride);
    const bool Scenic=IntroLeft>1.f;
    const int Other=Partner&&Partner->LocalSlot>=0&&Partner->LocalSlot<pk::Drivers?Partner->LocalSlot:LocalSlot;
    StreetFX->Views[Other].Active=true;
    const FVector OtherPos=PK::Position(Race.CarPose(Other),Ride);
    const double WheelStep=FMath::Clamp(Race.time-StreetFX->WheelTime,0.,.12);
    StreetFX->WheelTime=Race.time;
    for(int i=0;i<pk::Drivers;++i) {
        const auto& C=Race.cars[i];
        const double Running=1.-EasePK(C.finishAge/.27);
        const auto Pose=Race.CarPose(i);
        auto Dir=PK::Facing(Pose);
        auto* Body=Bodies[i];
        const double D=FMath::Min(FVector::Distance(PK::Position(Pose),Pos),FVector::Distance(PK::Position(Pose),OtherPos));
        const bool Local=i==LocalSlot||i==Other;
        const bool Reduced=!Local&&D>(1200.+GraphicsPK*735.+(Lod[i]?0.:520.));
        const bool Visible=!Scenic&&(Local||D<(9900.+GraphicsPK*3450.));
        auto& Rig=StreetFX->Axles[i];
        const bool ShowKartPK=Visible&&C.buddha<=0.;
        auto& FirePK=StreetFX->FirePK[i];
        FirePK.charge.Tick(C.drifting,C.driftCharge,C.boost>0.,C.boostItem!=pk::Item::None);
        if(Body->IsVisible()!=ShowKartPK) {
            Body->SetVisibility(ShowKartPK,true);
            if(ShowKartPK&&!Rig.Enabled)
                for(auto& Axle:Rig.Wheels)if(Axle.Mesh)Axle.Mesh->SetVisibility(false);
        }
        if(!Visible){
            Trails[i]->SetVisibility(false);
            UpdateVehicleFX(i,FVector::ZeroVector,Dir,false);
            continue;
        }
        if(Lod[i]!=Reduced){Lod[i]=Reduced;ShowPilot(i);}
        if(FirePK.lastJet!=FirePK.charge.jet) {
            FirePK.lastJet=FirePK.charge.jet;
            Trails[i]->SetMaterial(0,StreetFX->JetPaint[FirePK.lastJet]);
        }
        Trails[i]->SetVisibility(ShowKartPK&&!Race.done&&!C.finished&&C.boost>0);
        if(C.boost>0) {
            const double Pulse=FMath::Cos(Clock*34.+i);
            Trails[i]->SetRelativeScale3D(FVector(1.18+.18*Pulse,1.,1.+.12*Pulse));
        }
        Sparks[i]->SetVisibility(ShowKartPK&&!Race.done&&!C.dismounted&&C.grounded&&C.drifting&&C.hop<.03);
        if(Sparks[i]->IsVisible()) {
            FirePK.Tick(Sparks[i],Race.time,i,Reduced);
            const int Charge=FirePK.charge.stage;
            if(StreetFX->SparkLevel[i]!=Charge) {
                Sparks[i]->SetMaterial(0,StreetFX->SparkPaint[Charge]);
                Sparks[i]->SetMaterial(1,StreetFX->SparkGlow[Charge]);
                StreetFX->SparkLevel[i]=Charge;
            }
            Sparks[i]->SetRelativeScale3D(FVector(.52+.52*C.driftBlend+.21*Charge+.15*FMath::Sin(Clock*33.+i),
                C.build.bike?.37:1.,.84+.18*Charge+.26*FMath::Cos(Clock*46.+i)));
        }
        // CarPose already includes heading, sideslip and the visual drift yaw.
        // The animation of an item hit must never rotate the chase camera.
        Dir.Yaw+=FMath::RadiansToDegrees(C.hitSpin*Running);
        const double Impact=EnvelopePK(C.impact,.40)*Running;
        const double Recoil=FMath::Sin(C.impact*33.)*Impact;
        const double Throw=EnvelopePK(C.cast,.4)*Running;
        const double EndAgePK=C.finishAge;
        const double Win=C.finished?(C.place<=4?EasePK(EndAgePK/.30)*(.89+.11*FMath::Sin(EndAgePK*11.))*(1.-EasePK((EndAgePK-2.)/.52)):0.):
                         EnvelopePK(C.confirm,.55);
        const double Bow=C.finished&&C.place>4?EasePK(EndAgePK/.65)*(1.-EasePK((EndAgePK-2.)/.52)):0.;
        const double Stagger=C.stun>0.?FMath::Sin(C.stun*18.)*Running:0.;
        const auto LanePose=Race.Sample(C.distance);
        const auto Floor=FloorPK(Race,Pose,C.distance,C.lateral);
        const auto GroundDir=FloorRotationPK(Floor,LanePose,Pose.yaw+C.hitSpin*Running);
        auto Footprint=Pose;
        Footprint.z=Floor.solid?Floor.z:C.groundZ;
        UpdateVehicleFX(i,PK::Position(Footprint,Surface+.024),GroundDir,true);
        if(!Floor.solid||Pose.z<Footprint.z-.18||Pose.z>Footprint.z+6.)Blobs[i]->SetVisibility(false);
        const double Touch=C.grounded?1.:0.;
        Dir.Roll=FMath::RadiansToDegrees(C.lean+C.springRoll*Running)+
                 C.hop*13.*C.steer*Running+(C.contactSide!=0.?2.1:5.5)*Recoil;
        Dir.Pitch+=(C.contactSide!=0.?1.15:3.)*Recoil+(C.hop*15.-C.penalty*2.7+FMath::RadiansToDegrees(C.springPitch)-2.6*C.compression)*Running;
        // Preserve the solver's ballistic trajectory. Only the contact stroke
        // can be limited, keeping the chassis clear of the rendered pavement.
        const double Sink=Touch*FMath::Max(0.,C.groundZ-Pose.z-.035);
        const double Bounce=Sink+(.005*Touch*FMath::Sin(C.distance*1.5)+.028*FMath::Abs(C.lean)+C.hop+
                            C.springZ*pk::MiniScale(C))*Running+(C.contactSide!=0.?-.009:.045)*Impact;
        Body->SetWorldLocationAndRotation(PK::Position(Pose,Ride+Bounce),Dir);
        RollPK(Rig,C,Cars[i],WheelStep,GroundDir,Dir,
               (Pose.z-Footprint.z+Bounce)*100.);
        if(Sparks[i]->IsVisible()) {
            // A bike leans into a turn while the contact patch stays on the
            // ground. The glider's springs likewise never lift the skid marks.
            const double Back=(C.build.bike?83.:98.)*pk::MiniScale(C)*RaceScale*pkfx::MeshScale(Cars[i]);
            Sparks[i]->SetWorldLocationAndRotation(PK::Position(Footprint,Surface+.038)-GroundDir.Vector()*Back,GroundDir);
        }
        const auto& V=PK::Vehicles[Cars[i]];
        if(C.dismounted) {
            // The car remains parked. The pilot is still its child so the
            // race scale is inherited exactly once, even after an LOD change.
            const double Age=FMath::Max(0.,EndAgePK-pk::DismountDelay)+StreetFX->ResultSeconds;
            const double Leap=FMath::Clamp(Age/.22,0.,1.);
            // Restore the driver's normal standing scale as they exit Bala.
            if(Cars[i]==7) Heads[i]->SetRelativeScale3D(FVector(FMath::Lerp(1.,1./pkfx::MeshScale(Cars[i]),EasePK(Leap))));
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
    int Best[2]={-1,-1};
    double NearestPK[2]={4500.,4500.};
    for(int i=0;i<pk::Drivers;++i) {
        if(i==LocalSlot||i==Other||!Bodies[i]->IsVisible()||Race.cars[i].dismounted)continue;
        const auto At=Bodies[i]->GetComponentLocation();
        const double Gap=FMath::Min(FVector::Distance(At,Pos),FVector::Distance(At,OtherPos));
        if(Gap<NearestPK[0]) {
            NearestPK[1]=NearestPK[0];Best[1]=Best[0];
            NearestPK[0]=Gap;Best[0]=i;
        } else if(Gap<NearestPK[1]) {NearestPK[1]=Gap;Best[1]=i;}
    }
    for(int j=0;j<2;++j) {
        auto* Beam=StreetFX->RivalBeam[j];
        const int Id=Best[j];
        const bool On=Id>=0&&GraphicsPK>=j+2;
        Beam->SetVisibility(On);
        if(!On)continue;
        const auto& C=Race.cars[Id];
        const auto Yaw=Bodies[Id]->GetComponentRotation();
        const double Mini=pk::MiniScale(C);
        const FVector Nose=BeamOriginPK(Bodies[Id],Cars[Id]);
        Beam->SetIntensity(float(59.*Mini*(1.-EasePK((NearestPK[j]-2650.)/1850.))));
        Beam->SetWorldLocationAndRotation(Nose,FRotator(Yaw.Pitch-8.,Yaw.Yaw,0.));
        Beam->SetLightColor(BeamColorPK(Cars[Id]));
    }
    const double Frac=PKWrap(Me.distance,Race.length)/Race.length;
    if(WetMirror) {
        const bool IsNear=!Scenic&&GraphicsPK>=3&&FMath::Min(Frac,1.-Frac)*Race.length<45.;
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
    const auto P=Run.CarPose(LocalSlot);
    const auto Pos=PK::Position(P,Ride);
    const auto TrackDir=PK::Facing(Run.Sample(Me.distance));
    const bool Scenic=World.IntroLeft>1.f;
    const bool RearView=LookBack&&World.IntroLeft<=0.f&&Run.countdown<=0.&&!Me.dismounted;
    // Follow the actual direction of travel, not the lane or the sliding
    // bonnet. Each local player has an independent, frame-rate-neutral arm.
    auto& Layer=World.StreetFX->Views[LocalSlot];
    const double Flight=EasePK(Me.airTime/.25);
    FRotator Look=PK::Facing(P);
    Look.Yaw=FMath::RadiansToDegrees(Me.heading);
    Look.Pitch=FMath::Clamp(Look.Pitch*(.82-.49*Flight)-2.3*Flight,-14.,13.);
    const bool Cut=CameraCut||!Layer.HasChase||Run.countdown>0.||Run.time<.005||
        Layer.LastRecovery!=Me.recoveries||FVector::DistSquared(Layer.LastCar,Pos)>FMath::Square(1900.)||
        FMath::Abs(FRotator::NormalizeAxis(ViewRotationPK.Yaw-Look.Yaw))>115.;
    if(Cut) {
        ViewRotationPK=Look;
        Layer.ChaseZ=Pos.Z;
    } else {
        const auto Delta=(Look-ViewRotationPK).GetNormalized();
        ViewRotationPK.Yaw=FRotator::NormalizeAxis(ViewRotationPK.Yaw+Delta.Yaw*(1.-FMath::Exp(-11.*Dt)));
        ViewRotationPK.Pitch+=Delta.Pitch*(1.-FMath::Exp(-6.2*Dt));
        Layer.ChaseZ=FMath::Clamp(FMath::Lerp(Layer.ChaseZ,Pos.Z,1.-FMath::Exp(-14.*Dt)),
                                 Pos.Z-55.,Pos.Z+68.);
    }
    Layer.LastRecovery=Me.recoveries;
    Layer.LastCar=Pos;
    Layer.HasChase=true;
    if(Cut||Layer.WasRear!=RearView)Layer.ChaseArm=1.;
    Layer.WasRear=RearView;
    const FVector Forward=ViewRotationPK.Vector()*(RearView?-1.:1.);
    // No throttle, gearbox, turbo, hop, drift or impact modulation. Only a
    // physical obstruction can shorten this arm while the race is active.
    constexpr double ChaseFov=74.;
    double Fov=ChaseFov;
    const FVector Follow(Pos.X,Pos.Y,Layer.ChaseZ);
    FVector Eye=Pos-Forward*585.+FVector(0.,0.,241.+Layer.ChaseZ-Pos.Z);
    FVector Target=FMath::Lerp(Follow,Pos,.65)+Forward*325.+FVector(0.,0.,84.);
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
        const double T=End?1.-EasePK(DanceAge/.58):EasePK((3.-Run.countdown)/2.75);
        const double Around=T*UE_PI;
        const auto Dancer=End?Run.Sample(Me.danceDistance,Me.danceLateral):P;
        const auto Center=FMath::Lerp(Pos,PK::Position(Dancer,Surface+.026),EasePK(DanceAge/.23));
        Anchor=Center+FVector(0.,0.,End?70.:83.);
        const double Offset=End?199.:FMath::Clamp((P.halfWidth-.39-FMath::Abs(Me.lateral))*100.,0.,226.);
        const double Sign=Me.lateral>=0.?1.:-1.;
        const auto Front=TrackDir.Vector(),Outer=TrackDir.RotateVector(FVector::RightVector)*Sign;
        const double Radius=End?389.:235.+35.*EasePK(World.IntroLeft);
        const auto Orbit=Center+Front*(Radius*FMath::Cos(Around))+
            Outer*((End?-1.:1.)*Offset*FMath::Sin(Around)-(End?97.:0.)*(1.-T))+
            FVector(0.,0.,(End?127.:90.)+T*96.);
        const FVector Focus=End?Anchor:Center+FVector(0.,0.,Me.build.bike?91.:69.)-Front*11.;
        const double Settle=EasePK((T-.53)/.47);
        Eye=FMath::Lerp(Orbit,Eye,Settle);
        Target=FMath::Lerp(Focus,Target,Settle);
        Fov=FMath::Lerp(End?54.:58.,ChaseFov,Settle);
    }
    if(!Scenic) {
        FHitResult Hit;
        double ClearArm=1.;
        if(GetWorld()->SweepSingleByChannel(Hit,Anchor,Eye,FQuat::Identity,ECC_Camera,FCollisionShape::MakeSphere(14.f))) {
            if(!Hit.bStartPenetrating&&Hit.Time>.10f)
                ClearArm=FMath::Max(.10,double(Hit.Time)-.012);
        }
        // Retract immediately, ease back out as the obstruction passes.
        Layer.ChaseArm=FMath::Min(ClearArm,FMath::Lerp(Layer.ChaseArm,1.,1.-FMath::Exp(-8.5*Dt)));
        Eye=FMath::Lerp(Anchor,Eye,Layer.ChaseArm);
    }
    if(DanceAge>.90) {
        const FVector Ray=Target-Eye;
        const FVector ScreenRight=FVector::CrossProduct(FVector::UpVector,Ray).GetSafeNormal();
        Target-=ScreenRight*(Ray.Size()*.286*EasePK((DanceAge-.90)/.42));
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
    const double Cover=World.StreetFX->Wet?RoofPK(World.Ceilings,S,Run.length):0.;
    World.WeatherPK(Eye,Aim,Cover,*this);
}
