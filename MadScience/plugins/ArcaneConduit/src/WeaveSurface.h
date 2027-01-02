#pragma once
#include "WeaveGeometry.h"

namespace ARC::WeaveSurface
{
	using namespace WeaveSpatial;
	// Constant world-space angular velocity during free flight.
	inline WeaveMesh::Basis Spin(WeaveMesh::Basis b,Point omega,double seconds) {
		const double speed=std::sqrt(omega.Dot(omega));
		if(!(speed>0)) return b;
		const auto axis=omega*(1/speed);
		const auto c=std::cos(speed*seconds),s=std::sin(speed*seconds);
		auto turn=[&](Point v) {
			return v*c+WeaveMesh::Cross(axis,v)*s+axis*((1-c)*axis.Dot(v));
		};
		return {turn(b.forward),turn(b.right),turn(b.up)};
	}
	using Mesh = WeaveMesh::Hull<vertices.size()>;
	// NIF local X,Y,Z map to right, up, forward. The asset generator
	// welds UV seams after decoding the actual signed 16-bit positions.
	inline Mesh Evaluate(const WeaveMesh::Basis& axes, Sphere region)
	{
		Mesh mesh{region.center,{}};
		for (std::size_t i=0; i<vertices.size(); ++i) {
			const auto p = vertices[i];
			mesh.vertices[i] = region.center +
				(axes.right*p.x + axes.up*p.y + axes.forward*p.z)*region.radius;
		}
		return mesh;
	}
	// Bound chord error for each rotating vertex with linear melt and
	// constant gravity. For a curve with |p''| <= M, sag <= M*dt^2/8.
	inline int SpinChords(Point turn,double r0,double r1,double fall) {
		const double a=std::sqrt(turn.Dot(turn));
		const double curvature=1.51*(std::max(r0,r1)*a*a+2*std::abs(r1-r0)*a)+std::abs(fall);
		return int(std::clamp(std::ceil(std::sqrt(curvature/(8*.0001))),1.,64.));
	}
	inline Point Ballistic(Point start,Point end,double fall,double t) {
		return start+(end-start)*t+Point{0,0,.5*fall*t*(1-t)};
	}
	struct SweepMesh
	{
		Mesh start, end;
		Interval Contact(Track sample, double limit=1) const
		{
			return WeaveMesh::Clip(start,end,faces,sample,limit);
		}
	};
	// Continuous separating-axis test for two convex render meshes. Each
	// keeps its own orientation while translating and scaling uniformly.
	// Extremal projections are affine, including when one encloses the other.
	inline Interval Overlap(const SweepMesh& a,const SweepMesh& b,double limit)
	{
		if(!(limit>=0 && limit<=1)) return {};
		Interval span{Result::Contact,0,limit};
		auto clip=[&](double x,double y) {
			if(x>0 && y>0) return false;
			if(x>0) span.enter=std::max(span.enter,x/(x-y));
			if(y>0) span.leave=std::min(span.leave,x/(x-y));
			return span.enter<=span.leave;
		};
		auto axis=[&](Point n) {
			if(n.Dot(n)<1e-28) return true;
			auto project=[&](const Mesh& m) {
				struct Range {double lo,hi;};
				Range r{1e100,-1e100};
				for(auto v:m.vertices) {
					const double d=n.Dot(v-a.start.center);
					r.lo=std::min(r.lo,d);
					r.hi=std::max(r.hi,d);
				}
				return r;
			};
			const auto x=project(a.start),y=project(a.end);
			const auto u=project(b.start),v=project(b.end);
			return clip(x.lo-u.hi,y.lo-v.hi) && clip(u.lo-x.hi,v.lo-y.hi);
		};
		if(!axis({1,0,0}) || !axis({0,1,0}) || !axis({0,0,1})) return {Result::Clear};
		// Each directed edge of the closed oriented buffer has a twin.
		constexpr auto edges=faces.size()*3/2;
		std::array<Point,edges> e{},f{};
		auto collect=[&](const Mesh& mesh,auto& output) {
			const auto& v=mesh.vertices;
			std::size_t count=0;
			for(auto face:faces) {
				auto [i,j,k]=face;
				if(!axis(WeaveMesh::Cross(v[j]-v[i],v[k]-v[i]))) return false;
				for(unsigned h=0;h<3;++h) {
					const auto p=face[h],q=face[(h+1)%3];
					if(p<q) output[count++]=v[q]-v[p];
				}
			}
			return true;
		};
		if(!collect(a.start,e) || !collect(b.start,f)) return {Result::Clear};
		for(auto x:e) for(auto y:f)
			if(!axis(WeaveMesh::Cross(x,y))) return {Result::Clear};
		return span;
	}
	inline SweepMesh SweepRegion(const WeaveMesh::Basis& axes,Track track)
	{
		return {Evaluate(axes,track.start),Evaluate(axes,track.end)};
	}
	// A rotating hull contains the scaled midpoint hull throughout
	// each slice. Every vertex moves <= outerRadius * halfAngle and
	// every supporting plane is at least innerRadius from the origin.
	// Spend heat only on this certified subset, never across a gap.
	inline Interval SpinOverlap(const WeaveMesh::Basis& lobe,Track path,
		const WeaveMesh::Basis& initial,Point turn,Track ice,double limit)
	{
		const double angle=std::sqrt(turn.Dot(turn));
		if(!(limit>0 && limit<=1 && std::isfinite(angle))) return {Result::Clear};
		if(angle<1e-12) return Overlap(SweepRegion(lobe,path),SweepRegion(initial,ice),limit);
		const auto d=path.start.center-ice.start.center;
		const auto v=path.end.center-ice.end.center-d;
		const auto nearest=d+v*(v.Dot(v)>0 ? std::clamp(-d.Dot(v)/v.Dot(v),0.,limit):0.);
		const double reach=1.51*std::max(path.start.radius+ice.start.radius,path.end.radius+ice.end.radius);
		if(nearest.Dot(nearest)>reach*reach) return {Result::Clear};
		const int count=int(std::clamp(std::ceil(angle*limit/.01),1.,256.));
		const double shrink=1/(1+1.51*angle*limit/count); // inradius >= .5
		auto at=[](Track tr,double t,double scale=1.) {
			return Sphere{tr.start.center+(tr.end.center-tr.start.center)*t,
				std::lerp(tr.start.radius,tr.end.radius,t)*scale};
		};
		Interval result{Result::Clear};
		for(int i=0;i<count;++i) {
			const double a=limit*i/count,b=limit*(i+1)/count;
			const auto moving=SweepRegion(Spin(initial,turn,(a+b)*.5),{at(ice,a,shrink),at(ice,b,shrink)});
			auto span=Overlap(SweepRegion(lobe,{at(path,a),at(path,b)}),moving,1);
			if(!span.Hit() || span.leave<=span.enter) {
				if(result.Hit()) break;
				continue;
			}
			span.enter=std::lerp(a,b,span.enter);
			span.leave=std::lerp(a,b,span.leave);
			if(!result.Hit()) result=span;
			else if(span.enter<=result.leave) result.leave=span.leave;
			else break;
		}
		return result;
	}
}
