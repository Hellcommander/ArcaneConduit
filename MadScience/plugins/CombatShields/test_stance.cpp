#include "Motion.h"
#include "Guard.h"
#include <cstdio>
#include <cassert>
using namespace CombatShields;
using namespace Motion;
V shoulder{-.2f,0,.15f};
Arm pose(Key k){return solve(Sight{}.place(k),shoulder,.271f,.240f);}
float mm(V a,V b){return 1000*std::sqrt((a-b).norm2());}
void print(V v){printf(" %.1f %.1f %.1f\n",1000*v.x,1000*v.y,1000*v.z);}
int main(){
 // World skeleton only. Sweep from standing through the low transition and
 // measure the actual collision vertices with an upright handle.
 float lowest=10,step=0;
 int catches=0,total=0;
 for(const auto& key:raiseKeys){
    Arm prev{};
    for(int cm=110;cm>=18;--cm){
        const float h=cm*.01f;
        const V joint{-.2f,0,.025f};
        const auto a=solve(Sight{}.place(key),joint,.271f,.24f,h);
        Bash::Pose plate{a.grip+V{0,0,h},a.right,a.front,cross(a.right,a.front)};
        assert(plate.up.z>.9999f);
        assert(plate.valid());
        assert(std::abs(mm(joint,a.elbow)-271)<.01f && std::abs(mm(a.elbow,a.wrist)-240)<.01f);
        if(cm<110)step=std::max(step,mm(prev.grip,a.grip));
        prev=a;
        if(cm>=86)assert(mm(a.grip,solve(Sight{}.place(key),joint,.271f,.24f).grip)<.001f);
        for(auto& v:Bash::Plate::points){
            float height=plate.origin.z+(v[0]*plate.right.z+v[2]*plate.up.z)*Bash::Plate::unit;
            lowest=std::min(lowest,height);
        }
        if(cm<=41 && &key==&raiseKeys[16]){
            for(float height:{.20f,.33f,.45f}){
                V target{0,0,height};
                ++total;
                if(trace(plate,target+V{0,4,0},target,CombatShields::Strike::projectile,false)==Surface::plate)++catches;
            }
        }
    }
 }
 printf("low guard min rim %.4f m max grip step %.2f mm frontal rays %d/%d\n",lowest,step,catches,total);
 if(lowest<.02f || step>35 || total!=72 || catches!=total)return 1;
 auto g=pose(raiseKeys[16]);
 print(g.elbow); print(g.wrist);print(g.grip);
 Bash::Pose p{g.grip,g.right,g.front,{0,0,1}};
 for(float z:{0.f,.342f,.42f})for(float x:{0.f,.25f,.35f}){
 V end{x,0,z}; printf("%.3f %.3f surface %d\n",x,z,int(trace(p,end+V{0,4,0},end,CombatShields::Strike::projectile,true)));
 }
 int bad=0;
 for(int hz:{30,60,90,120,144}){
 float dt=1.f/hz,peak=0,el=0,yaw=0,next=0;int count=0;
 for(bool down:{false,true})for(int i=0;i<=hz*16/60;i++)for(bool recoil:{false,true}){
 Track t;
 for(int j=0;j<hz;j++)t.step(dt,down,false,false);
 for(int j=0;j<i;j++)t.step(dt,!down,false,recoil && j==i-1);
 auto old=t.last;
 auto k=t.step(dt,!down,true,false);
 auto a=pose(old),b=pose(k);
 if(!recoil){
 ++count;
 peak=std::max(peak,mm(a.grip,b.grip));el=std::max(el,mm(a.elbow,b.elbow));
 yaw=std::max(yaw,std::abs(Sight{}.place(old).yaw-Sight{}.place(k).yaw)*57.29578f);
 if(mm(a.grip,b.grip)>.01f || mm(a.elbow,b.elbow)>.01f)bad++;
 }
 for(int j=1;j<hz;j++){
 auto prev=b;k=t.step(dt,!down,false,false); b=pose(k);
 assert(std::abs(mm(b.elbow,shoulder)-271)<.01f && std::abs(mm(b.elbow,b.wrist)-240)<.01f);
 if(j*dt<=.1f)next=std::max(next,mm(prev.grip,b.grip));
 if(j*dt>=.10f && j*dt<=.30f && !recoil){
 auto ref=mix(sample(bashKeys,j*dt),sample(braceBashKeys,j*dt),t.brace);
 assert(mm(pose(ref).grip,b.grip)<.01f);
 }
 }
 }
 printf("%d Hz n=%d onset grip %.3f elbow %.3f yaw %.3f next100ms max step %.2f\n",hz,count,peak,el,yaw,next);
 }
 printf("onset failures %d\n",bad);return bad?1:0;
}
