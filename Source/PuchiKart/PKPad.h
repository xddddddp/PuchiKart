#pragma once

// XInput button masks. Keep the Windows SDK out of the reflected headers.
struct FPKPad {
    enum : unsigned { Up=1,Down=2,Left=4,Right=8,Menu=16,View=32,
        LB=256,RB=512,A=4096,B=8192,X=16384,Y=32768 };
    unsigned Held=0,Pressed=0;
    float LX=0,LY=0,LT=0,RT=0;
    int Slot=-1;
    bool Active(int Mask) const {return (Held&Mask)!=0;}
    bool Edge(int Mask) const {return (Pressed&Mask)!=0;}
    void Read(int Index,unsigned Buttons,int XAxis,int YAxis,int Brake,int Gas);
    static int Poll(FPKPad (&Pads)[2]);
};
