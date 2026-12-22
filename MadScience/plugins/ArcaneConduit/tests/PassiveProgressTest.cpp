#include "../src/PassiveProgress.h"
#include <cassert>
#include <cstdio>

int main() {
    using namespace ARC::Passive;
    for (int level:{1,2,5,6,50,101,1000,10000,10001}) {
        int last=0;
        for (int cycle=0;cycle<=401;++cycle) {
            Sync({level,cycle});
            int b=progress.load();
            assert(b>=last && b<=19999);
            assert(RankAt(0,b)==0 && RankAt(1,b)==1+b/5);
            assert(RankAt(20,b)==20+b/5);
            assert(RankAt(MaxStored,b)==Cap(b));
            assert(RankAt(MaxStored,b,100)==Cap(b,100));
            assert(Slow(Cap(b))<=60 && Touch(Cap(b))<=.30f);
            assert(Lifetime(Cap(b))<=3.f);
            last=b;
        }
    }
    Sync({101,4});
    assert(progress.load()==200 && Cap(progress.load())==120 && RankAt(1,progress.load())==41);
    Sync({1,0});
    assert(Cap(progress.load())==20 && RankAt(5,progress.load(),100)==5);
    assert(CastFactor(false)==1.f && CastFactor(true)<1.f && Touch(0)==0 && Slow(0)==0);
    std::puts("Passive progression, disabled ranks, limits, deep cycles and save rollback passed");
}
