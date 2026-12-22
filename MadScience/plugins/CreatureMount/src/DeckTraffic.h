#pragma once
#include "GraftImpact.h"
#include <optional>
#include <string_view>
#include <queue>

namespace CMT::Designer::Traffic {
    struct Rect {float l,r,b,t;};
    struct Deck {
        float floor;
        std::vector<Rect> panels, furniture;
    };
    inline Deck sharkDeck(Deck deck){
        // Keep in sync with arc_livingshell.SharkScale. Stations move with
        // the hull but their usable footprints stay human-sized.
        constexpr float scale=2.f;
        deck.floor*=scale;
        for(auto& r:deck.panels) r={r.l*scale,r.r*scale,r.b*scale,r.t*scale};
        for(auto& r:deck.furniture){
            const float dx=(r.l+r.r)*.5f*(scale-1),dy=(r.b+r.t)*.5f*(scale-1);
            r={r.l+dx,r.r+dx,r.b+dy,r.t+dy};
        }
        return deck;
    }
    // Lower crew decks only. The three solo species and player-only transfer
    // have no animal entry. Coordinates follow the authored deck panels.
    inline const std::map<std::string,Deck> decks{
        {"Space Shark",sharkDeck({4.65f,{{-2.65f,1.0f,-3.0f,-0.9f},{-2.65f,0.7f,-0.9f,0.0f},{-3.4f,0.7f,0.0f,0.9f},{-3.4f,-0.22f,0.9f,2.4f},{-2.35f,-0.65f,2.4f,3.4f},{-2.1f,-0.8f,3.4f,4.45f}},{{-0.24f,0.44f,-2.33f,-1.57f},{-3.03f,-2.35f,0.8f,1.56f},{0.14f,0.82f,-0.38f,0.38f}}})},
        {"Biometal Dragon",{10.65f,{{-4.5f,4.5f,-3.0f,4.0f},{-2.5f,2.5f,4.0f,12.0f},{-2.0f,2.0f,12.0f,17.0f},{-1.0f,1.0f,17.0f,21.8f}},{{2.86f,3.54f,-2.03f,-1.27f},{-3.74f,-3.06f,1.12f,1.88f},{2.86f,3.54f,1.02f,1.78f},{-2.12f,-1.44f,6.24f,8.16f},{1.44f,2.12f,6.24f,8.16f},{-3.89f,-3.21f,-3.18f,-2.42f}}}},
        {"Space Whale",{8.0f,{{-3.5f,3.5f,0.0f,4.0f},{-2.8f,2.8f,4.0f,7.0f},{-2.0f,2.0f,7.0f,11.0f},{-1.0f,1.0f,11.0f,14.6f}},{{2.11f,2.79f,1.07f,1.83f},{-2.79f,-2.11f,1.07f,1.83f},{-2.34f,-1.66f,5.17f,5.93f}}}},
        {"Leviathan",{4.12f,{{9.15f,16.15f,-23.22f,-18.42f}},{{14.76f,15.44f,-22.45f,-21.69f},{9.86f,10.54f,-21.3f,-20.54f},{14.76f,15.44f,-19.93f,-19.17f}}}},
        {"Ceratotitan",{3.5f,{{-2.8f,2.8f,-8.0f,-3.5f},{-2.5f,2.5f,-3.5f,-1.0f},{-1.1f,1.1f,-1.0f,0.9f}},{{1.66f,2.34f,-7.2f,-6.44f},{-2.09f,-1.41f,-6.98f,-6.22f},{1.76f,2.44f,-4.68f,-3.92f}}}},
        {"Horn Ram",{2.3f,{{-2.8f,2.8f,-5.5f,1.9f},{-1.5f,1.5f,1.9f,3.35f},{-0.9f,0.9f,3.35f,4.4f}},{{1.46f,2.14f,-4.83f,-4.07f},{-2.44f,-1.76f,-4.38f,-3.62f},{1.78f,2.46f,-1.38f,-0.62f}}}},
        {"Manta Guardian",{7.55f,{{-2.8f,2.8f,-3.0f,2.4f},{-1.5f,1.5f,2.4f,6.0f},{-0.8f,0.8f,6.0f,8.7f}},{{1.54f,2.22f,-2.13f,-1.37f},{-2.44f,-1.76f,-2.13f,-1.37f},{1.76f,2.44f,0.72f,1.48f}}}},
        {"Manta Rift",{4.1f,{{-2.8f,2.8f,-3.0f,2.4f},{-1.3f,1.3f,2.4f,4.8f},{-0.7f,0.7f,4.8f,6.45f}},{{1.54f,2.22f,-2.13f,-1.37f},{-2.44f,-1.76f,-2.13f,-1.37f},{1.76f,2.44f,0.72f,1.48f}}}},
    };
    struct Other { Vec feet; float radius; };
    struct Frame {
        Vec origin; float c,s;
        Vec world(Vec p) const {return origin+Vec{c*p.x+s*p.y,c*p.y-s*p.x,p.z};}
        Vec local(Vec p) const {p=p-origin;return {c*p.x-s*p.y,c*p.y+s*p.x,p.z};}
    };
    struct Space {
        const Deck& deck;
        const Frame& frame;
        float radius,height;
        const std::vector<Other>& actors;
        const std::vector<Impact::Box>& grafts;
        bool inside(float x,float y) const {
            for(auto r:deck.panels)if(x>=r.l&&x<=r.r&&y>=r.b&&y<=r.t)return true;
            return false;
        }
        bool geometry(Vec p) const {
            for(float dx:{-radius,0.f,radius})for(float dy:{-radius,0.f,radius})
                if(!inside(p.x+dx,p.y+dy))return false;
            for(auto r:deck.furniture)if(p.x>r.l-radius&&p.x<r.r+radius&&p.y>r.b-radius&&p.y<r.t+radius)return false;
            auto base=frame.world(p);
            for(auto box:grafts){
                box.half=box.half+Vec{radius,radius,radius};
                if(box.entry(base,base+Vec{0,0,height})<=1.f)return false;
            }
            return true;
        }
        bool vacant(Vec p) const {
            for(auto a:actors)if(std::abs(p.z-a.feet.z)<2.f&&
                std::hypot(p.x-a.feet.x,p.y-a.feet.y)<radius+a.radius+.12f)return false;
            return true;
        }
        bool clear(Vec p) const { return vacant(p)&&geometry(p); }
        // A completed worker step is only a suggestion. Validate the entire
        // short segment against the current deck, actors and graft transforms.
        bool accepts(Vec feet,Vec goal,Vec start,Vec target,Vec end) const {
            auto near=[](Vec a,Vec b,float tolerance){
                return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)<=tolerance;
            };
            if(!near(feet,start,.10f)||!near(goal,target,.60f)||!near(feet,end,.62f)||
               !inside(feet.x,feet.y)||std::abs(end.z-deck.floor-.05f)>.001f)return false;
            for(float t:{.25f,.5f,.75f,1.f})
                if(!clear({feet.x+(end.x-feet.x)*t,feet.y+(end.y-feet.y)*t,end.z}))return false;
            return true;
        }
    };
    // One lazy mask per worker. Only authored, immutable decks are cached.
    // Dynamic bodies and final movement validation always bypass the mask.
    struct Geometry {
        const Deck* deck{};
        Frame frame{};
        float radius{},height{};
        std::vector<Impact::Box> boxes;
        std::vector<unsigned char> cells;
        static bool same(Vec a,Vec b){return a.x==b.x&&a.y==b.y&&a.z==b.z;}
        bool matches(const Space& s)const{
            if(deck!=&s.deck||radius!=s.radius||height!=s.height||boxes.size()!=s.grafts.size())return false;
            if(boxes.empty())return true;
            if(!same(frame.origin,s.frame.origin)||frame.c!=s.frame.c||frame.s!=s.frame.s)return false;
            for(size_t i=0;i<boxes.size();++i){
                auto& a=boxes[i];auto& b=s.grafts[i];
                if(!same(a.center,b.center)||!same(a.half,b.half)||!same(a.axes.x,b.axes.x)||
                   !same(a.axes.y,b.axes.y)||!same(a.axes.z,b.axes.z))return false;
            }
            return true;
        }
        void prepare(const Space& s){
            if(matches(s))return;
            deck=&s.deck;frame=s.frame;radius=s.radius;height=s.height;boxes=s.grafts;
            cells.assign(240*240,0);
        }
        bool open(const Space& s,int index,Vec p){
            auto& value=cells[index];
            if(!value)value=s.geometry(p)?1:2;
            return value==1&&s.vacant(p);
        }
    };
    struct Passage {Vec from,to;float radius;};
    // Enclose each swept segment in a disc. This also protects against
    // different start times when Papyrus issues the translations in sequence.
    inline bool reserve(std::vector<Passage>& used,Passage p){
        auto span=[](Passage a){return .5f*std::hypot(a.to.x-a.from.x,a.to.y-a.from.y);};
        for(auto q:used){
            auto delta=(p.from+p.to)-(q.from+q.to);
            if(.5f*std::hypot(delta.x,delta.y)<p.radius+q.radius+span(p)+span(q)+.12f)return false;
        }
        used.push_back(p);return true;
    }
    // Enter through an unoccupied point near the passenger landing. For
    // circulation and exit, return only the next straight segment of a BFS.
    inline std::optional<Vec> next(const Deck& deck,const Frame& frame,Vec feet,Vec goal,float radius,float height,
        int mode,const std::vector<Other>& actors,const std::vector<Impact::Box>& grafts){
        if(!(radius>=.12f&&radius<=2.f&&height>0&&height<=2.1f)||mode<0||mode>2)return {};
        const float z=deck.floor+.05f;
        Space space{deck,frame,radius,height,actors,grafts};
        auto clear=[&](Vec p){return space.clear(p);};
        constexpr int n=240; // 20 cm grid, +/-24 m
        auto cell=[](Vec v){return (120+int(std::round(v.y*5)))*240+120+int(std::round(v.x*5));};
        auto point=[&](int k){return Vec{float(k%n-120)*.2f,float(k/n-120)*.2f,z};};
        auto distance=[](Vec a,Vec b){return std::hypot(a.x-b.x,a.y-b.y);};
        if(!std::isfinite(goal.x)||!std::isfinite(goal.y)||std::abs(goal.x)>23||std::abs(goal.y)>23)return {};
        if(mode==0){
            std::optional<Vec> best;
            float gap=1.45f;
            for(int i=-7;i<=7;i++)for(int j=-7;j<=7;j++){
                Vec p=point(cell(goal)+i+n*j);
                if(distance(p,goal)<gap&&clear(p)){best=p;gap=distance(p,goal);}
            }
            return best;
        }
        if(!space.inside(feet.x,feet.y)||std::abs(feet.z-z)>.65f)return {};
        thread_local Geometry mask;
        bool authored=std::any_of(decks.begin(),decks.end(),[&](auto& pair){return &pair.second==&deck;});
        if(authored)mask.prepare(space);
        int start=cell(feet),best=start;
        float score=distance(feet,goal);
        if(score<.28f)return {};
        thread_local std::vector<int> prev;
        prev.assign(n*n,-1);
        std::queue<int> open; open.push(start);prev[start]=start;
        while(!open.empty()){
            int k=open.front();open.pop();
            float d=distance(point(k),goal);
            if(d<score){best=k;score=d;}
            if(d<.2f)break;
            for(int step:{1,-1,n,-n}){
                int j=k+step;
                if(j<0||j>=n*n||prev[j]!=-1)continue;
                prev[j]=-2;
                if(!(authored?mask.open(space,j,point(j)):clear(point(j))))continue;
                prev[j]=k;open.push(j);
            }
        }
        if(best==start)return {};
        int last=best;
        while(prev[best]!=start){last=best;best=prev[best];}
        if(last!=best&&last-best==best-start)best=last;
        Vec end=point(best);
        if(!clear({(feet.x+end.x)*.5f,(feet.y+end.y)*.5f,z}))return {};
        return end;
    }
}
