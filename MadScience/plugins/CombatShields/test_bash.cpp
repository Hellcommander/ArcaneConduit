#include "Bash.h"
#include <cassert>
#include <limits>
using namespace CombatShields::Bash;
int main(){
    Pose a{{0,0,1},{1,0,0},{0,1,0},{0,0,1}},b=a;
    assert(a.valid() && !Pose{}.valid());
    assert(!touches({.27f,.17f,.1f},.01f));
    assert(touches({.22f,.17f,.1f},.01f));
    assert(touches({0,.17f,-.58f},.01f));
    assert(!touches({0,0,0},.03f));
    assert(!touches({.25f,.17f,-.55f},.03f));
    assert(!touches({0,.34f,0},.02f));
    b.origin.y=.65f;
    V victim{0,.5f,1};
    assert(contact(a,a,victim,.1f)>1 && contact(b,b,victim,.1f)>1);
    assert(contact(a,b,victim,.1f)<.5f);
    assert(contact(a,b,{.9f,.5f,1},.1f)>1);
    assert(contact(a,b,{0,-.3f,1},.2f)>1);
    b.origin.y=3;
    assert(contact(a,b,victim,.1f)>1);
    b={{0,0,1},{0,-1,0},{1,0,0},{0,0,1}};
    assert(contact(b,b,{.18f,0,1},.01f)<=1);
    assert(contact(b,b,{0,.18f,1},.01f)>1);
    assert(contact(a,Pose{},victim,.1f)>1);
    assert(contact(a,b,{NAN,0,0},.1f)>1);
}
