#pragma once
#include "WeaveSkin.h"
#include <mutex>

namespace ARC::WeaveDeformation
{
	using WeaveSpatial::Point;
	struct XYZ {float x,y,z;};
	// Live axial morphs (FluidProbe MorphDrive) scale individual matrix
	// columns. Extract an orthogonal basis for the angular interpolation,
	// then interpolate stretch and shear in that rotating frame.
	using Axes=WeaveContact::Axes;
	inline bool Basis(const Axes& m,Axes& q) {
		auto unit=[](Point v) {
			const auto d=v.Dot(v);
			return d>1e-16 ? v*(1/std::sqrt(d)):Point{};
		};
		q[0]=unit(m[0]);
		q[1]=unit(m[1]-q[0]*q[0].Dot(m[1]));
		q[2]=WeaveMesh::Cross(q[0],q[1]);
		return q[2].Dot(m[2])>1e-8;
	}
	inline Axes Mid(const Axes& a,const Axes& b) {
		Axes qa,qb,out{};
		if(!Basis(a,qa) || !Basis(b,qb)) {
			for(unsigned i=0;i<3;++i) out[i]=(a[i]+b[i])*.5;
			return out;
		}
		const auto q=WeaveContact::HalfTurn(qa,qb);
		for(unsigned i=0;i<3;++i)
			for(unsigned j=0;j<=i;++j)
				out[i]=out[i]+q[j]*(.5*(qa[j].Dot(a[i])+qb[j].Dot(b[i])));
		return out;
	}
	// Optional CPU deformation input. Position samples use identical topology,
	// sample-major packing at t={0,.25,.5,.75,1}, world metres. Copy before
	// returning so no renderer-owned pointer crosses a frame boundary.
	inline bool Decode(WeaveSkin::Part& out,const XYZ* samples,unsigned vertices,
		const std::uint16_t* indices,unsigned count) {
		if(!samples || !indices || vertices<3 || vertices>65536 || !count || count%3 || count>600000) return false;
		auto shape=std::make_shared<WeaveSkin::Shape>();
		shape->indices.assign(indices,indices+count);
		for(auto i:shape->indices) if(i>=vertices) return false;
		WeaveSkin::Part part{shape};
		part.points.resize(vertices);
		bool reset=false;
		for(unsigned i=0;i<vertices;++i) {
			Point p[5];
			for(unsigned t=0;t<5;++t) {
				const auto v=samples[t*vertices+i];
				p[t]={v.x,v.y,v.z};
				if(!(p[t].Dot(p[t])<1e12)) return false;
				const auto delta=p[t]-p[0];
				if(delta.Dot(delta)>=4) reset=true;
				part.bounds.Add(p[t]);
			}
			part.points[i]={p[0],p[4],p[2]-(p[0]+p[4])*.5,
				p[1]-(p[0]+p[2])*.5,p[3]-(p[2]+p[4])*.5};
		}
		if(reset) {
			part.bounds={};
			for(auto& v:part.points) {v={v.b,v.b};part.bounds.Add(v.b);}
		}
		part.Refit(reset);
		out=std::move(part);
		return true;
	}
	struct Frame {
		struct Entry {unsigned actor,cell;std::string parent,name;WeaveSkin::Part mesh;};
		std::vector<Entry> active,pending;
		std::mutex gate;
		unsigned used{},indicesUsed{};
		bool Submit(unsigned actor,unsigned cell,const char* parent,const char* name,
			const XYZ* samples,unsigned vertices,const std::uint16_t* indices,unsigned count) {
			if(!actor || !cell || !parent || !name || !*name || std::char_traits<char>::length(name)>255 ||
				std::char_traits<char>::length(parent)>255) return false;
			std::scoped_lock guard(gate);
			if(pending.size()>=128 || vertices>250000-used || count>1500000-indicesUsed) return false;
			for(auto& e:pending) if(e.actor==actor && e.cell==cell && e.parent==parent && e.name==name) return false;
			WeaveSkin::Part part{};
			if(!Decode(part,samples,vertices,indices,count)) return false;
			pending.push_back({actor,cell,parent,name,std::move(part)});
			used+=vertices;indicesUsed+=count;
			return true;
		}
		void Begin(bool clear=false) {
			active.clear();
			std::scoped_lock guard(gate);
			if(clear) pending.clear();
			else active.swap(pending);
			used=indicesUsed=0;
		}
		bool Take(unsigned actor,unsigned cell,const std::string& parent,const std::string& name,WeaveSkin::Part& out) {
			for(auto& e:active) if(e.actor==actor && e.cell==cell && e.parent==parent && e.name==name && e.mesh.shape) {
				out=std::move(e.mesh);
				return true;
			}
			return false;
		}
	};
}
