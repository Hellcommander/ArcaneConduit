#include "CatalogRuntime.hpp"
#include "Summons.hpp"
#include <cstdlib>
#include <iostream>
#define CHECK(x) do{if(!(x)){std::cerr<<"FAIL "<<__LINE__<<" "<<#x<<"\n";return 1;}}while(0)
int main(){
    using namespace ACport;
    auto& cat=BuiltinCatalog();
    CHECK(cat.Count(1)>0);
    // Every authored form can compile as a one-cell portable definition, and
    // each dynamic recipe survives even though it requires a pricing adapter.
    for(int kind:{1,5})for(int i=0;i<cat.Count(kind);++i){
        auto r=cat.At(kind,i);CHECK(r&&cat.Find(r->id)==r);
        Grid g;g.cells[0]=r->id;auto c=Compile(cat,g);
        CHECK(c.valid&&c.branches.size()==1&&c.branches[0].form==r->id);
        CHECK(c.priced==(kind==1));if(kind==1)CHECK(c.totalCost==r->cost);
        CHECK(c.branches[0].effects.size()==r->effects.size());
    }
    CatalogRuntime rt;
    CHECK(rt.SetRune(1,10,0,0,1,0)&&rt.SetRune(1,11,0,0,1,0));
    CHECK(rt.CompileWeapon(1,10)&&rt.CompileWeapon(1,11)&&rt.VirtualCount()==1);
    CHECK(rt.SetRune(1,11,0,0,1,1)&&rt.CompileWeapon(1,11)&&rt.VirtualCount()==2);
    CHECK(rt.Cost(1,10)==cat.At(1,0)->cost);rt.Forget(1);CHECK(rt.VirtualCount()==0);
    if(cat.Count(4)&&cat.Count(3)){
        Grid g;g.cells[0]=cat.At(1,0)->id;g.cells[1]=cat.At(3,0)->id;
        g.cells[2]=cat.At(4,0)->id;g.cells[3]=cat.At(1,1)->id;
        auto c=Compile(cat,g);CHECK(c.valid&&c.branches.size()==2);
        CHECK(c.branches[1].parent==0&&c.branches[1].trigger==cat.At(4,0)->id);
        CHECK(std::abs(c.totalCost-(cat.At(1,0)->cost*cat.At(3,0)->multiplier+cat.At(1,1)->cost*cat.At(4,0)->multiplier))<.001);
        g.cells[24]=cat.At(1,0)->id;CHECK(!Compile(cat,g).valid);
    }
    VirtualRecords records;auto h=records.Acquire("key","body",true);
    CHECK(h&&records.Acquire("key","body")==h&&records.Acquire("key","different")==0);
    auto save=records.Persistent();CHECK(save.size()==1&&save[0].handle==0);
    CHECK(!records.Restore(save)&&records.Release(h)&&records.Release(h));
    CHECK(records.Restore(save)&&!records.Lookup(h));
    auto h2=records.Acquire("key","body");CHECK(h2&&h2!=h);
    Summons summons;
    for(int i=0;i<500;++i){auto slot=std::to_string(i);CHECK(summons.Register(1,slot,"wisp"));CHECK(summons.Attach(1,slot,1000+i));}
    CHECK(summons.Entries(1).size()==500);
    CHECK(!summons.Attach(1,"0",55)&&!summons.Detach(1,"0",55));
    CHECK(summons.Detach(1,"0",1000));
    std::cout<<"Catalog forms="<<cat.Count(1)<<" imported="<<cat.Count(5)<<" runtime tests passed\n";
}
