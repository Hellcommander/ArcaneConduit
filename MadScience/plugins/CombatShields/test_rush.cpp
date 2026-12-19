#include "Rush.h"
#include <cassert>
using namespace CombatShields;
int main(){
    for(int fps:{30,60,90,120,144}) {
        Rush r;
        float damage=0; int hits=0;
        auto move=[&](float y,bool held=true,bool sprint=true) {
            Bash::Pose pose{{0,y+.4f,1},{1,0,0},{0,1,0},{0,0,1}};
            return r.step(1.f/fps,held,sprint,"shield",{0,y,0},{0,1,0},pose);
        };
        for(int i=0;i<=2*fps;i++){
            auto tick=move(6.f*i/fps);
            if(tick.seconds>0){damage+=Rush::damage(24,tick);++hits;}
        }
        assert(hits>=17 && hits<=20 && damage>113 && damage<131);
        for(int i=0;i<fps;i++)assert(!move(12).seconds);
        for(int i=0;i<fps;i++)assert(!move(12-6.f*i/fps).seconds);
        for(int i=0;i<fps;i++)assert(!move(6+6.f*i/fps,false).seconds);
        for(int i=0;i<fps;i++)assert(!move(12+6.f*i/fps,true,false).seconds);
        for(int i=0;i<fps;i++)assert(!move(100+2.f*i/fps).seconds);
        assert(!r.step(.5f,true,true,"shield",{},{},{}).seconds);
    }
}