#pragma once
#include "WeaveSurface.h"
#include <vector>

namespace ARC::WeaveContact
{
	using namespace WeaveSpatial;
	// The middle pose is evaluated per joint before blending. A straight
	// chord would shrink a rotating shield or limb toward its pivot.
	struct Vertex {
		Point a,b,bend{},early{},late{};
		// Residuals from the two half-frame chords at 1/4 and 3/4.
		Point At(double t) const {
			const double half=1-std::abs(2*t-1);
			return a+(b-a)*t+bend*half+(t<.5 ? early:late)*(1-std::abs(2*half-1));
		}
		double BendSpeed() const {
			return 2*std::sqrt(bend.Dot(bend))+4*std::sqrt(std::max(early.Dot(early),late.Dot(late)));
		}
		template<class B> void Bound(B& box) const {
			box.Add(a);box.Add(b);box.Add(At(.25));box.Add(At(.5));box.Add(At(.75));
		}
	};
	using Axes=std::array<Point,3>;
	inline Axes HalfTurn(const Axes& from,const Axes& to) {
		Point cross{};
		double trace=0;
		for(unsigned i=0;i<3;++i) {
			cross=cross+WeaveMesh::Cross(from[i],to[i]);
			trace+=from[i].Dot(to[i]);
		}
		const double length=std::sqrt(cross.Dot(cross));
		if(length<1e-9 && trace>0) return from;
		// At 180 degrees the longest unchanged axis projection is stable.
		if(length<1e-9) {
			for(unsigned i=0;i<3;++i) {
				const auto sum=from[i]+to[i];
				if(sum.Dot(sum)>cross.Dot(cross)) cross=sum;
			}
		}
		if(!(cross.Dot(cross)>0)) return from;
		const auto axis=cross*(1/std::sqrt(cross.Dot(cross)));
		const auto angle=.5*std::atan2(length,trace-1);
		const auto mid=WeaveSurface::Spin({from[0],from[1],from[2]},axis,angle);
		return {mid.forward,mid.right,mid.up};
	}
	using Triangle=std::array<Vertex,3>;
	struct Box {
		Point lo{1e30,1e30,1e30},hi{-1e30,-1e30,-1e30};
		void Add(Point p) {
			lo={std::min(p.x,lo.x),std::min(p.y,lo.y),std::min(p.z,lo.z)};
			hi={std::max(p.x,hi.x),std::max(p.y,hi.y),std::max(p.z,hi.z)};
		}
		void Include(const Box& r) {
			lo={std::min(r.lo.x,lo.x),std::min(r.lo.y,lo.y),std::min(r.lo.z,lo.z)};
			hi={std::max(r.hi.x,hi.x),std::max(r.hi.y,hi.y),std::max(r.hi.z,hi.z)};
		}
		bool Overlaps(const Box& r) const {
			return lo.x<=r.hi.x && hi.x>=r.lo.x && lo.y<=r.hi.y &&
				hi.y>=r.lo.y && lo.z<=r.hi.z && hi.z>=r.lo.z;
		}
	};

	// Clip the triangle's barycentric domain against linear inequalities.
	// Each constraint adds at most one vertex to a convex polygon.
	struct Domain {
		std::array<Point,36> p{{{1,0,0},{0,1,0},{0,0,1}}};
		unsigned n=3;
		bool Clip(Point plane) {
			std::array<Point,36> out;
			unsigned m=0;
			auto a=p[n-1];
			double x=a.Dot(plane);
			for (unsigned i=0;i<n;++i) {
				const auto b=p[i];
				const double y=b.Dot(plane);
				if ((x<0 && y>0)||(x>0 && y<0)) out[m++]=a+(b-a)*(x/(x-y));
				if (y<=0) out[m++]=b;
				a=b; x=y;
			}
			std::copy_n(out.begin(),m,p.begin());
			n=m;
			return n!=0;
		}
	};
	// A spinning fragment only needs the first contact. At each midpoint
	// bound the signed distance change by vertex travel plus normal
	// rotation and scale change. Only exact posed witnesses stop flight.
	struct SpinSweep {
		WeaveMesh::Basis basis;
		Point turn;
		Sphere a,b;
		double begin,end,angle,fall,first=2;
		unsigned remaining{};
		Box bounds;
		SpinSweep(WeaveMesh::Basis axes,Point rotation,Sphere from,Sphere to,double t0,double t1,double gravityStep=0):
			basis(axes),turn(rotation),a(from),b(to),begin(t0),end(t1),angle(std::sqrt(turn.Dot(turn))),fall(gravityStep) {
			const double r=1.51*std::max(a.radius,b.radius);
			const Point d{r,r,r+.125*std::abs(fall)};
			for(auto p:{a.center,b.center}) {bounds.Add(p-d);bounds.Add(p+d);}
		}
		void Search(const Triangle& tri,double l,double r,unsigned depth) {
			if(l>=first) return;
			const double t=(l+r)*.5,h=(r-l)*.5;
			const auto center=WeaveSurface::Ballistic(a.center,b.center,fall,t);
			const auto mesh=WeaveSurface::Evaluate(WeaveSurface::Spin(basis,turn,t),
				{center,std::lerp(a.radius,b.radius,t)});
			Point v[3];
			double speed=0;
			for(unsigned i=0;i<3;++i) {
				v[i]=tri[i].At(std::lerp(begin,end,t))-center;
				const auto dv=(tri[i].b-tri[i].a)*(end-begin)-(b.center-a.center);
				speed=std::max(speed,std::sqrt(dv.Dot(dv))+std::abs(end-begin)*tri[i].BendSpeed()+
					angle*std::sqrt(v[i].Dot(v[i])));
			}
			const double error=h*(speed+.5*std::abs(fall)+1.51*std::abs(b.radius-a.radius));
			Domain possible,actual;
			for(auto [i,j,k]:WeaveSurface::faces) {
				const auto p=mesh.vertices[i]-center;
				auto n=WeaveMesh::Cross(mesh.vertices[j]-mesh.vertices[i],mesh.vertices[k]-mesh.vertices[i]);
				if(n.Dot(p)<0) n=n*(-1);
				const Point d{n.Dot(v[0]-p),n.Dot(v[1]-p),n.Dot(v[2]-p)};
				const double e=error*std::sqrt(n.Dot(n));
				if(!possible.Clip(d-Point{e,e,e})) return;
				if(actual.n) actual.Clip(d);
			}
			if(actual.n) first=std::min(first,t);
			// Refine unresolved entry times to a spatial tolerance. Budget
			// limits pathological coplanar searches and never grants a hit.
			if(!depth || !remaining || error<1e-6) return;
			--remaining;
			Search(tri,l,t,depth-1);
			if(t<first) Search(tri,t,r,depth-1);
		}
		void Add(const Triangle& tri,double limit) {
			Box box;
			for(const auto& v:tri) v.Bound(box);
			if(!bounds.Overlaps(box)) return;
			Search(tri,0,0,0);
			if(first>0) {
				Search(tri,limit,limit,0);
				remaining=4096;
				Search(tri,0,limit,20);
			}
		}
	};
	struct Sweep {
		struct Plane {Point normal; double from,to;};
		std::array<Plane,WeaveSurface::faces.size()> planes{};
		Box bounds;
		double begin,end;
		std::vector<Interval> spans;
		Sweep(const WeaveSurface::SweepMesh& mesh,double t0=0,double t1=1):begin(t0),end(t1) {
			for(auto p:mesh.start.vertices) bounds.Add(p);
			for(auto p:mesh.end.vertices) bounds.Add(p);
			const auto& v=mesh.start.vertices;
			unsigned n=0;
			for(auto [i,j,k]:WeaveSurface::faces) {
				auto normal=WeaveMesh::Cross(v[j]-v[i],v[k]-v[i]);
				if(normal.Dot(mesh.start.center-v[i])>0) normal=normal*(-1);
				planes[n++]={normal,normal.Dot(v[i]),normal.Dot(mesh.end.vertices[i])};
			}
		}
		using Distances=std::array<Vertex,WeaveSurface::faces.size()>;
		// For a translating/uniformly growing hull each signed vertex
		// distance is affine in time, even when the triangle deforms.
		void Visit(const Distances& d,double l,double r,unsigned depth) {
			Domain possible, certain;
			bool whole=true;
			for(const auto& row:d) {
				auto x=row.At(l),y=row.At(r);
				if(!possible.Clip({std::min(x.x,y.x),std::min(x.y,y.y),std::min(x.z,y.z)})) return;
				// One common material point inside at BOTH ends proves the whole interval.
				whole=whole && certain.Clip(x) && certain.Clip(y);
			}
			if(whole) {spans.push_back({Result::Contact,l,r}); return;}
			const double mid=(l+r)*.5;
			if(depth) {Visit(d,l,mid,depth-1); Visit(d,mid,r,depth-1);}
			else {
				// A single witness can stop a shield, but cannot pay heat for a time gap.
				for(double t:{l,mid,r}) {
					Domain sample;
					for(const auto& row:d) if(!sample.Clip(row.At(t))) break;
					if(sample.n) {spans.push_back({Result::Contact,t,t});break;}
				}
			}
		}
		void Add(const Triangle& tri,double limit=1) {
			Box box;
			for(const auto& v:tri) v.Bound(box);
			if(!box.Overlaps(bounds)) return;
			double low=0;
			for(double knot:{.25,.5,.75}) if(begin<knot && end>knot) {
				const double split=(knot-begin)/(end-begin);
				Linear(tri,low,std::min(split,limit));
				if(limit<=split) return;
				low=split;
			}
			Linear(tri,low,limit);
		}
		void Linear(const Triangle& tri,double low,double high) {
			Distances d;
			unsigned n=0;
			for(auto plane:planes) {
				auto distance=[&](double t,double offset) {
					return Point{plane.normal.Dot(tri[0].At(t))-offset,
						plane.normal.Dot(tri[1].At(t))-offset,plane.normal.Dot(tri[2].At(t))-offset};
				};
				auto at=[&](double t){return distance(std::lerp(begin,end,t),std::lerp(plane.from,plane.to,t));};
				auto a=at(low),b=at(high);
				if(std::min({a.x,a.y,a.z,b.x,b.y,b.z})>0) return;
				d[n++]={a,b};
			}
			const auto start=spans.size();
			Visit(d,0,1,8);
			for(auto i=start;i<spans.size();++i) {
				spans[i].enter=std::lerp(low,high,spans[i].enter);
				spans[i].leave=std::lerp(low,high,spans[i].leave);
			}
		}
		Interval First(bool stop=false) {
			std::sort(spans.begin(),spans.end(),[](auto a,auto b){return a.enter<b.enter;});
			Interval out{Result::Clear};
			for(auto s:spans) {
				if(!stop && s.leave<=s.enter) continue;
				if(!out.Hit()) out=s;
				else if(s.enter>out.leave) break;
				else out.leave=std::max(out.leave,s.leave);
			}
			return out;
		}
	};
}
