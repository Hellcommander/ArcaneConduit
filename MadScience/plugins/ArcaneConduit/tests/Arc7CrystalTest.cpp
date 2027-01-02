#include "Arc7Crystal.h"
#include "Arc7Shots.h"
#include <cassert>
using namespace ARC::Arc7;
int main(){
    static_assert(Tint("arc7_ammo_cryogrenade")==Dust::Ice);
    static_assert(Tint("ms_abomb_poison_02_corrode_complex_grenade")==Dust::Acid);
    static_assert(Tint("psn_grenade_01_venom")==Dust::Slime);
    static_assert(Tint("arc7_ammo_fraggrenade")==Dust::Metal);
    static_assert(Tint("arc7_ammo_incendiarygrenade")==Dust::Ember);
    static_assert(Tint("arc7_ammo_flp_blast_water")==Dust::Water);
    static_assert(Tint("arc7_ammo_ms_abomb_03_healthshock_grenade")==Dust::Plasma);
    static_assert(!Tint("unknown"));
    Crystal r{unsigned(Dust::Ice),false},l{unsigned(Dust::Metal),true};
    assert(r.Accent()==unsigned(Dust::Ice));
    r.Add(0);r.Add(21);r.Add(0);l.Add(3);l.Add(23);
    assert(r.count==2 && l.count==2);
    for(unsigned i=0;i<16;++i){Queue(false,2*i+1,0x900);Queue(true,2*i+2,0x915);}
    auto right=Take(false),left=Take(true);
    assert(right.size()==16 && left.size()==16);
    for(unsigned i=0;i<16;++i){
        assert(right[i].weapon==0x900 && left[i].weapon==0x915);
        Scope round(right[i].missile);assert(current==2*i+1);
        {Scope nested(left[i].missile);assert(current==2*i+2);assert(l.Accent()==(i%2?23u:3u));}
        assert(current==2*i+1 && r.Accent()==(i%2?21u:0u));
        assert(r.Spin(.2f,1.f)>0 && l.Spin(.2f,1.f)<0 && l.Spread()>r.Spread());
    }
    assert(!current);
    for(unsigned i=0;i<100;++i)r.Add(i);
    assert(r.count==8 && l.count==2);
    assert(CordFraction(0)==1 && CordFraction(.05f)==.17f && CordFraction(.156f)==1);
    for(int i=0;i<=275;++i){
        auto size=CordFraction(i*.001f);
        assert(size>=.169f && size<=1.001f);
    }
    for(unsigned n=0;n<=8;++n){
        Crystal a{unsigned(Dust::Ice),false};
        for(unsigned i=0;i<n;++i)a.Add(i);
        Crystal b=a;b.left=true;
        const auto cursor=a.step;
        float bends[16]{};
        unsigned total=0, seen=0;
        a.Release([&](unsigned arm,float t,float bend,unsigned mat,float speed,float life){
            assert(arm==total/8 && t>0 && t<1 && speed>0 && life>0 && life<.081f);
            if(total%2 && n){assert(mat==(total/2)%n);seen|=1u<<mat;}
            else assert(mat==unsigned(Dust::Ice));
            bends[total++]=bend;
        });
        assert(total==16 && seen==(1u<<n)-1 && a.step==cursor);
        total=0;
        b.Release([&](unsigned,float,float bend,unsigned,float,float){assert(bend==-bends[total++]);});
        assert(total==16);
    }
}
