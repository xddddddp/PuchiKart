#include "PKGame.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"

namespace {
const FLinearColor InkPK(.004f,.008f,.021f,.93f),SlatePK(.023f,.041f,.082f,.94f),
    FogPK(.52f,.66f,.79f),IcePK(.017f,.91f,.82f),GoldPK(1.f,.66f,.035f),
    RosePK(1.f,.12f,.16f),WPK(.96f,.99f,1.f);
FString RaceClockPK(double T) {
    int M=int(T*100.);
    return FString::Printf(TEXT("%02d:%02d.%02d"),M/6000,M/100%60,M%100);
}
}
void APKDisplay::Rect(float X,float Y,float W,float H,FLinearColor Color) {
    if(W>0&&H>0)DrawRect(Color,OX+X*K,OY+Y*K,W*K,H*K);
}
void APKDisplay::Bar(float X,float Y,float X2,float Y2,float W,FLinearColor Color) {
    DrawLine(OX+X*K,OY+Y*K,OX+X2*K,OY+Y2*K,Color,W*K);
}
void APKDisplay::Disk(float X,float Y,float R,FLinearColor Color) {
    const int N=R>11?26:6;
    for(int i=0;i<N;++i) {
        const float Y1=2.f*R*(i+.5f)/N-R;
        const float W=FMath::Sqrt(FMath::Max(0.f,R*R-Y1*Y1));
        Rect(X-W,Y-R+2*R*i/N,2*W,2*R/N+.4f,Color);
    }
}
void APKDisplay::Photo(UTexture2D* T,float X,float Y,float W) {
    if(T)DrawTexture(T,OX+X*K,OY+Y*K,W*K,W*K,0,0,1,1,FLinearColor::White,BLEND_Translucent);
}
void APKDisplay::Label(const FString& S,float X,float Y,float H,FLinearColor Color,float Align,bool Shadow) {
    UFont* Font=GEngine->GetLargeFont();
    float W=0,T=0;
    GetTextSize(S,W,T,Font,1.f);
    const float Scale=H/FMath::Max(1.f,T);
    X-=W*Scale*Align;
    if(Shadow)DrawText(S,FLinearColor(0,0,0,.75f),OX+(X+1.3f)*K,OY+(Y+1.6f)*K,Font,K*Scale);
    DrawText(S,Color,OX+X*K,OY+Y*K,Font,K*Scale);
}
void APKDisplay::DrawHUD() {
    Super::DrawHUD();
    auto* D=Cast<APKDriver>(GetOwningPlayerController());
    if(!D||!Canvas) return;
    K=FMath::Min(Canvas->SizeX/1280.f,Canvas->SizeY/720.f);
    OX=(Canvas->SizeX-1280*K)*.5f;OY=(Canvas->SizeY-720*K)*.5f;
    if(D->Page==EPKPage::Garage)Workshop(*D);
    else if(D->Page==EPKPage::Results||D->Page==EPKPage::Cup)Results(*D);
    else Dashboard(*D);
    Overlay(*D);
}
void APKDisplay::Workshop(APKDriver& D) {
    Rect(30,30,382,610,InkPK);Rect(30,30,6,610,IcePK);
    Rect(44,30,368,6,GoldPK);
    Label(TEXT("PUCHI"),59,50,51,WPK);Label(TEXT("KART"),206,50,51,IcePK);
    Label(TEXT("TALLER   /   COPA DE MEDIANOCHE"),61,110,16,GoldPK);
    const TCHAR* Fields[]={TEXT("Piloto"),TEXT("Vehículo"),TEXT("Modo"),TEXT("Circuito"),TEXT("Cambio"),TEXT("SALIR A PISTA")};
    const TCHAR* Choices[]={PK::Pilots[D.Pilot].Name,PK::Vehicles[D.Vehicle].Name,D.Cup?TEXT("Gran Premio"):TEXT("Carrera libre"),
        D.Cup?TEXT("4 circuitos"):PK::Maps[D.Map].Name,D.Auto?TEXT("Asistido"):TEXT("Manual"),TEXT("")};
    for(int i=0;i<6;++i) {
        const float Y=151+54*i;const bool Hot=D.Row==i;
        Rect(53,Y,342,47,Hot?IcePK:(i==5?GoldPK:SlatePK));
        const bool Accent=Hot||i==5;
        Label(Fields[i],i==5?224:67,Y+12,i==5?23:19,Accent?InkPK:FogPK,i==5?.5f:0,false);
        if(i!=5) {
            Label(Choices[i],363,Y+11,22,Hot?InkPK:WPK,1,false);
            if(Hot)Label(TEXT(">"),385,Y+11,21,InkPK,1,false);
        }
    }
    const auto Stats=PK::Specs(D.Pilot,D.Vehicle);
    const double V[]={Stats.acceleration,Stats.speed,Stats.weight,Stats.grip,Stats.invincibility,Stats.miniTurbo};
    const TCHAR* Keys[]={TEXT("Aceleración"),TEXT("Velocidad"),TEXT("Peso"),TEXT("Agarre"),TEXT("Protección"),TEXT("Miniturbo")};
    for(int i=0;i<6;++i) {
        const float Y=489+i*23.f;Label(Keys[i],62,Y,16,FogPK);
        for(int j=0;j<10;++j)Rect(192+j*19.5f,Y+4,16,9,j<V[i]?IcePK:SlatePK);
    }
    Rect(441,30,353,47,InkPK);
    Label(D.Cup?TEXT("GP    /    4 CARRERAS    ·    3 VUELTAS"):FString::Printf(TEXT("LIBRE    /    %s    ·    3 VUELTAS"),PK::Maps[D.Map].Name),457,44,17,WPK);
    Rect(1008,30,241,47,InkPK);Rect(1008,30,4,47,GoldPK);
    Label(TEXT("FM"),1027,44,17,GoldPK);Label(PK::Stations[D.Station],1232,41,21,WPK,1);
    const bool VehiclesTab=D.Row==1;
    const int Num=VehiclesTab?5:13;
    const int Selected=VehiclesTab?D.Vehicle:D.Pilot;
    const float Width=VehiclesTab?92:59;
    const float X=841-Num*Width*.5f;
    for(int i=0;i<Num;++i) {
        const bool Hot=i==Selected;
        const float L=X+i*Width;
        Rect(L,557,Width-4,75,Hot?IcePK:InkPK);
        if(!Hot)Rect(L,628,Width-4,4,SlatePK);
        float Size=FMath::Min(Width-5,73.f);
        Photo(D.Icon(VehiclesTab?PK::Vehicles[i].Id:PK::Pilots[i].Id),L+(Width-4-Size)*.5f,594-Size*.5f,Size);
    }
    Rect(30,656,1219,42,InkPK);
    Label(D.UsePad?TEXT("Cruceta   Elegir       A   Confirmar       LB / RB   Radio       B   Salir"):TEXT("Flechas   Elegir       Intro   Confirmar       Re Pág / Av Pág   Radio       Esc   Salir"),50,668,17,WPK);
    Label(D.UsePad?TEXT("START   CORRER  >"):TEXT("ESPACIO   CORRER  >"),1225,665,22,GoldPK,1);
}
void APKDisplay::Route(APKDriver& D,float X,float Y,float W,float H,bool Live) {
    const int N=D.Outline.Num();if(N<2||D.Race.length<=0)return;
    auto Point=[&](int I){return FVector2D(X,Y)+D.Outline[I%N]*FMath::Min(W,H);};
    for(int j=0;j<2;++j)for(int i=0;i<N;i+=2) {
        auto A=Point(i),B=Point(i+2);
        Bar(A.X,A.Y,B.X,B.Y,j?3:7,j?FogPK:InkPK);
    }
    auto Start=Point(0);Disk(Start.X,Start.Y,5,GoldPK);
    if(!Live)return;
    auto ProjectPK=[&](double S,double Offset) {
        const auto Pose=D.Race.Sample(S,Offset);
        return FVector2D(X,Y)+(FVector2D(Pose.x,Pose.y)-D.MapCenterPK)*(FMath::Min(W,H)/D.MapSizePK);
    };
    // Keep the player fixed. Separate tightly packed rivals just enough to count them.
    FVector2D Marks[pk::Drivers];
    for(int i=0;i<pk::Drivers;++i){
        const auto& C=D.Race.cars[i];
        const auto Anchor=ProjectPK(C.distance,C.lateral);
        Marks[i]=Anchor;
        for(int j=0;j<32;++j){
            bool Free=true;
            for(int k=0;k<i;++k)if((Marks[i]-Marks[k]).SizeSquared()<(k?38.:85.)){Free=false;break;}
            if(Free)break;
            const double A=j*2.4;
            Marks[i]=Anchor+FVector2D(FMath::Cos(A),FMath::Sin(A))*(4.+.46*j);
        }
    }
    for(int i=pk::Drivers-1;i>=0;--i){
        const auto P=Marks[i];
        Disk(P.X,P.Y,i?4.1f:7.3f,InkPK);
        Disk(P.X,P.Y,i?2.9f:5.6f,i?GoldPK:FLinearColor(0.f,.88f,1.f));
    }
    for(const auto& Shot:D.Race.shots){
        const auto P=ProjectPK(Shot.distance,Shot.lateral);
        const auto Hue=Shot.item==pk::Item::Varita?FLinearColor(.68f,.23f,1.f):RosePK;
        const float R=5.6f+float(FMath::Sin(Shot.age*22.));
        for(int A:{-1,1})for(int B:{-1,1}){
            Bar(P.X+A*R,P.Y,P.X,P.Y+B*R,3.8f,InkPK);
            Bar(P.X+A*R,P.Y,P.X,P.Y+B*R,2.3f,Hue);
        }
    }
}
void APKDisplay::Dashboard(APKDriver& D) {
    const auto& C=D.Race.cars[0];const auto& R=D.Race;
    const int Item=int(C.item);
    Disk(105,96,58,InkPK);Disk(105,96,54,Item?IcePK:SlatePK);Disk(105,96,50,InkPK);
    Photo(D.Icon(PK::Items[Item]),64,55,82);
    Disk(51,52,23,InkPK);Photo(D.Icon(TEXT("Coin")),31,32,40);
    if(Item) {
        Rect(36,165,190,32,InkPK);
        Label(PK::Rewards[Item],48,172,17,WPK);
        Label(C.uses>1?FString::Printf(TEXT("x%d"),C.uses):(D.UsePad?TEXT("B"):TEXT("F")),215,171,19,IcePK,1);
    }
    Rect(521,24,238,41,InkPK);
    Label(RaceClockPK(R.time),640,31,26,WPK,.5);
    if(D.Cup)Label(FString::Printf(TEXT("GP %d/4   ·   %s"),D.Round+1,*D.RaceName()),640,69,17,WPK,.5);
    Route(D,1122,246,205,205,true);
    Label(FString::Printf(TEXT("%d.º"),C.place),46,526,94,GoldPK);
    Label(TEXT("/ 8"),168,586,22,WPK);
    Rect(45,634,231,48,InkPK);Rect(45,634,6,48,GoldPK);
    Photo(D.Icon(TEXT("Coin")),61,641,34);
    Label(FString::Printf(TEXT("%02d"),C.coins),99,641,28,GoldPK);
    Label(FString::Printf(TEXT("VUELTA  %d/3"),C.lap),153,648,18,WPK);
    Rect(994,590,208,91,InkPK);
    Label(FString::Printf(TEXT("%03d"),int(C.speed*3.6+.5)),1010,595,58,WPK);
    Label(TEXT("KM/H"),1018,655,17,FogPK);
    Label(C.reverse?FString(TEXT("R")):FString::FromInt(C.gear),1184,599,55,D.ShiftWarn>0?RosePK:IcePK,1);
    Label(R.autopilot?TEXT("IA"):D.Auto?TEXT("AUTO"):TEXT("MAN"),1182,656,15,FogPK,1);
    for(int j=0;j<32;++j) {
        float A=(j/31.f-0.5f)*1.72f;
        const float X=1101+135*FMath::Cos(A),Y=578-135*FMath::Sin(A);
        const float L=j%4==0?14:8;
        Bar(X,Y,X+L*FMath::Cos(A),Y-L*FMath::Sin(A),4,j/32.<C.rpm?(j>26?RosePK:IcePK):SlatePK);
    }
    if(C.recommended!=C.gear) {
        Rect(1004,530,181,39,InkPK);
        Label(FString::Printf(TEXT("%s  %d   %s"),C.recommended>C.gear?TEXT("SUBE"):TEXT("BAJA"),C.recommended,
            C.recommended>C.gear?(D.UsePad?TEXT("RB"):TEXT("E")):(D.UsePad?TEXT("LB"):TEXT("Q"))),
            1094,538,20,GoldPK,.5f);
    }
    Rect(987,441,210,35,InkPK);
    Label(C.boost>0?TEXT("TURBO"):TEXT("DRIFT"),998,449,16,IcePK);
    for(int i=0;i<3;++i) {
        Rect(1068+i*41,453,37,9,SlatePK);
        const float Charge=C.boost>0?1.f:float(FMath::Clamp(C.driftCharge-i,0.,1.));
        Rect(1068+i*41,453,37*Charge,9,i==0?IcePK:i==1?GoldPK:RosePK);
    }
    if(C.penalty>0){
        Rect(994,385,208,40,InkPK);
        Label(TEXT("PENALIZACIÓN"),1098,391,21,RosePK,.5f);
        Rect(994,420,208.f*float(C.penalty),5,RosePK);
    }
    if(C.confirm>0){
        Rect(552,176,176,39,InkPK);
        Bar(565,195,573,203,4,IcePK);Bar(573,203,587,187,4,IcePK);
        Label(TEXT("¡ACIERTO!"),653,182,23,IcePK,.5f);
    }
    if(C.swap>0){
        const float Pulse=float(FMath::Sin(UE_PI*C.swap/.70));
        for(int i=0;i<6;++i) {
            const FLinearColor Violet(.61f,.10f,1.f,.135f*Pulse);
            Rect(0,0,14.f+12.f*i,720,Violet);Rect(1266.f-12.f*i,0,14.f+12.f*i,720,Violet);
        }
    }
    if(D.NoticeLeft>0&&R.countdown<=0){Rect(484,110,312,40,InkPK);Label(D.Notice,640,118,22,GoldPK,.5);}
    if(R.countdown>0||R.time<.72) {
        Label(R.countdown>0?FString::FromInt(FMath::CeilToInt(R.countdown)):TEXT("¡YA!"),640,207,121,GoldPK,.5);
        Label(D.UsePad?TEXT("RT  Gas      LB / RB  Marchas      A  Derrape      B  Objeto"):TEXT("W  Gas      Q / E  Marchas      Espacio  Derrape      F  Objeto"),640,631,20,WPK,.5);
    }
}

void APKDisplay::Results(APKDriver& D) {
    bool End=D.Page==EPKPage::Cup;
    Rect(270,36,740,648,InkPK);Rect(270,36,740,6,IcePK);
    Label(End?TEXT("COPA DE MEDIANOCHE"):D.RaceName(),312,65,40,WPK);
    Label(End?TEXT("GENERAL"):D.Cup?FString::Printf(TEXT("GP   %d / 4"),D.Round+1):TEXT("LIBRE"),970,80,19,GoldPK,1);
    Label(TEXT("POS."),318,136,16,FogPK);Label(TEXT("PILOTO"),439,136,16,FogPK);
    Label(End?TEXT("VICTORIAS"):TEXT("TIEMPO"),820,136,16,FogPK,1);
    Label(TEXT("PTS"),952,136,16,FogPK,1);
    for(int i=0;i<8;++i) {
        int P=End?D.Overall(i):D.Last[i];
        float Y=169+(P-1)*51;
        Rect(305,Y,665,46,i==0?IcePK:SlatePK);
        const auto Col=i==0?InkPK:WPK;
        Label(FString::FromInt(P),327,Y+9,25,Col,0,false);
        Photo(D.Icon(PK::Pilots[D.Grid[i]].Id),370,Y+1,44);
        Label(PK::Pilots[D.Grid[i]].Name,437,Y+10,23,Col,0,false);
        Label(End?FString::FromInt(D.Wins[i]):(D.Race.cars[i].finished?RaceClockPK(D.Race.cars[i].finishTime):TEXT("En pista")),820,Y+11,21,Col,1,false);
        Label(FString::FromInt(D.Points[i]),952,Y+10,24,i==0?InkPK:GoldPK,1,false);
    }
    FString Next=End||!D.Cup?TEXT("Taller"):D.Round==3?TEXT("Ver campeón"):TEXT("Próxima carrera");
    Label((D.UsePad?FString(TEXT("A    ")):FString(TEXT("INTRO    ")))+Next,640,611,23,GoldPK,.5f);
}
void APKDisplay::Overlay(APKDriver& D) {
    if(D.Page==EPKPage::Pause) {
        Rect(426,129,428,450,InkPK);Rect(426,129,428,5,IcePK);
        Label(TEXT("PAUSA"),640,159,39,WPK,.5f);
        const TCHAR* Lines[]={TEXT("Continuar"),D.Auto?TEXT("Cambio asistido"):TEXT("Cambio manual"),D.Low?TEXT("Luces reducidas"):TEXT("Luces normales"),TEXT("Reiniciar carrera"),TEXT("Volver al taller")};
        for(int i=0;i<5;++i) {
            float Y=231+i*60;
            Rect(456,Y,368,51,i==D.PauseRow?GoldPK:SlatePK);
            Label(Lines[i],640,Y+13,22,i==D.PauseRow?InkPK:WPK,.5f,false);
        }
    }
    if(D.Dev) {
        Rect(780,80,474,520,InkPK);
        Label(TEXT("PUCHI  /  DEV"),802,101,24,IcePK);
        Label(FString::Printf(TEXT("%.1f FPS    %u    %.0f m"),D.Fps,D.Seed+uint32(D.Round),D.Race.cars[0].distance),803,142,16,WPK);
        const auto State=D.Race.DrawState(0);
        Label(FString::Printf(TEXT("Desventaja %.1f s    Penalización %.2f"),State.gapSeconds,State.stalling),803,168,16,FogPK);
        FString Lines[]={D.Race.autopilot?TEXT("Piloto automático ON"):TEXT("Piloto automático OFF"),
            D.Race.god?TEXT("Protección ON"):TEXT("Protección OFF"),FString(TEXT("Dar objeto   /   "))+PK::Rewards[D.DevItem],
            TEXT("Recolocar vehículo"),D.Low?TEXT("Luces reducidas"):TEXT("Luces normales"),TEXT("Registrar estado"),TEXT("Reiniciar con misma semilla")};
        for(int i=0;i<7;++i) {
            Rect(800,207+i*46,434,42,i==D.DevRow?IcePK:SlatePK);
            Label(Lines[i],813,217+i*46,20,i==D.DevRow?InkPK:WPK,0,false);
        }
        Label(TEXT("F3   Cerrar      Arriba / abajo      Intro   Aplicar"),802,551,16,GoldPK);
    }
    if(!D.Failure.IsEmpty()){Rect(105,330,1070,59,InkPK);Label(D.Failure,640,347,22,RosePK,.5);}
}
