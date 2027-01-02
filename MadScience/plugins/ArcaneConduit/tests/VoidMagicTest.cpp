#include "../src/VoidMagic.h"
#include <cassert>
#include "../src/Sanguimancy.h"
int main() {
    using namespace ARC::VoidMagic;
    static_assert(Delay(Kind::Collapse)==.48f && Delay(Kind::Unmake)==.8f);
    static_assert(Identify("RiftSeed")==Kind::None && Hits(Kind::Collapse)==2 && Hits(Kind::Unmake)==1);
    static_assert(Room(8,10,6)==2 && Room(1,24,6)==0 && Room(0,0,15)==10);
    static_assert(Radius(Kind::Bloom)==4.f && IsField("SporeLash") && IsField("DeathCapBurst"));
    ARC::Sanguimancy::Vessel blood,other;
    for(int i=1;i<15;++i) assert(!blood.Strike(float(i),1,false).burst);
    auto last=blood.Strike(15,1,false);
    assert(last.burst==65 && last.spent==15 && !blood.pressure && !other.pressure);
    blood.Strike(10,7,false);
    auto dump=blood.Strike(1,1,true);
    assert(dump.prior==1 && dump.spent==7 && blood.pressure==1 && !blood.bleed);
    blood.pressure=14;
    assert(blood.Strike(10,2,false,2).burst==10 && !blood.pressure);
    ARC::Sanguimancy::History history;
    history.Sample(100);
    for (float h:{99,97,94,90,85,79,90}) history.Sample(h);
    assert(history.Revenge()==40);
    Strain strain;
    for(int i=0;i<4;++i) assert(!strain.Charge());
    assert(strain.Charge() && !strain.stacks);
    strain.Charge(); strain.Age(10.f); assert(!strain.stacks);
    Corrosion marked;
    marked.remaining=8; marked.exposed=6; marked.bonus=.3f;
    assert(!marked.Expired(5.f) && marked.bonus>0);
    assert(!marked.Expired(1.f) && !marked.bonus);
    Seeds seeds;
    assert(!seeds.Add(6) && !seeds.Expire(19.f) && seeds.Add(4) && seeds.count==0);
    assert(!seeds.Add(5) && seeds.Expire(20.f) && seeds.count==0);
    Corrosion a,b,converged;
    assert(converged.Apply(Kind::Collapse,0,5,true)==18 && converged.stacks==7);
    assert(converged.Apply(Kind::Unmake,0,100,false)==60 && converged.stacks==20);
    assert(a.Apply(Kind::Collapse,0)==5 && a.stacks==2);
    assert(!a.Expired(7.f) && b.Apply(Kind::Collapse,1)>5);
    a.Apply(Kind::Unmake,0);
    assert(a.stacks==5 && !a.Expired(7.f) && b.stacks==2);
    for(int i=0;i<30;++i) a.Apply(Kind::Unmake,0);
    assert(a.stacks==20 && a.Expired(8.f));
}
