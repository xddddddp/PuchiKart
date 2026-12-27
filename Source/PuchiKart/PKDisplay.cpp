#include "PKGame.h"
#include "PKGlyphs.h"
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
void APKDisplay::Label(const FString& S,float X,float Y,float H,FLinearColor Color,float Align,bool Shadow,float Width,bool Title) {
    if(auto* Atlas=FacesPK[Title?1:0]){
        const auto* Advances=Title?pk_ui::Serpentine:pk_ui::Carbon;
        auto Glyph=[](unsigned Ch)->int {
            if(Ch>=32&&Ch<=126)return int(Ch)-32;
            for(int j=0;j<int(UE_ARRAY_COUNT(pk_ui::Extra));++j)if(pk_ui::Extra[j]==Ch)return j+95;
            return int('?')-32;
        };
        float Units=0;
        for(TCHAR Ch:S)Units+=Advances[Glyph(Ch)];
        const float SY=H/(Title?50.f:55.f);
        const float SX=(Width>0&&Units>0)?FMath::Min(SY,Width/Units):SY;
        X-=Units*SX*Align;
        const float Top=Y+H*.875f-76.f*SY;
        for(int Pass=Shadow?0:1;Pass<=1;++Pass){
            float Pen=X-13*SX+(Pass?0:1.4f);
            for(TCHAR Ch:S){
                const int G=Glyph(Ch);
                if(G!=0)DrawTexture(Atlas,OX+Pen*K,OY+(Top+(Pass?0:2))*K,112*SX*K,96*SY*K,
                    float(G%16)/16,float(G/16)/8,1.f/16,1.f/8,
                    Pass?Color:FLinearColor(0,0,0,.8f),BLEND_Translucent);
                Pen+=Advances[G]*SX;
            }
        }
        return;
    }
    UFont* Font=GEngine->GetLargeFont();
    float W=0,T=0;
    GetTextSize(S,W,T,Font,1.f);
    const float Scale=H/FMath::Max(1.f,T);
    X-=W*Scale*Align;
    if(Shadow)DrawText(S,FLinearColor(0,0,0,.75f),OX+(X+1.3f)*K,OY+(Y+1.6f)*K,Font,K*Scale);
    DrawText(S,Color,OX+X*K,OY+Y*K,Font,K*Scale);
}
void APKDisplay::StationPK(APKDriver& D,float X,float Y) {
    const float T=FMath::Clamp((2.6f-D.RadioCard)*2.18f,0.f,1.f);
    const float S=T*T*(3-2*T);
    Rect(X,Y,249,60,InkPK);Bar(X,Y,X-12,Y+60,4,IcePK);
    auto Orb=[&](int Id,float Pos,float Opacity) {
        if(Id>2||Opacity<=0.f)return;
        const int Index[]={3,1,2};
        auto* Badge=D.GraphicPK(FString::Printf(TEXT("Radio%d"),Index[Id]));
        if(Badge)DrawTexture(Badge,OX+(X+10+Pos)*K,OY+(Y+3)*K,54*K,54*K,0,0,1,1,FLinearColor(1,1,1,Opacity),
            BLEND_Translucent,1.f,false,Pos*2.5f,FVector2D(.5,.5));
    };
    Orb(D.OldStation,-46*S,1.f-S);
    Orb(D.Station,46*(1.f-S),S);
    for(int i=0;i<3;++i)Rect(X+78+i*22,Y+11,18,3,D.Station==i?IcePK:SlatePK);
    Label(PK::Stations[D.Station],X+77,Y+22,24,WPK,0,true,161);
}
void APKDisplay::LoadingPK(APKDriver& D) {
    constexpr float X=1100,Y=481,W=136;
    Rect(X,Y,W,W+30,WPK);
    Rect(X+2,Y+2,W-4,W+26,InkPK);
    for(int j=0;j<18;++j) {
        const float G=float(FMath::Sin(j*19.+FMath::FloorToDouble(D.Clock*12.)));
        Rect(X+3,Y+3+7*j,130,1,FLinearColor(.6f,.67f,.7f,.06f+.05f*G));
    }
    if(auto* CD=D.GraphicPK(TEXT("Disc")))DrawTexture(CD,OX+(X+7)*K,OY+(Y+7)*K,122*K,122*K,0,0,1,1,
        WPK,BLEND_Translucent,1.f,false,D.Clock*132.f,FVector2D(.5,.5));
    Rect(X+2,Y+W-2,W-4,30,FLinearColor::Black);
    Label(TEXT("LOADING"),X+68,Y+W,24,WPK,.5f,false,115);
}
void APKDisplay::DrawHUD() {
    Super::DrawHUD();
    auto* D=Cast<APKDriver>(GetOwningPlayerController());
    if(!D||!Canvas) return;
    ViewerPK=D->LocalSlot;
    if(D->PrimaryPK)D=D->PrimaryPK.Get();
    if(!D)return;
    FacesPK[0]=D->GraphicPK(TEXT("Carbon"));
    FacesPK[1]=D->GraphicPK(TEXT("Serpentine"));
    K=FMath::Min(Canvas->SizeX/1280.f,Canvas->SizeY/720.f);
    OX=(Canvas->SizeX-1280*K)*.5f;OY=(Canvas->SizeY-720*K)*.5f;
    if(D->Page==EPKPage::Garage)Workshop(*D);
    else if(D->Page==EPKPage::Results||D->Page==EPKPage::Cup)Results(*D);
    else Dashboard(*D);
    Overlay(*D);
    if(D->Page==EPKPage::Garage&&D->NoticeLeft>0.f) {
        Rect(438,462,796,53,InkPK);Label(D->Notice,836,476,22,GoldPK,.5f,true,765);
    }
}
void APKDisplay::Workshop(APKDriver& D) {
    Rect(30,30,382,610,InkPK);Rect(30,30,6,610,IcePK);
    Rect(44,30,368,6,GoldPK);
    Label(TEXT("PUCHI"),59,50,51,WPK);Label(TEXT("KART"),216,50,51,IcePK);
    Label(TEXT("TALLER  /  COPA DE MEDIANOCHE"),61,110,16,GoldPK,0,true,315,true);
    const bool Lobby=D.SessionPK.Active();
    const bool Guest=Lobby&&!D.SessionPK.Server();
    const TCHAR* Fields[]={TEXT("Piloto"),TEXT("Vehículo"),TEXT("Modo"),TEXT("Circuito"),TEXT("Cambio"),Guest?TEXT("ESPERANDO AL HOST"):TEXT("SALIR A PISTA")};
    const TCHAR* Choices[]={PK::Pilots[D.Pilot].Name,PK::Vehicles[D.Vehicle].Name,Lobby?TEXT("Online"):D.SplitPK?TEXT("Local 2P"):D.Cup?TEXT("Gran Premio"):TEXT("Carrera libre"),
        Guest?TEXT("Elige el host"):D.Cup?TEXT("4 circuitos"):PK::Maps[D.Map].Name,D.Auto?TEXT("Asistido"):TEXT("Manual"),TEXT("")};
    for(int i=0;i<6;++i) {
        const float Y=151+54*i;const bool Hot=D.Row==i;
        Rect(53,Y,342,47,Hot?IcePK:(i==5?GoldPK:SlatePK));
        const bool Accent=Hot||i==5;
        Label(Fields[i],i==5?224:67,Y+12,i==5?23:19,Accent?InkPK:FogPK,i==5?.5f:0,false);
        if(i!=5) {
            Label(Choices[i],363,Y+11,22,Hot?InkPK:WPK,1,false,181);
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
    Rect(441,30,514,60,InkPK);
    const FString ModePK=D.Cup?TEXT("GP   /   4 CARRERAS   /   150 CC"):
        Guest?TEXT("INVITADO   /   150 CC"):FString::Printf(TEXT("%s  /  %d VUELTAS  /  150 CC"),PK::Maps[D.Map].Name,D.Map==2?2:3);
    Label(ModePK.ToUpper(),457,48,21,WPK,0,true,480,true);
    StationPK(D,998,30);
    Rect(441,98,514,41,InkPK);
    if(Lobby) {
        Label(FString::Printf(TEXT("%s    %d/8    TCP %d    B / ESC SALIR"),Guest?TEXT("INVITADO"):TEXT("ANFITRIÓN"),
            D.SessionPK.Count(),D.PortPK),455,108,18,IcePK,0,true,477);
    }else if(D.SplitPK){
        Label(FString::Printf(TEXT("P2  J/K %s    U/I %s    AUTO"),PK::Pilots[D.PilotTwo].Name,PK::Vehicles[D.VehicleTwo].Name),455,108,18,GoldPK,0,true,477);
    }else Label(D.UsePad?TEXT("Y  LOCAL 2P       X  CREAR SALA"):TEXT("L  LOCAL 2P     H  CREAR SALA     UNIRSE.CMD"),456,108,18,IcePK,0,true,477);
    const bool VehiclesTab=D.Row==1;
    const int Num=VehiclesTab?5:15;
    const int Selected=VehiclesTab?D.Vehicle:D.Pilot;
    const float Width=VehiclesTab?92:53;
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
    Label(D.UsePad?TEXT("Cruceta   Elegir       A   Confirmar       LB / RB   Radio       B   Salir"):TEXT("Flechas   Elegir       Intro   Confirmar       Re Pág / Av Pág   Radio       Esc   Salir"),50,668,17,WPK,0,true,856);
    if(!Guest)Label(D.UsePad?TEXT("START   CORRER  >"):TEXT("ESPACIO   CORRER  >"),1225,665,22,GoldPK,1);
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
        const auto& C=D.Race.cars[(i+ViewerPK)%pk::Drivers];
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
    const auto& C=D.Race.cars[ViewerPK];const auto& R=D.Race;
    const bool GuestView=D.Partner&&ViewerPK==1;
    const bool AutoView=GuestView||D.Auto;
    if(D.IntroLeft>0.f) {
        if(D.IntroLeft>1.f) {
            Rect(0,0,1280,39,InkPK);Rect(0,681,1280,39,InkPK);
            Bar(77,519,48,651,8,GoldPK);
            Label(TEXT("COPA DE MEDIANOCHE"),104,516,20,IcePK,0,true,564,true);
            Label(D.RaceName().ToUpper(),93,540,65,WPK,0,true,908,true);
            const FString Description=FString::Printf(TEXT("%.2f KM    /    8 PILOTOS    /    %d VUELTA%s    /    150 CC"),
                R.length*.001,R.lapsToRun,R.lapsToRun==1?TEXT(""):TEXT("S"));
            Label(Description.Replace(TEXT("."),TEXT(",")),84,621,20,WPK,0,true,857,true);
            LoadingPK(D);
            if(D.SessionPK.Started()&&!D.SessionPK.Running())Label(TEXT("SINCRONIZANDO PILOTOS"),640,83,23,IcePK,.5f);
            if(D.NoticeLeft>0)Label(D.Notice,640,145,22,GoldPK,.5f);
        }
        return;
    }
    if(C.finished){
        const int Score[]={15,12,10,8,6,4,2,1};
        Rect(42,544,310,108,InkPK);Rect(42,544,6,108,C.place<=4?GoldPK:FogPK);
        Label(FString::Printf(TEXT("%dº"),C.place),68,557,68,GoldPK);
        Label(FString::Printf(TEXT("+%d PTS"),Score[FMath::Clamp(C.place,1,8)-1]),195,561,32,WPK);
        Label(C.runOver>0?TEXT("¡UY!"):TEXT("META"),195,603,20,FogPK);
        return;
    }
    auto Slot=[&](pk::Item Value,int Uses,float X,float Y,float Radius) {
        const bool Filled=Value!=pk::Item::None;
        Disk(X,Y,Radius,InkPK);Disk(X,Y,Radius-3,Filled?IcePK:SlatePK);Disk(X,Y,Radius-6,InkPK);
        if(!Filled)return;
        const float Size=Radius*1.46f;
        Photo(D.Icon(PK::Items[int(Value)]),X-Size*.5f,Y-Size*.5f,Size);
        if(Uses>1) {
            Disk(X+Radius*.67f,Y+Radius*.66f,14,InkPK);
            Label(FString::Printf(TEXT("×%d"),Uses),X+Radius*.67f,Y+Radius*.66f-9,16,GoldPK,.5f);
        }
    };
    // Two revolutions through the nine rewards. Drawing stays independent of gameplay RNG.
    const int Spinner=C.roulette>0?C.rouletteSlot:-1;
    const int Reel=1+FMath::Clamp(int((1.-C.roulette/pk::RouletteDuration)*18.),0,17)%9;
    Slot(Spinner==0?pk::Item(Reel):C.item,Spinner==0?1:C.uses,94,88,55);
    Slot(Spinner==1?pk::Item(Reel):C.reserve,Spinner==1?1:C.reserveUses,183,70,35);
    if(C.item!=pk::Item::None&&Spinner!=0) {
        Rect(36,153,198,32,InkPK);
        Label(PK::Rewards[int(C.item)],48,160,16,WPK,0,true,147);
        Label(GuestView?TEXT("B/O"):D.UsePad?TEXT("B"):TEXT("F"),226,159,17,IcePK,1);
        if(C.item==pk::Item::Escoba&&C.broomCooldown>0)Rect(36,183,198.f*float(C.broomCooldown/pk::BroomDelay),3,GoldPK);
    }
    if(D.RadioCard>0)StationPK(D,512,29);
    else if(D.Cup)Label(FString::Printf(TEXT("GP  %d/4   /   %s"),D.Round+1,*D.RaceName()),640,34,17,WPK,.5f,true,570,true);
    if(D.Partner)Label(GuestView?TEXT("P2"):TEXT("P1"),260,38,24,IcePK);
    Route(D,1122,246,205,205,true);
    Label(FString::Printf(TEXT("%dº"),C.place),46,526,94,GoldPK,0,true,109);
    Label(TEXT("/ 8"),168,586,22,WPK);
    Rect(45,634,231,48,InkPK);Rect(45,634,6,48,GoldPK);
    Photo(D.Icon(TEXT("Coin")),61,641,34);
    Label(FString::Printf(TEXT("%02d"),C.coins),99,641,28,GoldPK);
    Label(FString::Printf(TEXT("VUELTA  %d/%d"),C.lap,R.lapsToRun),153,648,18,WPK,0,true,116);
    // The tachometer has its own vertical strip and cannot intersect the digits.
    Rect(946,570,291,108,InkPK);
    Rect(949,572,64,103,SlatePK);Rect(949,572,4,103,IcePK);
    Label(C.reverse?FString(TEXT("R")):FString::FromInt(C.gear),982,578,58,!GuestView&&D.ShiftWarn>0?RosePK:IcePK,.5f);
    Label(R.autopilot?TEXT("IA"):AutoView?TEXT("AUTO"):TEXT("MAN"),982,649,15,FogPK,.5f);
    Label(FString::Printf(TEXT("%03d"),int(FMath::Abs(C.speed)*3.6+.5)),1094,576,62,WPK,.5f,true,135);
    Label(TEXT("KM/H"),1094,649,16,FogPK,.5f);
    Label(TEXT("RPM"),1200,580,15,FogPK,.5f);
    for(int j=0;j<12;++j)
        Rect(1181,658-j*5,38,3,j/12.<C.rpm?(j>9?RosePK:j>7?GoldPK:IcePK):SlatePK);
    if(C.recommended!=C.gear&&!R.autopilot&&!AutoView) {
        Rect(951,520,215,39,InkPK);
        Label(FString::Printf(TEXT("%s  %d   %s"),C.recommended>C.gear?TEXT("SUBE"):TEXT("BAJA"),C.recommended,
            C.recommended>C.gear?(D.UsePad?TEXT("RB"):TEXT("E")):(D.UsePad?TEXT("LB"):TEXT("Q"))),
            1058,528,20,GoldPK,.5f);
    }
    if(C.penalty>0){
        Rect(962,420,262,40,InkPK);
        Label(TEXT("PENALIZACIÓN"),1093,426,21,RosePK,.5f);
        Rect(962,455,262.f*float(C.penalty),5,RosePK);
    }
    if(C.swap>0){
        const float Pulse=float(FMath::Sin(UE_PI*C.swap/.70));
        for(int i=0;i<6;++i) {
            const FLinearColor Violet(.61f,.10f,1.f,.135f*Pulse);
            Rect(0,0,14.f+12.f*i,720,Violet);Rect(1266.f-12.f*i,0,14.f+12.f*i,720,Violet);
        }
    }
    if(D.NoticeLeft>0&&R.countdown<=0){Rect(414,110,452,40,InkPK);Label(D.Notice,640,118,22,GoldPK,.5f,true,430);}
    if(R.countdown>0||R.time<.72) {
        Label(R.countdown>0?FString::FromInt(FMath::CeilToInt(R.countdown)):TEXT("¡YA!"),640,207,121,GoldPK,.5);
        Label(GuestView?TEXT("RT / I   Gas      A / SHIFT DER   Derrape      B / O   Objeto"):D.UsePad?TEXT("RT  Gas      LB / RB  Marchas      A  Derrape      B  Objeto"):TEXT("W  Gas      Q / E  Marchas      Espacio  Derrape      F  Objeto"),640,631,18,WPK,.5f,true,600);
    }
}

void APKDisplay::Results(APKDriver& D) {
    bool End=D.Page==EPKPage::Cup;
    const float Center=OX;
    if(!End)OX-=235.f*K;
    Rect(270,36,740,648,InkPK);Rect(270,36,740,6,IcePK);
    Label(End?TEXT("COPA DE MEDIANOCHE"):D.RaceName(),312,65,40,WPK,0,true,480,true);
    Label(End?TEXT("GENERAL"):D.Cup?FString::Printf(TEXT("GP   %d / 4"),D.Round+1):TEXT("LIBRE"),970,80,19,GoldPK,1);
    Label(TEXT("POS."),318,136,16,FogPK);Label(TEXT("PILOTO"),439,136,16,FogPK);
    Label(End?TEXT("VICTORIAS"):TEXT("TIEMPO"),820,136,16,FogPK,1);
    if(!End)Label(TEXT("PTS"),884,136,16,FogPK,1);
    Label(TEXT("TOTAL"),955,136,16,FogPK,1);
    constexpr int Score[]={15,12,10,8,6,4,2,1};
    for(int i=0;i<8;++i) {
        int P=End?D.Overall(i):D.Last[i];
        float Y=169+(P-1)*51;
        Rect(305,Y,665,46,i==ViewerPK?IcePK:D.SplitPK&&i==1?GoldPK:SlatePK);
        const auto Col=(i==ViewerPK||(D.SplitPK&&i==1))?InkPK:WPK;
        Label(FString::FromInt(P),327,Y+9,25,Col,0,false);
        Photo(D.Icon(PK::Pilots[D.Grid[i]].Id),370,Y+1,44);
        Label(PK::Pilots[D.Grid[i]].Name,437,Y+10,23,Col,0,false,225);
        Label(End?FString::FromInt(D.Wins[i]):(D.Race.cars[i].dnf?TEXT("DNF"):D.Race.cars[i].finished?RaceClockPK(D.Race.cars[i].finishTime):TEXT("En pista")),820,Y+11,21,Col,1,false,136);
        if(!End)Label(FString::Printf(TEXT("+%d"),D.Race.cars[i].dnf?0:Score[FMath::Clamp(P,1,8)-1]),884,Y+11,21,Col,1,false);
        Label(FString::FromInt(D.Points[i]),952,Y+10,24,(i==ViewerPK||(D.SplitPK&&i==1))?InkPK:GoldPK,1,false);
    }
    FString Next=End||!D.Cup?TEXT("Taller"):D.Round==3?TEXT("Ver campeón"):TEXT("Próxima carrera");
    Label((D.UsePad?FString(TEXT("A    ")):FString(TEXT("INTRO    ")))+Next,640,611,23,GoldPK,.5f);
    OX=Center;
}
void APKDisplay::Overlay(APKDriver& D) {
    if(D.Page==EPKPage::Pause) {
        Rect(426,129,428,450,InkPK);Rect(426,129,428,5,IcePK);
        Label(TEXT("PAUSA"),640,159,39,WPK,.5f);
        const TCHAR* Lines[]={TEXT("Continuar"),D.Auto?TEXT("Cambio asistido"):TEXT("Cambio manual"),D.Low?TEXT("Luces reducidas"):TEXT("Luces normales"),TEXT("Reiniciar carrera"),TEXT("Volver al taller")};
        for(int i=0;i<5;++i) {
            float Y=231+i*60;
            Rect(456,Y,368,51,i==D.PauseRow?GoldPK:SlatePK);
            Label(Lines[i],640,Y+13,22,i==D.PauseRow?InkPK:WPK,.5f,false,341);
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
    if(!D.Failure.IsEmpty()){Rect(105,330,1070,59,InkPK);Label(D.Failure,640,347,22,RosePK,.5f,true,1030);}
}
