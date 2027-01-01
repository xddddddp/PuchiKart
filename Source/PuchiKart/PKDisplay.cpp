#include "PKGame.h"
#include "PKGlyphs.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"

namespace {
const TCHAR* const QualityNamesPK[]={TEXT("Mínima"),TEXT("Baja"),TEXT("Media"),TEXT("Alta"),TEXT("Máxima")};
const TCHAR* const ActionNamesPK[]={TEXT("Acelerar"),TEXT("Frenar"),TEXT("Izquierda"),TEXT("Derecha"),
    TEXT("Subir marcha"),TEXT("Bajar marcha"),TEXT("Derrapar"),TEXT("Objeto"),TEXT("Mirar atrás"),
    TEXT("Recolocar"),TEXT("Radio anterior"),TEXT("Radio siguiente")};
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
    if(D->SettingsPK){OptionsPK(*D);return;}
    if(D->Page==EPKPage::Yard){HubPK(*D);return;}
    ReactionsPK(*D);
    if(D->Page==EPKPage::Garage)Workshop(*D);
    else if(D->Page==EPKPage::Results||D->Page==EPKPage::Cup)Results(*D);
    else Dashboard(*D);
    Overlay(*D);
    if(D->Page==EPKPage::Garage&&D->NoticeLeft>0.f) {
        Rect(438,515,796,36,InkPK);Label(D->Notice,836,522,19,GoldPK,.5f,true,765);
    }
}
void APKDisplay::HubPK(APKDriver& D) {
    StationPK(D,998,30);
    if(!D.HubMenuPK) {
        Rect(35,36,315,68,InkPK);Rect(35,36,4,68,IcePK);
        Label(TEXT("PUCHI KART    /    150 CC"),54,46,15,IcePK,0,true,270,true);
        Label(TEXT("Mundo libre"),54,68,26,WPK,0,true,267,true);
        Rect(35,624,324,58,InkPK);Rect(35,624,5,58,GoldPK);
        Label(D.UsePad?TEXT("Y / TRIÁNGULO    MENÚ"):TEXT("E    ABRIR MENÚ"),54,640,25,GoldPK,0,true,291);
        Rect(1045,610,194,71,InkPK);
        Label(FString::FromInt(FMath::RoundToInt(D.YardPK.Speed()*3.6)),1152,621,44,WPK,1);
        Label(TEXT("KM/H"),1170,644,16,IcePK);
        return;
    }
    Rect(0,0,1280,720,FLinearColor(.001f,.002f,.008f,.38f));
    Rect(49,47,446,620,InkPK);Rect(49,47,6,620,IcePK);
    Label(TEXT("PUCHI"),81,72,54,WPK);Label(TEXT("KART"),255,72,54,GoldPK);
    Label(TEXT("MUNDO LIBRE   /   MENÚ"),82,139,17,IcePK,0,true,365,true);
    const TCHAR* const LabelsPK[]={TEXT("Gran Premio"),TEXT("Carrera libre"),TEXT("Crear sala online"),
        TEXT("Entrar con invitación"),TEXT("Local   /   2 jugadores"),TEXT("Crear sala LAN"),TEXT("Configuración"),TEXT("Salir del juego")};
    for(int n=0;n<8;++n) {
        const bool FocusPK=D.HubChoicePK==n;
        const float TopPK=182.f+52.f*n;
        if(FocusPK)Rect(70,TopPK,404,46,IcePK);
        Label(FString::Printf(TEXT("0%d"),n+1),84,TopPK+13,18,FocusPK?InkPK:FogPK);
        Label(LabelsPK[n],132,TopPK+9,25,FocusPK?InkPK:WPK,0,false,313);
    }
    Label(D.UsePad?TEXT("A   ELEGIR      B   VOLVER"):TEXT("INTRO   ELEGIR      ESC   VOLVER"),83,619,17,GoldPK,0,true,380);
    if(D.NoticeLeft>0.f)Label(D.Notice,858,595,21,GoldPK,.5f,true,647);
}
void APKDisplay::ReactionsPK(APKDriver& D) {
    if(D.Page!=EPKPage::Race || D.IntroLeft>0.f)return;
    const auto ViewPK=D.Race.CarPose(ViewerPK);
    for(int i=0;i<pk::Drivers;++i) {
        const double LeftPK=D.GesturesPK[i].visible;
        if(LeftPK<=0.)continue;
        const auto& RunnerPK=D.Race.cars[i];
        const auto PosePK=D.Race.CarPose(i);
        const double MetersPK=FVector::Distance(PK::Position(ViewPK),PK::Position(PosePK))*.01;
        if(MetersPK>52.||RunnerPK.falling)continue;
        const FVector ProjectedPK=Canvas->Project(D.EmoteAnchorPK(i));
        if(ProjectedPK.Z<=0. || ProjectedPK.X<0. || ProjectedPK.X>Canvas->SizeX || ProjectedPK.Y<0. || ProjectedPK.Y>Canvas->SizeY)continue;
        const float U=float((ProjectedPK.X-OX)/K),V=float((ProjectedPK.Y-OY)/K);
        const float T=float(pk::Gesture::Clip-LeftPK);
        const float SizePK=FMath::Max(34.f,82.f-float(MetersPK)*1.6f)*
            FMath::Clamp(float(LeftPK)*7.f,0.f,1.f)*(1.f+.17f*FMath::Sin(T*16.f)*FMath::Exp(-T*4.f));
        Photo(D.GraphicPK(TEXT("Emote")),U-.5f*SizePK,V-SizePK-6.f,SizePK);
    }
}
void APKDisplay::Workshop(APKDriver& D) {
    Rect(30,30,382,610,InkPK);Rect(30,30,6,610,IcePK);
    Rect(44,30,368,6,GoldPK);
    Label(TEXT("PUCHI"),59,50,51,WPK);Label(TEXT("KART"),216,50,51,IcePK);
    const bool Lobby=D.SessionPK.Active();
    const bool Guest=Lobby&&!D.SessionPK.Server();
    const bool Voted=D.SessionPK.LocalReady();
    const TCHAR* ActionPK=!Lobby?TEXT("SALIR A PISTA"):D.SessionPK.Slot()<0?TEXT("CONECTANDO..."):
        D.SessionPK.CanStart()?TEXT("INICIAR CARRERA"):Voted?TEXT("CANCELAR LISTO"):TEXT("LISTO");
    Label(Lobby?TEXT("SALA DE ESPERA  /  PK13"):TEXT("TALLER   /   150 CC"),61,110,16,GoldPK,0,true,315,true);
    const TCHAR* Fields[]={TEXT("Piloto"),TEXT("Vehículo"),TEXT("Modo"),D.Cup?TEXT("Copa"):TEXT("Circuito"),TEXT("Cambio"),TEXT("Configuración"),ActionPK};
    const TCHAR* Choices[]={PK::Pilots[D.Pilot].Name,PK::Vehicles[D.Vehicle].Name,D.SplitPK?TEXT("Local 2P"):D.Cup?TEXT("Gran Premio"):TEXT("Carrera libre"),
        Guest&&D.SessionPK.Slot()<0?TEXT("Esperando"):D.Cup?(D.SeriesPK==1?TEXT("Medianoche"):TEXT("Horizonte")):PK::Maps[D.Map].Name,D.Auto?TEXT("Asistido"):TEXT("Manual"),D.UsePad?TEXT("View"):TEXT("F2"),TEXT("")};
    for(int i=0;i<7;++i) {
        const float Y=148+47*i;const bool Hot=D.Row==i;
        Rect(53,Y,342,41,Hot?IcePK:(i==6?GoldPK:SlatePK));
        const bool Accent=Hot||i==6;
        Label(Fields[i],i==6?224:67,Y+9,i==6?23:19,Accent?InkPK:FogPK,i==6?.5f:0,false,310);
        if(i!=6) {
            Label(Choices[i],363,Y+9,22,Hot?InkPK:WPK,1,false,181);
            if(Hot)Label(TEXT(">"),385,Y+9,21,InkPK,1,false);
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
    const FString ModePK=D.Cup?FString::Printf(TEXT("%s   /   4 CARRERAS"),D.CupTitlePK()):
        Guest&&D.SessionPK.Slot()<0?TEXT("INVITADO   /   150 CC"):FString::Printf(TEXT("%s  /  %d VUELTAS  /  150 CC"),PK::Maps[D.Map].Name,D.Map==2?2:3);
    Label(ModePK.ToUpper(),457,48,21,WPK,0,true,480,true);
    StationPK(D,998,30);
    Rect(441,98,514,41,InkPK);
    if(D.InternetPendingPK) {
        Label(D.InternetStatusPK,455,108,18,IcePK,0,true,477);
    }else if(Lobby && D.InternetModePK) {
        Label(FString::Printf(TEXT("PRIVADA EOS  %d/8  %s"),D.SessionPK.Count(),Guest?TEXT("INVITADO"):TEXT("C COPIAR CÓDIGO")),455,108,18,IcePK,0,true,477);
    }else if(Lobby) {
        Label(FString::Printf(TEXT("%s    %d/8    TCP %d"),Guest?TEXT("INVITADO"):TEXT("ANFITRIÓN"),
            D.SessionPK.Count(),D.PortPK),455,108,18,IcePK,0,true,477);
    }else if(D.SplitPK){
        Label(FString::Printf(TEXT("P2  J/K %s    U/I %s    AUTO"),PK::Pilots[D.PilotTwo].Name,PK::Vehicles[D.VehicleTwo].Name),455,108,18,GoldPK,0,true,477);
    }else Label(D.UsePad?TEXT("Y LOCAL 2P    X ONLINE    J UNIRSE"):TEXT("O ONLINE   J UNIRSE   H LAN   L LOCAL 2P"),456,108,18,IcePK,0,true,477);
    if(Lobby) {
        const auto& RoomPK=D.SessionPK;
        const auto& SeatsPK=RoomPK.Setup();
        int VotesPK=0;
        Rect(805,150,436,356,InkPK);Rect(805,150,436,3,IcePK);
        Label(TEXT("PARRILLA"),823,162,20,WPK,0,true,205,true);
        for(int i=0;i<pk::Drivers;++i) {
            const float TopPK=193.f+i*34.f;
            const bool SelfPK=i==RoomPK.Slot();
            const bool ReadyPK=RoomPK.IsReady(i);
            VotesPK+=int(ReadyPK);
            if(SelfPK){Rect(810,TopPK,426,32,SlatePK);Rect(810,TopPK,3,32,IcePK);}
            Label(FString::FromInt(i+1),822,TopPK+7,16,SelfPK?IcePK:FogPK);
            if(!RoomPK.Occupied(i)){Label(TEXT("Libre"),877,TopPK+7,16,FogPK);continue;}
            const auto& PickPK=PK::Pilots[SeatsPK.pilots[i]];
            Photo(D.Icon(PickPK.Id),842,TopPK,31);
            Label(PickPK.Name,877,TopPK+6,17,WPK,0,true,119);
            Label(PK::Vehicles[SeatsPK.cars[i]].Name,1003,TopPK+7,15,FogPK,0,true,94);
            Label(SelfPK?TEXT("TÚ"):i==0?TEXT("HOST"):TEXT(""),1145,TopPK+8,13,GoldPK,1,true,43);
            Label(ReadyPK?TEXT("Listo"):TEXT("Espera"),1224,TopPK+6,17,ReadyPK?IcePK:FogPK,1,true,71);
        }
        Label(FString::Printf(TEXT("%d / %d  LISTOS"),VotesPK,RoomPK.Count()),1224,163,17,IcePK,1);
        const TCHAR* HintPK=RoomPK.Slot()<0?TEXT("Conectando con el anfitrión..."):RoomPK.Count()<2?TEXT("Esperando a otro piloto"):
            RoomPK.CanStart()?TEXT("¡Todos listos! Inicia la carrera"):!Voted?TEXT("Elige tu vehículo y confirma"):
            Guest?TEXT("El anfitrión dará la salida"):TEXT("Faltan pilotos por confirmar");
        Label(HintPK,823,475,17,GoldPK,0,true,399);
    }
    if(D.Cup && D.NoticeLeft<=0.f) {
        FString ProgrammePK;
        for(int n=0;n<pk::HeatCount;++n) {
            if(n)ProgrammePK+=TEXT("    /    ");
            ProgrammePK+=PK::Maps[pk::Course(D.SeriesPK,n,D.Map)].Name;
        }
        Rect(438,515,796,36,InkPK);
        Label(ProgrammePK.ToUpper(),836,523,17,IcePK,.5f,true,760,true);
    }
    const bool VehiclesTab=D.Row==1;
    const int Num=VehiclesTab?pk::VehicleCount:pk::PilotCount;
    const int Selected=VehiclesTab?D.Vehicle:D.Pilot;
    const float Width=FMath::Min(VehiclesTab?92.f:47.f,800.f/Num);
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
    if(Lobby) {
        Label(FString::Printf(TEXT("%s    %s"),D.UsePad?TEXT("Cruceta   Elegir    A   Confirmar    B"):TEXT("Flechas   Elegir    Intro   Confirmar    Esc"),
            Voted?TEXT("Cancelar listo"):Guest?TEXT("Salir de la sala"):TEXT("Cerrar sala")),50,668,17,WPK,0,true,770);
        Label(FString::Printf(TEXT("%s   %s"),D.UsePad?TEXT("START"):TEXT("ESPACIO"),ActionPK),1225,665,21,GoldPK,1,true,387);
    } else {
        Label(D.UsePad?TEXT("Cruceta   Elegir       A   Confirmar       LB / RB   Radio       B   Volver"):TEXT("Flechas   Elegir       Intro   Confirmar       Re Pág / Av Pág   Radio       Esc   Volver"),50,668,17,WPK,0,true,856);
        Label(D.UsePad?TEXT("START   CORRER  >"):TEXT("ESPACIO   CORRER  >"),1225,665,22,GoldPK,1);
    }
}
void APKDisplay::Route(APKDriver& D,float X,float Y,float W,float H,bool Live) {
    const int N=D.Outline.Num();if(N<2||D.Race.length<=0)return;
    auto Point=[&](int I){return FVector2D(X,Y)+D.Outline[I%N]*FMath::Min(W,H);};
    for(int j=0;j<2;++j)for(int i=0;i<N;i+=2) {
        auto A=Point(i),B=Point(i+2);
        Bar(A.X,A.Y,B.X,B.Y,j?3:7,j?FogPK:InkPK);
    }
    const auto FlagPK=Point(0);
    const float FlagX=FlagPK.X,FlagY=FlagPK.Y;
    Rect(FlagX-2,FlagY-26,4,27,InkPK);
    Rect(FlagX-1,FlagY-25,2,25,WPK);
    Rect(FlagX,FlagY-26,20,15,InkPK);
    for(int RowPK=0;RowPK<3;++RowPK)for(int ColPK=0;ColPK<4;++ColPK)
        Rect(FlagX+2+ColPK*4,FlagY-25+RowPK*4,4,4,(RowPK+ColPK)%2?InkPK:WPK);
    if(!Live)return;
    auto ProjectPK=[&](const pk::Pose& Pose) {
        return FVector2D(X,Y)+(FVector2D(Pose.x,Pose.y)-D.MapCenterPK)*(FMath::Min(W,H)/D.MapSizePK);
    };
    // Keep the player fixed. Separate tightly packed rivals just enough to count them.
    FVector2D Marks[pk::Drivers];
    for(int i=0;i<pk::Drivers;++i){
        const auto Anchor=ProjectPK(D.Race.CarPose((i+ViewerPK)%pk::Drivers));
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
        const auto P=ProjectPK(D.Race.ShotPose(Shot));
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
            Label(D.Cup?FString(D.CupTitlePK()).ToUpper():FString(TEXT("CARRERA LIBRE")),104,516,20,IcePK,0,true,564,true);
            Label(D.RaceName().ToUpper(),93,540,65,WPK,0,true,908,true);
            const FString Description=FString::Printf(TEXT("%.2f KM    /    8 PILOTOS    /    %d VUELTA%s    /    150 CC"),
                R.length*.001,R.lapsToRun,R.lapsToRun==1?TEXT(""):TEXT("S"));
            Label(Description.Replace(TEXT("."),TEXT(",")),84,621,20,WPK,0,true,857,true);
            Label(GuestView?TEXT("3x Y / TRIÁNGULO O N    EMOTE"):D.UsePad?
                TEXT("3x Y / TRIÁNGULO    EMOTE      MANTÉN PARA MIRAR ATRÁS"):
                TEXT("3x T    EMOTE"),640,690,16,FogPK,.5f,true,880);
            LoadingPK(D);
            if(D.SessionPK.Started()&&!D.SessionPK.Running())Label(TEXT("SINCRONIZANDO PILOTOS"),640,83,23,IcePK,.5f);
            if(D.NoticeLeft>0)Label(D.Notice,640,145,22,GoldPK,.5f);
        }
        return;
    }
    if(C.finished){
        Rect(42,544,310,108,InkPK);Rect(42,544,6,108,C.place<=4?GoldPK:FogPK);
        Label(FString::Printf(TEXT("%dº"),C.place),68,557,68,GoldPK);
        Label(FString::Printf(TEXT("+%d PTS"),C.dnf?0:pk::Awards[FMath::Clamp(C.place,1,8)-1]),195,561,32,WPK);
        Label(C.runOver>0?TEXT("¡UY!"):TEXT("META"),195,603,20,FogPK);
        return;
    }
    auto Slot=[&](pk::Item Value,int Uses,float X,float Y,float Radius,pk::FaceTimer RollPK) {
        const bool Filled=Value!=pk::Item::None;
        Disk(X,Y,Radius,InkPK);Disk(X,Y,Radius-3,Filled?IcePK:SlatePK);Disk(X,Y,Radius-6,InkPK);
        if(!Filled)return;
        const float Size=Radius*1.46f;
        if(Value==pk::Item::Buddha) {
            const int FacePK=RollPK.face<0?int(R.time*16.)%4:RollPK.face;
            if(auto* ImagePK=D.Icon(PK::Items[int(Value)]))
                DrawTexture(ImagePK,OX+(X-Size*.5f)*K,OY+(Y-Size*.5f)*K,Size*K,Size*K,
                    .5f*(FacePK%2),.5f*(FacePK/2),.5f,.5f,FLinearColor::White,BLEND_Translucent);
            if(RollPK.left>0.) {
                const float U=X+Radius*.72f,V=Y+Radius*.62f;
                Disk(U,V,16,InkPK);
                Label(FString::Printf(TEXT("%d"),int(FMath::CeilToInt(RollPK.left))),U,V-10,19,
                    RollPK.left<=1.?RosePK:GoldPK,.5f);
            }
        } else Photo(D.Icon(PK::Items[int(Value)]),X-Size*.5f,Y-Size*.5f,Size);
        if(Uses>1) {
            Disk(X+Radius*.67f,Y+Radius*.66f,14,InkPK);
            Label(FString::Printf(TEXT("×%d"),Uses),X+Radius*.67f,Y+Radius*.66f-9,16,GoldPK,.5f);
        }
    };
    // Reel animation never consumes a simulation RNG draw.
    const int Spinner=C.roulette>0?C.rouletteSlot:-1;
    constexpr int ChoicesPK=pk::ItemCount-1;
    const int Reel=1+FMath::Clamp(int((1.-C.roulette/pk::RouletteDuration)*ChoicesPK*2.),0,ChoicesPK*2-1)%ChoicesPK;
    Slot(Spinner==0?pk::Item(Reel):C.item,Spinner==0?1:C.uses,94,88,55,Spinner==0?pk::FaceTimer{}:C.face);
    Slot(Spinner==1?pk::Item(Reel):C.reserve,Spinner==1?1:C.reserveUses,183,70,35,Spinner==1?pk::FaceTimer{}:C.reserveFace);
    if(C.buddha>0.) {
        Rect(36,193,249,8,InkPK);
        Rect(36,193,249.f*float(C.buddha/pk::BuddhaDuration),8,GoldPK);
    }
    if(C.item!=pk::Item::None&&Spinner!=0) {
        Rect(36,153,249,32,InkPK);
        static const TCHAR* const FaceNamesPK[]={TEXT("Muy alegre"),TEXT("Normal"),TEXT("Triste"),TEXT("Enojada")};
        const TCHAR* CaptionPK=C.item==pk::Item::Buddha?FaceNamesPK[FMath::Clamp(C.face.face,0,3)]:PK::Rewards[int(C.item)];
        Label(CaptionPK,48,160,16,WPK,0,true,147);
        const FString UseKeyPK=GuestView?D.BindingPK(7,1)+TEXT(" / O"):D.BindingPK(7,D.UsePad);
        Label(UseKeyPK,276,159,17,IcePK,1,true,75);
    }
    const double WarningDistancePK=R.HazardAhead(C.distance);
    if(WarningDistancePK>0.) {
        const bool TrainPK=R.train.enabled;
        const FString GuidePK=FString::Printf(TEXT("%s   %d M"),TrainPK?TEXT("TREN"):TEXT("<<  DERRUMBE"),
                                              int(FMath::CeilToInt(WarningDistancePK)));
        Rect(507,28,266,38,InkPK);
        Rect(507,28,5,38,GoldPK);
        Label(GuidePK,640,35,21,GoldPK,.5f,true,249);
    }
    else if(D.RadioCard>0)StationPK(D,512,29);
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
            *D.BindingPK(C.recommended>C.gear?4:5,D.UsePad)),
            1058,528,20,GoldPK,.5f,true,200);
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
        const int PadHint=(GuestView||D.UsePad)?1:0;
        const FString TipPK=GuestView?FString::Printf(TEXT("%s / I  Gas    %s / SHIFT DER  Derrape    %s / O  Objeto"),
            *D.BindingPK(0,1),*D.BindingPK(6,1),*D.BindingPK(7,1)):
            FString::Printf(TEXT("%s  Gas    %s / %s  Marchas    %s  Derrape    %s  Objeto"),
            *D.BindingPK(0,PadHint),*D.BindingPK(5,PadHint),*D.BindingPK(4,PadHint),
            *D.BindingPK(6,PadHint),*D.BindingPK(7,PadHint));
        Label(TipPK,640,631,18,WPK,.5f,true,600);
    }
}

void APKDisplay::Results(APKDriver& D) {
    bool End=D.Page==EPKPage::Cup;
    const float Center=OX;
    if(!End)OX-=235.f*K;
    Bar(312,119,966,119,2,IcePK);
    Label(End?FString(D.CupTitlePK()).ToUpper():D.RaceName(),312,65,40,WPK,0,true,480,true);
    Label(End?TEXT("GENERAL"):D.Cup?FString::Printf(TEXT("GP   %d / 4"),D.Round+1):D.SessionPK.Active()?TEXT("ONLINE"):TEXT("LIBRE"),970,80,19,GoldPK,1);
    Label(TEXT("POS."),318,136,16,FogPK);Label(TEXT("PILOTO"),439,136,16,FogPK);
    Label(End?TEXT("VICTORIAS"):TEXT("TIEMPO"),820,136,16,FogPK,1);
    if(!End)Label(TEXT("PTS"),884,136,16,FogPK,1);
    Label(TEXT("TOTAL"),955,136,16,FogPK,1);

    for(int i=0;i<8;++i) {
        int P=End?D.Overall(i):D.TablePK.last[i];
        float Y=169+(P-1)*51;
        const auto Col=i==ViewerPK?IcePK:D.SplitPK&&i==1?GoldPK:WPK;
        if(i==ViewerPK||(D.SplitPK&&i==1))Bar(312,Y+8,312,Y+36,4,Col);
        Label(FString::FromInt(P),327,Y+9,25,Col,0,true);
        Photo(D.Icon(PK::Pilots[D.Grid[i]].Id),370,Y+1,44);
        Label(PK::Pilots[D.Grid[i]].Name,437,Y+10,23,Col,0,true,225);
        Label(End?FString::FromInt(D.TablePK.wins[i]):(D.Race.cars[i].dnf?TEXT("DNF"):D.Race.cars[i].finished?RaceClockPK(D.Race.cars[i].finishTime):TEXT("En pista")),820,Y+11,21,Col,1,true,136);
        if(!End)Label(FString::Printf(TEXT("+%d"),D.Race.cars[i].dnf?0:pk::Awards[FMath::Clamp(P,1,8)-1]),884,Y+11,21,Col,1,true);
        Label(FString::FromInt(D.TablePK.points[i]),952,Y+10,24,i==ViewerPK?IcePK:GoldPK,1,true);
    }
    FString Next=End||!D.Cup?TEXT("Taller"):D.Round==3?TEXT("Ver campeón"):TEXT("Próxima carrera");
    if(D.SessionPK.Active()) {
        Next=FString::Printf(TEXT("Volver a la sala  /  %d s"),FMath::CeilToInt(D.ResultsDelayPK));
        if(D.MoreHeatsPK())
            Next=FString::Printf(TEXT("Siguiente   /   %s   /   %d s"),PK::Maps[pk::Course(D.SeriesPK,D.Round+1,D.Map)].Name,FMath::CeilToInt(D.ResultsDelayPK));
        else if(D.Cup&&!End)Next=TEXT("Ver clasificación general");
        if(D.ResultsDelayPK<=0.f)Next=TEXT("Sincronizando resultados...");
        Label(TEXT("La sala se mantiene abierta"),640,651,17,IcePK,.5f);
    }
    const FString PrefixPK=D.SessionPK.Active()&&(D.MoreHeatsPK()||D.ResultsDelayPK<=0.f)?FString():FString(D.UsePad?TEXT("A    "):TEXT("INTRO    "));
    Label(PrefixPK+Next,640,611,23,GoldPK,.5f,true,610);
    OX=Center;
}
void APKDisplay::Overlay(APKDriver& D) {
    if(D.Page==EPKPage::Pause) {
        Rect(426,129,428,450,InkPK);Rect(426,129,428,5,IcePK);
        Label(TEXT("PAUSA"),640,159,39,WPK,.5f);
        const TCHAR* Lines[]={TEXT("Continuar"),D.Auto?TEXT("Cambio asistido"):TEXT("Cambio manual"),TEXT("Configuración"),TEXT("Reiniciar carrera"),TEXT("Volver al taller")};
        for(int i=0;i<5;++i) {
            float Y=231+i*60;
            Rect(456,Y,368,51,i==D.PauseRow?GoldPK:SlatePK);
            Label(Lines[i],640,Y+13,22,i==D.PauseRow?InkPK:WPK,.5f,false,341);
        }
    }
    if(D.Dev) {
        Rect(780,80,474,520,InkPK);
        Label(TEXT("PUCHI  /  DEV"),802,101,24,IcePK);
        Label(FString::Printf(TEXT("%.1f FPS    %u    %.0f m"),D.SmoothedFpsPK,D.Seed+uint32(D.Round),D.Race.cars[0].distance),803,142,16,WPK);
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

void APKDisplay::OptionsPK(APKDriver& D){
    const bool ControlsPK=D.SettingsPK==2;
    Rect(0,0,1280,720,FLinearColor(.002f,.004f,.009f,.73f));
    Rect(192,32,896,653,FLinearColor(.008f,.014f,.031f,.96f));
    Bar(192,32,1088,32,4,IcePK);
    Label(ControlsPK?TEXT("CONTROLES"):TEXT("CONFIGURACIÓN"),231,59,36,WPK,0,true,633,true);
    Label(FString::Printf(TEXT("%d MANDOS"),D.ConnectedPK),1046,69,18,IcePK,1);
    if(ControlsPK){
        Label(TEXT("ACCIÓN"),236,111,17,FogPK);
        Label(TEXT("TECLADO"),664,111,17,FogPK,.5f);
        Label(TEXT("MANDO"),918,111,17,FogPK,.5f);
        for(int i=0;i<APKDriver::ActionsPK+2;++i){
            const float Y=136+i*34.f;
            const bool Hot=D.OptionPK==i;
            if(Hot)Rect(224,Y,834,32,SlatePK);
            const TCHAR* Field=i<APKDriver::ActionsPK?ActionNamesPK[i]:i==APKDriver::ActionsPK?TEXT("Restaurar controles"):TEXT("Volver");
            Label(Field,236,Y+6,19,Hot?GoldPK:WPK,0,true,272);
            if(i>=APKDriver::ActionsPK)continue;
            for(int j=0;j<2;++j){
                const bool On=Hot&&j==D.InputColumnPK;
                const float X=664+254.f*j;
                if(On)Rect(X-119,Y,238,32,D.CapturePK?GoldPK:IcePK);
                Label(On&&D.CapturePK?TEXT("Pulsa un botón"):D.BindingPK(i,j),X,Y+6,19,On?InkPK:WPK,.5f,!On,220);
            }
        }
        Label(D.CapturePK?TEXT("ESC / START   Cancelar asignación"):TEXT("Izq. / Der.   Columna      Intro / A   Asignar      Esc / B   Volver"),232,633,17,FogPK,0,true,810);
    }else{
        const TCHAR* Fields[]={TEXT("Volumen general"),TEXT("Música y emisoras"),TEXT("Efectos y motor"),TEXT("Gráficos"),TEXT("Controles"),TEXT("Volver")};
        for(int i=0;i<6;++i){
            const float Y=144+i*70.f;
            const bool Hot=D.OptionPK==i;
            Rect(224,Y,834,58,Hot?SlatePK:InkPK);
            if(Hot)Rect(224,Y,5,58,IcePK);
            Label(Fields[i],247,Y+16,23,Hot?IcePK:WPK);
            if(i<3){
                for(int j=0;j<20;++j)Rect(603+16*j,Y+23,13,12,j*5<D.VolumePK[i]?IcePK:FogPK*.21f);
                Label(FString::Printf(TEXT("%d%%"),D.VolumePK[i]),1031,Y+17,21,GoldPK,1);
            }else if(i==3)Label(FString::Printf(TEXT("<   %s   >"),QualityNamesPK[D.GraphicsPK]),1031,Y+16,22,GoldPK,1);
            else Label(TEXT(">"),1031,Y+16,22,GoldPK,1);
        }
        Label(TEXT("Izq. / Der.   Ajustar       Intro / A   Elegir       Esc / B   Volver"),237,615,19,FogPK,0,true,810);
    }
}
