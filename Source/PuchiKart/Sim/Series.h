#pragma once
#include "Race.h"

namespace pk {
// Zero is a single heat. Room members share one numbered programme.
constexpr int SeriesCount=2, HeatCount=4;
constexpr double Intermission=8.;
constexpr int Courses[SeriesCount][HeatCount]={{0,1,2,3},{11,8,9,10}};
constexpr int Awards[Drivers]={15,12,10,8,6,4,2,1};
inline int Course(int series,int heat,int single) {
    return series>=1 && series<=SeriesCount && heat>=0 && heat<HeatCount ?
        Courses[series-1][heat] : single;
}
struct Standings {
    int points[Drivers]{},wins[Drivers]{},last[Drivers]{};
    void Add(int seat,int place,bool dnf) {
        if(seat<0 || seat>=Drivers || place<1 || place>Drivers)return;
        last[seat]=place;
        if(!dnf){points[seat]+=Awards[place-1];wins[seat]+=int(place==1);}
    }
    int Rank(int seat) const {
        int position=1;
        for(int i=0;i<Drivers;++i) {
            if(points[i]!=points[seat])position+=int(points[i]>points[seat]);
            else if(wins[i]!=wins[seat])position+=int(wins[i]>wins[seat]);
            else if(last[i]!=last[seat])position+=int(last[i]<last[seat]);
            else position+=int(i<seat);
        }
        return position;
    }
};
}
