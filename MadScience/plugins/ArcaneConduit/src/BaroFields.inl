// Fixed-step wind fields. One victim budget per cast, shared by all eight vortices.
static void WindPulse(Cast& c,RE::Actor* actor,int n) {
    const auto k=c.Type();
    const auto& p=c.plan;
    const float t=p.Fraction(n);
    const Point up{0,0,.9f};
    const auto from=c.origin+up;
    const bool line=k==Kind::BSlice || k==Kind::BLance || k==Kind::BGust;
    const bool twist=k==Kind::BTwist;
    const bool burst=k==Kind::BBurst;
    const bool push=k==Kind::BGust || (burst && n==9);
    const bool pull=k==Kind::BGrip || (burst && n==3);
    const bool sky=k==Kind::BSky;
    for (int i=0;i<p.lanes;++i) {
        auto& l=c.lanes[i];
        l.previous=l.pos;
        if (l.blocked) continue;
        if (line || twist) {
            auto goal=from+l.dir*(p.reach*t);
            if (twist) goal+=Point{l.dir.y,-l.dir.x,0}*(.8f*std::sin(t*tau));
            if (!Open(actor,l.pos,goal)) { l.blocked=true; continue; }
            l.pos=goal;
            const int width=k==Kind::BGust ? 5 : 1;
            for (int j=0;j<width;++j)
                Spray(goal+Point{l.dir.y,-l.dir.x,0}*((j-(width-1)*.5f)*.85f),l.dir,Mat::Mist,4.f,3);
        }
        if (!line) {
            const float r=twist ? 1.35f : p.reach*(burst && n>=8 ? (n-7)/5.f : 1.f-t*.85f);
            for (int j=0;j<(twist ? 4 : 16);++j) {
                const auto d=Bearing(t*tau+j*tau/(twist ? 4 : 16));
                auto at=l.pos+d*r;
                if (!twist && !Open(actor,from,at)) continue;
                Spray(at,Point{d.y,-d.x,.35f}+d*(push ? 1.f : -.8f),Mat::Mist,5.f,3);
            }
        }
    }
    if ((burst && !push && !pull) || (sky && n!=8)) return;
    if (line && c.lanes[0].blocked) return;
    const float radius=k==Kind::BGust ? 2.45f : k==Kind::BLance ? .72f : 1.1f;
    const auto center=line ? c.lanes[0].pos : from;
    auto targets=Targeting::HostilesNearPoint(actor,center,line ? radius+1.f : p.reach+2.f);
    for (auto* v:targets) {
        if (SteelRain::Cell(v)!=c.cell || v->IsDead()) continue;
        const auto at=v->GetPosition()+up;
        auto dir=at-from;
        const float distance=dir.Unitize();
        if (line) {
            const auto& l=c.lanes[0];
            if (at.GetDistance(center)>radius || !Open(actor,center,at,.45f)) continue;
            dir=l.dir;
        } else if (twist) {
            bool caught=false;
            for (int i=0;i<p.lanes;++i) {
                const auto& l=c.lanes[i];
                if (!l.blocked && at.GetDistance(l.pos)<1.85f && Open(actor,l.pos,at,.45f)) { caught=true; break; }
            }
            if (!caught) continue;
        } else if (distance>p.reach || !Open(actor,from,at,.45f)) continue;
        const auto id=v->GetFormID();
        auto& count=c.volley[id];
        if (count>=p.Hits() || (k==Kind::BGust && count && p.Due(n)-c.last[id]<.12f)) continue;
        c.last[id]=p.Due(n);
        ++count;
        auto& mark=marks[id];
        if (mark.cell!=c.cell) mark={};
        mark.cell=c.cell;
        auto& w=mark.wind;
        const float power=WindPower(c,w);
        const int priorShear=w.shear;
        const int extra=w.Spend(k);
        if (extra && k==Kind::BLance && c.On(Passive::WindMomentumOverflow)) {
            if (const auto* av=RE::ActorValue::GetSingleton(); av && av->oxygen) actor->RestoreActorValue(*av->oxygen,3.f);
        }
        if (k==Kind::BSlice) w.Add(1,1);
        else if (k==Kind::BGrip || twist || (k==Kind::BGust && count==1)) w.Add(1,0);
        else if (burst && pull) w.Add(2,0);
        if (sky) {
            mark.hydraulic.cracked=5.f;
            if (priorShear && c.Mod(Passive::BaroCollapseShearAmp) && mark.hydraulic.Cut(2*priorShear,false))
                PressureHit(v,power*6.f,true,true);
        }
        WindSupport(c,actor,v,mark,dir,power,push);
        if (v->IsDead()) continue;
        const bool cracked=mark.hydraulic.cracked>0;
        if (pull && distance>.55f) (void)Motion::Push(v,dir*(-std::min(7.f,2.f*distance)));
        if (push) {
            const auto end=at+dir*1.45f;
            bool slam=!Open(actor,at,end);
            if (!slam) for (auto* other:targets)
                if (other!=v && !other->IsDead() && SteelRain::Cell(other)==c.cell &&
                    (other->GetPosition()+up).GetDistance(end)<.76f) { slam=true; break; }
            if (Motion::Push(v,dir*((burst ? 7.f : 4.f)+1.5f*(c.On(Passive::BaroShearEdgeAmp)+c.On(Passive::BaroOverbreezeAmp)))+Point{0,0,.7f}) && slam && w.slam<=0) {
                w.slam=1.f;
                PressureHit(v,power*((WaterBuff(c,Kind::BPressure) ? 1.2f : 1.f)+.2f*c.Amp(Passive::BaroWallCollisionAmp)+.1f*c.Amp(Passive::BaroLightCollisionAmp)),cracked);
                Spray(at,dir,Mat::Sand,3.f,10);
            }
        }
        const float dealt=PressureHit(v,power,cracked);
        if (k==Kind::BSlice || k==Kind::BLance) {
            const int cuts=Hydraulic::Wounds(dealt,.2f);
            if (cuts && mark.hydraulic.Cut(cuts,false)) PressureHit(v,power*6.f,true,true);
        }
        if (w.shear && !sky && k!=Kind::BLance && !v->IsDead()) {
            auto& slow=c.reactions[w.shear-1];
            slow.Rearm(id);
            slow.Apply(actor,v);
        }
        if (!v->IsDead()) c.contact.Apply(actor,v);
        WindAfter(c,actor,v,count==1);
        // Keep the native line intact. Send the extra cuts through the struck
        // body to distinct visible enemies behind it, including beyond the tip.
        if (line && c.pierces>0) {
            auto behind=Targeting::HostilesNearPoint(actor,at,6.f);
            std::sort(behind.begin(),behind.end(),[&](auto* x,auto* y) {
                return at.GetDistance(x->GetPosition()+up)<at.GetDistance(y->GetPosition()+up);
            });
            for (auto* other:behind) {
                if (other==v || other->IsDead() || SteelRain::Cell(other)!=c.cell || c.volley.contains(other->GetFormID())) continue;
                auto dest=other->GetPosition()+up;
                auto d=dest-at;
                const float along=d.x*dir.x+d.y*dir.y+d.z*dir.z;
                if (along<=0 || (d-dir*along).SqrLength()>1.44f || !Open(actor,at,dest,.45f)) continue;
                for (int j=0;j<6;++j) Spray(at+d*(j/6.f),dir,Mat::Mist,4.f,3);
                WindStrike(c,actor,other,k==Kind::BSlice,k==Kind::BSlice,.2f);
                if (!--c.pierces) break;
            }
        }
        for (int j=0;j<extra && !v->IsDead();++j) {
            Spray(at+Bearing(j*2.4f),Bearing(j*2.4f)*(-1.f),Mat::Mist,6.f,8);
            PressureHit(v,power,cracked);
            if (!v->IsDead()) c.contact.Apply(actor,v);
        }
    }
}
