#include "../src/ChainUnits.h"
#include "../src/ChainJoint.h"
#include "../src/ChainNative.h"
#include "../src/WeaveBody.h"
#include <cstdlib>
#define CHECK(expr) do { if (!(expr)) { std::cerr<<"Failed line "<<__LINE__<<" "<<#expr<<"\n"; std::exit(1); } } while(false)
#include <iostream>
struct Point {
    float x{},y{},z{};
    Point operator+(Point b)const{return{x+b.x,y+b.y,z+b.z};}
    Point operator-(Point b)const{return{x-b.x,y-b.y,z-b.z};}
    Point operator*(float t)const{return{x*t,y*t,z*t};}
    float Dot(Point b)const{return x*b.x+y*b.y+z*b.z;}
};
using namespace ARC::ChainDynamics;
Line<Point> cable(int n=8) {
    Line<Point> a;
    for(int i=0;i<n;i++) {
        Point p{float(i)/(n-1),0,0};
        a.joints.push_back({p,p,p});
    }
    return a;
}
void nativeLifecycle(){
    using namespace ARC::ChainDynamics::Native;
    struct Backend {
        unsigned created{},removed{},stale{none};
        bool fail{},settled{true};
        bool ready(Pair) const {return settled;}
        bool matches(Joint e) const {return e.id!=stale;}
        bool active(Joint e) const {return matches(e) && !fail;}
        Joint create(Pair p) {return {p,++created,this};}
        void drop(Joint e){CHECK(e.id!=stale && e.data==this);++removed;}
    };
    for(unsigned run=0;run<100;++run) {
        Backend api;
        Table t;
        auto lease=registry.acquire(1,2,3,true);
        CHECK(lease);
        Plan plan{};
        for(unsigned k=0;k<6;++k) {
            plan[k]={10+k,11+k,.12f};
            t.publish(&api,lease,plan);
            t.sync(&api,api);t.sync(&api,api);
            CHECK(api.created==k+1 && !api.removed);
            for(unsigned j=0;j<=k;++j) CHECK(t.rows[0].owned[j].id==j+1);
        }
        for(unsigned k=6;k>0;--k) {
            plan[k-1]={};
            t.publish(&api,lease,plan);
            t.sync(&api,api);
            CHECK(api.created==6 && api.removed==7-k);
            for(unsigned j=0;j<k-1;++j) CHECK(t.rows[0].owned[j].id==j+1);
        }
    }
    Backend api;
    Table t;
    auto lease=registry.acquire(1,2,3,true);
    Plan p{};
    for(unsigned i=0;i<6;++i) p[i]={100+i,101+i,.12f};
    t.publish(&api,lease,p);
    api.settled=false;t.sync(&api,api);CHECK(!api.created);
    api.settled=true;t.sync(&api,api);
    unsigned middle=103,wrong=0x1000067;
    t.remove(&t,&middle,1,api);t.remove(&api,&wrong,1,api);
    CHECK(api.created==6 && api.removed==0);
    t.remove(&api,&middle,1,api);t.remove(&api,&middle,1,api);
    t.sync(&api,api);CHECK(api.removed==2 && api.created==6);
    p[2].b=p[3].a=wrong;
    t.publish(&api,lease,p);t.sync(&api,api);
    CHECK(api.created==8 && api.removed==2);
    api.stale=1;
    lease.reset();t.sync(&api,api);CHECK(api.removed==7);
    lease=registry.acquire(1,2,3,true);
    api.fail=true;
    t.publish(&api,lease,p);t.sync(&api,api);
    CHECK(api.created==14 && api.removed==13);
    api.fail=false;t.sync(&api,api);
    registry.clear();t.sync(&api,api);
    CHECK(api.created==20 && api.removed==19);
    std::cout<<"Native table mock: 100 payout/return cycles, stable joints, middle removal, world and generation, stale ownership, rollback, clear passed\n";
}
int main(){
    CHECK(payout(1,false,false,false)==0);
    CHECK(payout(.5f,true,false,false)==3);
    CHECK(payout(1,false,true,true)==2);
    nativeLifecycle();
    for(int hz:{30,60,120,240}) {
        for(unsigned n=1;n<=6;++n) {
            auto js=cable(n+2).joints;
            std::array<DriveSeat<Point>,7> seats{};
            for(unsigned k=0;k<=n;++k) {
                seats[k]={100+k,{float(k)*.15f,0,0},{0,float(k),0}};
                js[n+1-k].rest={float(k)*.12f,0,0};
            }
            auto initial=seats;
            couple(seats,n,js,1.f/hz);
            CHECK(seats[0].velocity.x>0 && seats[n].velocity.x<0);
            float total=0;
            for(unsigned k=0;k<=n;++k) {
                CHECK(seats[k].velocity.y==float(k));
                total+=seats[k].velocity.x;
            }
            CHECK(std::abs(total)<1e-5f);
            seats=initial;
            seats[0].pinned=true;
            couple(seats,n,js,1.f/hz);
            CHECK(seats[0].velocity.x==0 && seats[n].velocity.x<0);
            for(int fault=0;fault<3;++fault) {
                seats=initial;
                if(!fault) seats[1].id=~0u;
                if(fault==1) seats[1].id=seats[0].id;
                if(fault==2) js[n].broken=true;
                couple(seats,n,js,1.f/hz);
                CHECK(seats[0].velocity.x==0);
            }
        }
    }
    std::cout<<"24 core/feed velocity solves, momentum, tangent, pins, missing, duplicate and broken edges passed\n";
    {
        Registry leases;
        auto group=leases.acquire(1,2,3,true);
        Feed feed;
        auto js=cable().joints;
        std::vector<Contact<Point>> wrap;
        for(unsigned cycle=0;cycle<100;++cycle) {
            for(unsigned k=0;k<6;++k) {
                CHECK(feed.update(js,wrap,6,.2f,30)==1);
                CHECK(leases.alive(group->tickets[k],100+k,3));
                group->ids[k]=0x1000000u+k;
                if(!k) wrap.push_back({{},{0,0,1},.04f,true,1,9});
                CHECK(wrap.front().link==feed.slot(0));
            }
            for(unsigned k=6;k>0;--k) {
                if(k==1) {
                    CHECK(feed.update(js,wrap,0,.2f,30)==0);
                    wrap.clear();
                }
                auto before=group->tickets;
                CHECK(feed.update(js,wrap,0,.2f,30)==-1);
                CHECK(leases.renew(group,feed.count));
                CHECK(!leases.alive(before[k-1],100+k-1,3));
                for(unsigned i=0;i<feed.count;++i) {
                    CHECK(group->tickets[i]==before[i] && group->ids[i]==0x1000000u+i);
                    CHECK(group->refs[i].load()==100+i && wrap.front().link==feed.slot(0));
                }
            }
        }
        std::cout<<"100 in-place feed cycles, wrapped survivor IDs, stale callbacks and pinned retirement passed\n";
    }
    using namespace ARC::ChainUnits;
    CHECK(std::abs(metres(520,520)-5.2f)<1e-5f);
    CHECK(metres(900,520)==9 && metres(9,5.2f)==9);
    CHECK(metres(2600,2600)==26 && metres(26,26)==26);
    CHECK(impactEnergy(160,9)==.5f*160*900*900);
    const Point offset{.27f,-.4f,.1f},center{.3f,.2f,0},shift{-.2f,.7f,0};
    for(int deg=-180;deg<=180;deg++) {
        const float angle=deg*.01745329252f;
        Point target{std::cos(angle),0,std::sin(angle)};
        Swing<Point> swing({1,0,0},target);
        CHECK(length(swing({1,0,0})-target)<.00002f);
        CHECK(std::abs(length(swing(offset))-length(offset))<.00001f);
        Point base=center+shift-swing(offset);
        CHECK(length(base+swing(offset)-(center+shift))<.00001f);
        CHECK(std::abs(swing({1,0,0}).Dot(swing({0,0,1})))<.00001f);
    }
    Swing<Point> singular({},Point{1,0,0});
    CHECK(length(singular(offset)-offset)<.00001f);
    auto bent=cable(4);
    bent.joints[2].p={1.f/3,.5f,0};
    bent.pulse(.5f,true,1.f);
    CHECK(length(bent.sample(100)-bent.joints.back().p)<.00001f);
    CHECK(length(bent.glow(100)-Point{1.f/3,1.f/6,0})<.00001f);
    bent.interrupt(2);
    CHECK(length(bent.glow(100)-bent.joints[1].p)<.00001f);
    bent.step(.05f,{0,0,-9.81f},{},1,true);
    CHECK(bent.joints[1].p.z<0);
    std::cout<<"361 swing angles, pivot, degenerate tangent, bent pulse and severed end passed\n";
    int samples=0;
    for(int count:{3,4,8,10,12,49}) for(int hz:{30,60,120,240}) {
        auto line=cable(count);
        float dt=1.f/hz;
        for(int i=0;i<2*hz;++i) {
            line.step(dt,{0,0,-9.81f},{},1.f);
            line.pulse(dt,true,7);
            for(auto& j:line.joints){
                CHECK(!j.broken && std::isfinite(j.p.z) && length(j.p-j.rest)<.321f);
                ++samples;
            }
        }
        CHECK(line.joints.front().p.z==0 && line.joints.back().p.z<0);
        CHECK(line.conducting);
        line.interrupt(count/2);
        line.pulse(1,true,7);
        CHECK(!line.conducting && !line.joints.back().energy && line.joints.front().energy==1);
    }
    auto line=cable();
    line.pulse(.04f,true,7);
    CHECK(!line.conducting && line.joints[1].energy>0 && line.joints.back().energy==0);
    line.pulse(.2f,true,7);
    CHECK(line.conducting);
    line.pulse(.1f,false,7);
    CHECK(!line.conducting && line.front==0);
    auto moving=cable();
    for(auto& j:moving.joints) j.rest.y=.18f;
    moving.step(.01f,{},{},1);
    CHECK(moving.joints.front().p.y==.18f && moving.joints.back().p.y<.15f && moving.tension>0);
    auto wrap=cable();
    std::vector<Contact<Point>> sphere={{{.5f,.06f,0},{},.19f,false}};
    wrap.step(.017f,{},sphere,1,true);
    CHECK(wrap.wrapped && wrap.joints[3].p.y<-.04f && wrap.joints.back().p.x==1);
    for(int i=0;i<120;i++) wrap.step(.01f,{},{},1,true);
    CHECK(!wrap.wrapped && std::abs(wrap.joints[3].p.y)<.02f);
    auto breakable=cable();
    breakable.joints[1].hp=.001f;
    for(auto& j:breakable.joints) j.rest.x-=.35f;
    breakable.step(.02f,{},{},1);
    CHECK(breakable.joints[1].broken && !breakable.joints[2].broken);
    {
        struct Trace {bool hit{},queried{};unsigned body{};Point point{};};
        auto own=[](unsigned id){return id==7 || id==8;};
        auto cast=[](Point start,Point){
            if(start.x<.1f) return Trace{true,true,7,{.1f,0,0}};
            if(start.x<.2f) return Trace{true,true,8,{.2f,0,0}};
            return Trace{true,true,123,{.218f,0,0}};
        };
        Point end{1,0,0};
        CHECK(tracePastLinks(Point{},end,own,cast).body==123);
        CHECK(!tracePastLinks(Point{},Point{.11f,0,0},own,cast).queried);
        CHECK(!tracePastLinks(Point{},end,own,[](Point p,Point){return Trace{true,true,7,p};}).queried);
        std::cout<<"Self filtering, adjacent obstacle, short tail and exhausted trace passed\n";
    }
    auto post=cable(9);
    {
        std::vector<Contact<Point>> corners;
        auto gap=[](Point a,Point b) {
            auto bend=std::abs(a.y)>std::abs(b.y)?a:b;
            return bend.y>.05f && bend.z>.05f;
        };
        CHECK(post.detour(corners,4,{.5f,0,0},40,.2f,gap));
        CHECK(corners.size()==1 && gap({},corners.front().center));
        CHECK(!post.detour(corners,4,{.5f,0,0},40,.05f,gap));
    }
    std::vector<Contact<Point>> faces;
    auto clear=[](Point a,Point b) {
        Point center{.5f,0,0},v=b-a;
        float t=std::clamp((center-a).Dot(v)/v.Dot(v),0.f,1.f);
        return length(a+v*t-center)>.045f;
    };
    CHECK(!clear(post.joints[3].p,post.joints[5].p));
    CHECK(post.detour(faces,4,{.5f,0,0},44,.2f,clear));
    CHECK(!post.detour(faces,4,{.5f,0,0},44,.2f,[](Point,Point){return false;}));
    CHECK(!post.surface(faces,1,{},Point{},Point{},0,.02f));
    CHECK(post.surface(faces,6,{.75f,0,.3f},{.75f,0,0},{0,0,-1},73,.025f));
    post.step(.017f,{},faces,1,true);
    CHECK(length(post.joints[4].p-faces.front().center)<.000001f);
    auto samePost=[&](Point a,Point b,unsigned id){return id==44 && !clear(a,b);};
    CHECK(post.retain(faces.front(),.2f,samePost,clear));
    CHECK(!post.retain(faces.front(),.2f,[](Point,Point,unsigned){return false;},clear));
    CHECK(!post.retain(faces.front(),.2f,samePost,[](Point,Point){return false;}));
    CHECK(!post.retain(faces.front(),.01f,samePost,clear));
    auto changed=faces.front();
    changed.body=94;
    CHECK(!post.retain(changed,.2f,samePost,clear));
    struct Hit {bool queried,hit;unsigned body;Point point;};
    auto pin=faces.front();
    Hit observed{true,true,44,{.5f,0,0}};
    auto probe=[&](Point,Point){return observed;};
    auto open=[](Point,Point){return true;};
    CHECK(post.follow(pin,.2f,probe,open));
    observed.point.x+=.04f;
    CHECK(post.follow(pin,.2f,probe,open));
    CHECK(std::abs(pin.center.x-.54f)<1.e-5f);
    observed.point.x+=.02f;
    CHECK(!post.follow(pin,.2f,probe,[](Point,Point){return false;}));
    CHECK(std::abs(pin.center.x-.54f)<1.e-5f);
    observed.body=47;
    CHECK(!post.follow(pin,.2f,probe,open));
    observed.body=44;
    observed.point.x+=1.f;
    CHECK(!post.follow(pin,.2f,probe,open));
    auto carried=faces.front();
    CHECK(carried.carry(0x100002c,{1,2,3},.3f));
    auto start=carried.center;
    CHECK(carried.carry(0x100002c,{1,2.12f,3},.3f));
    CHECK(std::abs(carried.center.y-start.y-.12f)<.0001f);
    CHECK(!carried.carry(0x200002c,{1,2.13f,3},.3f));
    CHECK(!carried.carry(0x100002c,{1,3,3},.3f));
    CHECK(!carried.carry(0x100002d,{1,2.12f,3},.3f));
    {
        auto c=faces.front();
        c.center={1.1f,2,3};
        c.normal={1,0,0};
        for(int i=0;i<=720;++i) {
            float angle=i*.01745329252f;
            Point axes[]={{std::cos(angle),std::sin(angle),0},{-std::sin(angle),std::cos(angle),0},{0,0,1}};
            Point origin{1,2+.001f*i,3};
            CHECK(c.rotateWith(0x100002c,origin,axes,.19f));
            CHECK(length(c.center-origin-axes[0]*.1f)<.00001f);
            CHECK(length(c.normal-axes[0])<.00001f);
        }
        Point axes[]={{1,0,0},{0,1,0},{0,0,1}};
        CHECK(!c.rotateWith(0x200002c,c.origin,axes,.19f));
        CHECK(!c.rotateWith(0x100002c,{},axes,.19f));
        axes[2].z=-1;
        CHECK(!c.rotateWith(0x100002c,c.origin,axes,.19f));
        CHECK(spanPitch(.3f,0)==30 && spanPitch(.31f,30)==30 && spanPitch(.33f,30)==41);
        CHECK(!spanPitch(3.f,0) && !spanPitch(.08f,0));
        for(int mm=90;mm<=2600;++mm) {
            float cm=mm*.1f;
            auto pitch=spanPitch(mm*.001f,0);
            CHECK(pitch>=cm*.94f && pitch<=cm*1.4f);
        }
        std::cout<<"721 rotating and translating poses, stale IDs, teleport, reflection and 2511 pitch selections passed\n";
    }
    {
        for(int i=1;i<=1000;++i) {
            float gap=.35f+.00015f*i;
            auto line=cable(8);
            for(auto& j:line.joints) j.rest={j.rest.x*7*gap,0,0};
            CHECK(takeUp(line.joints,.5f)==(gap<.5f));
            for(int k=2;k<=6;++k)
                CHECK(std::abs(length(line.joints[k].rest-line.joints[k-1].rest)-.5f)<.00001f);
            auto whip=cable(12);
            flexReach(whip.joints,.38f*i/1000);
            for(int k=1;k<=11;++k)
                CHECK(std::abs(length(whip.joints[k].rest-whip.joints[k-1].rest)-1.f/11)<.00001f);
            CHECK(whip.joints.back().rest.x<=1.000001f);
        }
        auto upright=cable(8);
        for(auto& j:upright.joints) j.rest={0,0,j.rest.x};
        CHECK(takeUp(upright.joints,.16f));
        CHECK(std::abs(length(upright.joints[4].rest-upright.joints[3].rest)-.16f)<.00001f);
        std::cout<<"1000 variable span and weapon extensions, vertical slack, segment lengths passed\n";
    }
    {
        Point bend{},weapon{},last{},tip{};
        for(int i=0;i<=720;++i) {
            float t=float(i-360)*.001f;
            Point axis{std::sin(t),0,std::cos(t)};
            auto line=cable(8),whip=cable(12);
            for(auto& j:line.joints) j.rest=axis*(j.rest.x*2.8f);
            for(auto& j:whip.joints) j.rest=axis*j.rest.x;
            CHECK(takeUp(line.joints,.5f,&bend));
            flexReach(whip.joints,.38f,&weapon);
            if(i) {
                CHECK(length(line.joints[3].rest-last)<.004f);
                CHECK(length(whip.joints[5].rest-tip)<.002f);
            }
            last=line.joints[3].rest;
            tip=whip.joints[5].rest;
        }
        for(int i=1;i<=500;++i) {
            auto line=cable(8);
            const float d=3.5f+i*.002f;
            for(auto& j:line.joints) j.rest={0,j.rest.x*d,0};
            CHECK(!takeUp(line.joints,.5f,&bend));
            CHECK(length(line.joints.front().rest)==0 && line.joints.back().rest.y==d);
            CHECK(std::abs(line.joints[1].rest.y+line.joints[6].rest.y-d)<.00001f);
            for(int k=2;k<=6;++k)
                CHECK(std::abs(length(line.joints[k].rest-line.joints[k-1].rest)-.5f)<.00001f);
        }
        std::cout<<"721 through-vertical weapon and spell poses, 500 overreach cases passed\n";
    }
    {
        unsigned char world[0x500]{},manager[32]{},records[216]{},bodies[0xb0*4]{};
        unsigned char collision[48]{},handle[48]{},system[96]{};
        unsigned a=0x1000001,b=0x2000002,c=0x1000003;
        unsigned ids[]={a,b,c},jointIDs[]={2,1};
        auto put=[](unsigned char* p,unsigned offset,auto value){std::memcpy(p+offset,&value,sizeof(value));};
        put(world,0x38,bodies);put(world,0x40,4u);put(world,0x4b8,manager);
        put(manager,8,records);put(manager,16,3u);
        put(collision,32,handle);put(collision,40,1u);put(handle,32,system);
        put(system,40,world+24);put(system,48,ids);put(system,56,3u);
        put(system,72,jointIDs);put(system,80,2u);
        for(unsigned k=1;k<=3;++k) {
            put(bodies,k*0xb0+0x50,ids[k-1]);put(bodies,k*0xb0+0x54,2u);
        }
        for(unsigned k=1;k<=2;++k) {
            put(records,72*k,ids[k-1]);put(records,72*k+4,ids[k]);
            put(records,72*k+16,k);put(records,72*k+34,4u);
        }
        auto joint=[&](unsigned x,unsigned y){return ARC::WeaveBody::Joint(collision,world,x,y);};
        CHECK(joint(b,a)==1 && joint(b,c)==2);
        CHECK(joint(b,b)==~0u && joint(a,c)==~0u && joint(b,c+0x1000000)==~0u);
        put(records,72+34,0u);
        CHECK(joint(b,a)==~0u && joint(b,c)==2);
        put(bodies,3*0xb0+0x50,0x2000003u);
        CHECK(joint(b,c)==~0u);
        put(bodies,3*0xb0+0x50,c);
        jointIDs[0]=1000;
        CHECK(joint(b,c)==~0u);
        std::cout<<"Exact adjacent joint, reversed endpoints, disabled flags, stale generations and invalid slots passed\n";
    }
    {
        CHECK(Feed{}.form().empty());
        CHECK(Feed{1}.form()=="Arc_ACTI_ChainLink" && !Feed{1}.cutRight(1));
        CHECK(Feed{6}.form()=="Arc_ACTI_ChainJoint12");
        for(unsigned n=2;n<=6;++n) for(bool reverse:{false,true}) {
            Feed feed{n};
            if(n<6) CHECK(feed.form()=="Arc_ACTI_ChainFeed"+std::to_string(n));
            CHECK(!feed.cutRight(0) && !feed.cutRight(n+1));
            CHECK(feed.seat(0,reverse)==~0u && feed.seat(n+1,reverse)==~0u);
            unsigned char world[0x500]{},manager[32]{},records[72*6]{},bodies[0xb0*7]{};
            unsigned char collision[48]{},handle[48]{},system[96]{};
            unsigned ids[6]{},jointIDs[5]{};
            auto put=[](unsigned char* p,unsigned offset,auto value){std::memcpy(p+offset,&value,sizeof(value));};
            put(world,0x38,bodies);put(world,0x40,n+1);put(world,0x4b8,manager);
            put(manager,8,records);put(manager,16,n);
            put(collision,32,handle);put(handle,32,system);
            put(system,40,world+24);put(system,48,ids);put(system,56,n);
            put(system,72,jointIDs);put(system,80,n-1);
            for(unsigned k=0;k<n;++k) {
                ids[k]=0x3000001+k;
                put(bodies,(k+1)*0xb0+0x50,ids[k]);put(bodies,(k+1)*0xb0+0x54,2u);
                if(!k) continue;
                jointIDs[k-1]=n-k;
                put(records,72*k,ids[k]);put(records,72*k+4,ids[k-1]);
                put(records,72*k+16,k);put(records,72*k+34,4u);
            }
            for(unsigned at=1;at<=n;++at) {
                const unsigned edge=feed.cutRight(at);
                unsigned x=feed.seat(edge,reverse),y=feed.seat(edge-1,reverse);
                CHECK(x<n && y<n && std::max(x,y)==std::min(x,y)+1);
                put(collision,40,x);
                const unsigned id=ARC::WeaveBody::Joint(collision,world,ids[x],ids[y]);
                CHECK(id==std::max(x,y));
                put(records,72*id+34,0u);
                CHECK(ARC::WeaveBody::Joint(collision,world,ids[x],ids[y])==~0u);
                put(records,72*id+34,4u);
            }
        }
        std::cout<<"2-6 link feeds, 40 forward/reverse cut mappings and inactive joint rejection passed\n";
    }
    for(bool fixed:{false,true}) for(int hz:{30,60,120,240}) {
        auto line=cable(8);
        Feed feed;
        Point axes[3]={{1,0,0},{0,1,0},{0,0,1}};
        Contact<Point> wrap{{.43f,0,.02f},{0,0,1},0,true,3,12};
        CHECK(wrap.rotateWith(0x100000c,{},axes,.19f));
        std::vector<Contact<Point>> contacts{wrap,{{},{0,0,1},.03f,true,5,7}};
        for(auto& j:line.joints) j.hp=500;
        unsigned added=0,retired=0;
        Point side{};
        for(int frame=0;frame<2*hz;++frame) {
            auto before=line.joints[feed.index(3)];
            int changed=feed.update(line.joints,contacts,frame<hz?6.f:0.f,1.f/hz,500);
            added+=changed>0;
            retired+=changed<0;
            CHECK(line.joints.size()==8+feed.count);
            CHECK(contacts[0].link==feed.index(3) && contacts[1].link==feed.index(5));
            CHECK(line.joints[feed.index(3)].hp==before.hp);
            CHECK(length(line.joints[feed.index(3)].last-before.last)<1e-6f);
            for(unsigned k=0;k<feed.count;++k) CHECK(feed.slot(k)+k==feed.count);
            float angle=.06f*std::sin(float(frame)/hz*3);
            axes[0]={std::cos(angle),std::sin(angle),0};
            axes[1]={-std::sin(angle),std::cos(angle),0};
            CHECK(contacts[0].rotateWith(0x100000c,{0,angle,0},axes,.19f));
            for(size_t k=0;k<line.joints.size();++k)
                line.joints[k].rest={float(k)/float(line.joints.size()-1),0,0};
            if(fixed) takeUp(line.joints,.145f,&side,feed.count);
            line.step(1.f/hz,{0,0,-5},contacts,1,fixed);
            if(hz<=120 || frame%2) {
                CHECK(line.wrapped && length(line.joints[feed.index(3)].p-contacts[0].center)<.00001f);
            }
        }
        CHECK(added==6 && retired==6 && !feed.count);
        CHECK(feed.update(line.joints,contacts,1,.2f,50)==1);
        contacts.push_back({{}, {},0,true,1,15});
        CHECK(!feed.update(line.joints,contacts,0,.2f,50));
        contacts.pop_back();
        line.interrupt(2);
        CHECK(!feed.update(line.joints,contacts,0,.2f,50));
        line.pulse(.2f,true,32.f);
        CHECK(!line.conducting);
    }
    std::cout<<"Feed 0-6-0 with rotating wrap and face, free/fixed 30-240 Hz, pinned retirement and cut passed\n";
    for(unsigned parts=2;parts<=64;++parts) for(unsigned count=0;count<=6;++count) {
        Feed feed{count};
        for(unsigned i=0;i<parts;++i) {
            auto link=feed.index(i);
            CHECK(link<parts+count && (!i || link>count));
            if(i+1<parts && i) CHECK(feed.index(i+1)==link+1);
            for(unsigned tail=i+1;tail<parts;++tail) CHECK(feed.index(tail)<parts+count);
        }
    }
    std::cout<<"441 weapon part and feed layouts passed\n";
    Registry pool;
    std::vector<std::shared_ptr<Lease>> groups;
    for(unsigned i=0;i<16;++i) {
        auto group=pool.acquire(1,2,3);
        CHECK(group);
        for(unsigned k=0;k<6;++k) {
            unsigned ticket=group->base+k;
            CHECK(pool.alive(ticket,0,0));
            CHECK(!pool.alive(ticket,123,4));
            CHECK(pool.alive(ticket,100+ticket,3));
            CHECK(!pool.alive(ticket,200+ticket,3));
        }
        groups.push_back(group);
    }
    CHECK(!pool.acquire(1,2,3));
    auto reel=pool.acquire(1,2,3,true);
    CHECK(reel);
    for(unsigned k=0;k<6;++k) CHECK(pool.alive(reel->tickets[k],900+k,3));
    for(unsigned k=6;k>0;--k) {
        unsigned oldTicket=reel->tickets[k-1];
        CHECK(pool.renew(reel,k-1) && !pool.alive(oldTicket,900+k-1,3));
        for(unsigned n=0;n<k-1;++n) CHECK(pool.alive(reel->tickets[n],900+n,3));
    }
    std::cout<<"Independent feed capacity and individual ticket retirement passed\n";
    auto brokenTicket=groups[3]->tickets[2];
    CHECK(pool.renew(groups[3],2));
    CHECK(groups[3]->refs[2]==0 && groups[3]->ids[2]==0xffffffffu);
    CHECK(!pool.alive(brokenTicket,100+brokenTicket,3));
    CHECK(pool.alive(groups[3]->tickets[2],500,3));
    for(unsigned i=0;i<6;++i) if(i!=2)
        CHECK(groups[3]->refs[i]==100+groups[3]->base+i);
    CHECK(!pool.renew(groups[3],6));
    unsigned old=groups[4]->base;
    groups.erase(groups.begin()+4);
    auto next=pool.acquire(1,2,3);
    CHECK(next && next->base!=old && !pool.alive(old,0,0));
    CHECK(pool.current(next));
    pool.clear();
    CHECK(!pool.current(next));
    CHECK(!pool.alive(next->base,0,0));
    std::cout<<"Moving surface tracking and rejection, 96 bindings, expiry, delayed callback and reset passed\n";
    auto cut=post;
    cut.interrupt(5);
    CHECK(!cut.retain(faces.front(),.2f,samePost,clear));
    for(bool fixed:{false,true}) for(int hz:{30,60,120,240}) {
        auto load=cable(9);
        for(int n=0;n<hz/2;++n) {
            load.step(1.f/hz,{0,0,-5},faces,1,fixed);
            if(n==0 && hz>120) continue; // first half-step is accumulated
            CHECK(length(load.joints[4].p-faces.front().center)<.000001f);
            CHECK(load.joints[6].p.z>=.02499f);
            CHECK(!load.joints[4].broken);
        }
    }
    std::cout<<"Loaded bend and face held at 30/60/120/240 Hz, free and anchored. Shortcut, obstruction, reach, identity, break checks passed\n";
    CHECK(post.wrapped && post.joints[6].p.z>=.0249f && post.joints[2].p.z<.01f);
    CHECK(clear(post.joints[3].p,post.joints[4].p) && clear(post.joints[4].p,post.joints[5].p));
    for(int i=0;i<120;++i) post.step(.01f,{},{},1,true);
    CHECK(!post.wrapped && length(post.joints[4].p-post.joints[4].rest)<.02f);
    std::cout<<"Post detour, denied route, isolated second face and release passed\n";
    auto wall=cable();
    wall.step(.02f,{},{{{0,0,0},{0,0,1},.04f,true}},1);
    CHECK(wall.joints[3].p.z>=.0399f);
    std::cout<<samples<<" stable joint samples. Inertia, load, wrapping, release, wall, overload, power cut passed.\n";
}

