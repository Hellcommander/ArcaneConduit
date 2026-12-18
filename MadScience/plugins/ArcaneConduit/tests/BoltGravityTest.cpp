#include "BoltGravity.h"
#include <cassert>
#include <cstdio>
struct V {float x,y,z;};
static void close(float a,float b,float tolerance=.001f) { assert(std::abs(a-b)<tolerance); }
int main()
{
    using namespace BoltGravity;
    for(int fps : {30,60,120,240}) for(float g : {0.f,.16f,1.f,2.f}) for(float speed : {16.f,30.f,74.f})
    for(bool launcher : {false,true}) for(bool wobble : {false,true}) {
        V dir{0,1,0},v{},last{0,speed,0};
        const float a=Acceleration(g,kDefault,launcher),dt=1.f/fps,initial=speed;
        float z=0;
        for(int i=0;i<fps;i++) {
            assert(Step(dir,speed,v,a,dt,wobble?.25f*std::sin(9.f*i*dt):0.f));
            z+=.5f*(last.z+v.z)*dt;
            close(std::hypot(v.x,v.y),initial,.003f);
            last=v;
        }
        close(z,-.5f*a,.002f);
        close(v.z,-a,.003f);
    }
    V dir{0,1,0},v{};float speed=30;
    assert(!Step(dir,speed,v,2,0,0));
    assert(!Step(dir,speed,v,NAN,.1f,0));
    close(Acceleration(1,0,false),0);
    close(Acceleration(0,1,true),0);
    close(Acceleration(1,NAN,false),1.96133f);
    close(Acceleration(1,4,false),2*kEarth);
    assert(Step(dir,speed,v,2,.1f,0));
    assert(Step(dir,speed,v,0,.1f,.25f));
    close(v.z,-.2f);
    assert(Step(dir,speed,v,4,.1f,0));
    close(v.z,-.6f);
    puts("192 flight combinations plus gravity transitions and input guards passed");
}
