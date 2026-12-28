#pragma once

// A visit begins on a station change. Natural track endings never retrigger an ident.
struct FPKRadio {
    struct Pick { int Channel,Track; bool Announce,RandomOffset; };
    int Channel=0;
    int History[3]={-1,-1,-1};
    double NextIdent[3]={};
    bool First=true,Played=false;
    Pick Tune(int Step,double Now,unsigned Draw) {
        if(Step) {
            if(Channel<3 && Played)NextIdent[Channel]=Now+42.;
            Played=false;
            Channel=(Channel+Step+4)%4;
        }
        if(Channel==3)return {3,0,false,false};
        const int Counts[]={6,5,4};
        const int Old=History[Channel];
        int Index=0;
        if(!First) {
            Index=int(Draw%unsigned(Counts[Channel]-(Old>=0?1:0)));
            if(Old>=0 && Index>=Old)++Index;
        }
        const bool Announce=(First||Step!=0)&&Now>=NextIdent[Channel];
        Played=Played||Announce;
        const bool MidSong=!First && Step!=0;
        First=false;
        History[Channel]=Index;
        return {Channel,Index,Announce,MidSong};
    }
};
