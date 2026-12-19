#include "../plugins/ArcaneConduit/src/BombCarrier.h"
#include <cassert>
#include <cstdio>
struct Point {
    float z;
    Point operator+(Point p) const {return {z+p.z};}
    Point operator-(Point p) const {return {z-p.z};}
    Point operator*(float t) const {return {z*t};}
};
int main() {
    using namespace ARC::BombCarrier;
    assert(Key("MS_ABomb_02_Calm_Grenade") && !Key("") && !Key("../unknown"));
    assert(Units("salvo")==3 && Units("lob")==1 && !Units("other"));
    for (int i=1;i<=5;i++) {
        assert(Rank(i,"direct")==i && Rank(i,"salvo")==std::min(5,i+2));
        assert(Cost(i,"direct")>Cost(i-1,"direct"));
        assert(Cost(i,"lob")>Cost(i,"direct") && Cost(i,"salvo")>3*Cost(i,"lob"));
        assert(!Cost(i,"unknown"));
    }
    assert(Height("direct",35)==0 && Height("lob",35)==5);
    assert(Path(Point{1},Point{3},0,5).z==1 && Path(Point{1},Point{3},1,5).z==3);
    assert(Path(Point{1},Point{3},0.5f,5).z==7);
    puts("BombCarrier passed all five ranks, modes, costs, keys and arcs");
}
