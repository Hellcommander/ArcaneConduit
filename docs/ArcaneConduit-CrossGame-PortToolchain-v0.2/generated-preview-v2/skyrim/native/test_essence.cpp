#include "Essence.hpp"
#include <cassert>
#include <limits>
#include <cmath>
int main(){
    ACport::Essence e;
    assert(!e.Spend(0,1) && !e.Spend(1,1) && e.Get(1)==0);
    assert(e.Configure(1,2,5,15,0,0,.25,false));
    assert(e.Configure(2,1,0,0,0,0,0,false));
    assert(e.Max(1)==130 && e.Max(2)==100);
    assert(e.Begin(1,0,80) && e.Begin(1,1,80)); // both hands, one pool
    assert(e.Get(1)==10 && e.Get(2)==100);
    assert(!e.Begin(1,0,1) && !e.Spend(1,14));
    assert(e.Cancel(1,1) && !e.Cancel(1,1) && e.Get(1)==70);
    assert(e.Commit(1,0) && !e.Commit(1,0));
    assert(e.Tick(1,1)==70 && e.Rate(1)==0);
    assert(std::abs(e.Tick(1,1)-71.95f)<.001);
    assert(e.Configure(1,1,0,0,0,0,0,false)); // gear removal does not grant fresh pool
    assert(e.Max(1)==100 && e.Get(1)<100);
    assert(!e.Spend(1,-1) && !e.Spend(1,std::numeric_limits<float>::infinity()));
    e.Reset(); assert(e.Get(1)==0 && e.Get(2)==0);
}
