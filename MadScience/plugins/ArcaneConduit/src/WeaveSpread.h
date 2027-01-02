#pragma once
#include "WeaveSkin.h"
#include "WeaveGrowth.h"
#include <queue>

namespace ARC::WeaveSpread
{
	using WeaveSpatial::Point;
	// Match complete indexed edges, never just a shared corner. Ambiguous
	// non-manifold edges and unwelded seams are boundaries.
	inline void Build(WeaveSkin::Shape& shape) {
		const auto& idx=shape.indices;
		auto& links=shape.neighbors;
		if(!links.empty()) return;
		links.resize(idx.size(),~0u);
		// Contiguous scratch avoids one heap allocation per unique edge.
		std::vector<std::uint64_t> edges;
		edges.reserve(idx.size());
		for(unsigned i=0;i<idx.size();++i) {
			const unsigned a=idx[i],b=idx[i%3==2 ? i-2:i+1];
			if(a==b) {links[i]=~1u;continue;}
			const auto key=(std::min(a,b)<<16)|std::max(a,b);
			edges.push_back((std::uint64_t(key)<<32)|i);
		}
		std::sort(edges.begin(),edges.end());
		for(std::size_t i=0;i<edges.size();) {
			auto end=i+1;
			while(end<edges.size() && (edges[end]>>32)==(edges[i]>>32)) ++end;
			if(end-i==2 && unsigned(edges[i])/3!=unsigned(edges[i+1])/3) {
				const auto a=unsigned(edges[i]),b=unsigned(edges[i+1]);
				links[a]=b;links[b]=a;
			} else if(end-i>1) {
				for(auto j=i;j<end;++j) links[unsigned(edges[j])]=~1u;
			}
			i=end;
		}
	}
	// Only an entire matching exposed edge can conduct between material
	// sections. Re-evaluate in world space so moving sections can separate.
	struct Seam {
		Point a,b;
		double left;
		unsigned matches{},face{};
		Point point{},normal{};
		void Match(const WeaveSkin::Part& mesh,unsigned& budget) {
			const auto& idx=mesh.shape->indices;
			WeaveContact::Box box;
			const Point eps{.001,.001,.001};
			box.Add(a-eps);box.Add(a+eps);
			// A matching triangle contains both endpoints. Avoid exhausting
			// the shared search budget on leaves near the first endpoint only.
			WeaveContact::Box other;
			other.Add(b-eps);other.Add(b+eps);
			if(!mesh.bounds.Overlaps(other)) return;
			auto close=[](Point v){return v.Dot(v)<=1e-6;};
			mesh.Visit(box,[&](auto first,auto last) {
				if(!mesh.groups.empty() && !mesh.leaves[first/WeaveSkin::Part::block].Overlaps(other)) return;
				for(auto k=first;k<last && matches<2;k+=3) {
					if(!budget) {matches=2;return;}
					--budget;
					Point v[3];
					for(unsigned j=0;j<3;++j) v[j]=mesh.points[idx[k+j]].b;
					for(unsigned j=0;j<3;++j) {
						auto p=v[j],q=v[(j+1)%3],r=v[(j+2)%3];
						if(!((close(p-a)&&close(q-b))||(close(q-a)&&close(p-b)))) continue;
						++matches;
						face=unsigned(k/3);
						normal=WeaveMesh::Cross(q-p,r-p);
						const auto mid=(p+q)*.5;
						const auto d=WeaveGrowth::Length(r-mid);
						if(d<.002 || normal.Dot(normal)<1e-20) {matches=2;return;}
						point=mid+(r-mid)*std::min(.35,left/d);
					}
				}
			});
		}
	};
	// Bound path length along the surface via edge midpoints. A single
	// large triangle can host multiple sites without crossing an edge.
	template<class Accept,class Cross>
	bool Walk(const WeaveSkin::Part& mesh,unsigned seed,Point start,double radius,Accept accept,Cross cross) {
		auto& shape=*mesh.shape;
		const auto& idx=shape.indices;
		if(seed>=idx.size()/3 || !(radius>.28)) return false;
		Build(shape);
		struct Step {
			double travel;
			unsigned face;
			Point at;
			bool operator<(const Step& b) const {return travel>b.travel;}
		};
		std::priority_queue<Step> queue;
		std::unordered_map<unsigned,double> best;
		queue.push({0,seed,start});
		best[seed]=0;
		for(unsigned n=0;n<384 && !queue.empty();++n) {
			auto cur=queue.top();
			queue.pop();
			if(cur.travel>best[cur.face]) continue;
			const auto base=cur.face*3;
			Point v[3];
			for(unsigned j=0;j<3;++j) v[j]=mesh.points[idx[base+j]].b;
			const auto normal=WeaveMesh::Cross(v[1]-v[0],v[2]-v[0]);
			if(!(normal.Dot(normal)>1e-22)) continue;
			for(unsigned j=0;j<3;++j) {
				const auto mid=(v[j]+v[(j+1)%3])*.5;
				for(auto goal:{mid,v[j]}) {
					const auto d=WeaveGrowth::Length(goal-cur.at);
					if(d<1e-8) continue;
					const auto p=cur.at+(goal-cur.at)*std::min(.98,(radius-cur.travel)/d);
					if(WeaveGrowth::Length(p-start)>.28 && accept(cur.face,p,normal)) return true;
				}
				const auto link=shape.neighbors[base+j];
				const auto cost=cur.travel+WeaveGrowth::Length(mid-cur.at);
				if(link==~0u && radius-cost>.004 && WeaveGrowth::Length(v[j]-v[(j+1)%3])>.002 &&
					cross(Seam{v[j],v[(j+1)%3],radius-cost-.001})) return true;
				if(link>=idx.size()) continue;
				if(cost>=radius) continue;
				auto [it,added]=best.emplace(link/3,cost);
				if(!added && it->second<=cost) continue;
				it->second=cost;
				queue.push({cost,link/3,mid});
			}
		}
		return false;
	}
	// Give reachable material seams the first chance at the paid pulse.
	// An eligible site on the seed section can otherwise terminate Walk
	// before it examines the edge, including on successive pulses.
	template<class Accept,class Cross>
	bool Conduct(const WeaveSkin::Part& mesh,unsigned seed,Point start,double radius,
		bool multipleSections,Accept accept,Cross cross) {
		if(multipleSections && Walk(mesh,seed,start,radius,[](unsigned,Point,Point){return false;},cross))
			return true;
		return Walk(mesh,seed,start,radius,accept,[](Seam){return false;});
	}
	template<class Accept>
	bool Next(const WeaveSkin::Part& mesh,unsigned seed,Point start,double radius,Accept accept) {
		return Walk(mesh,seed,start,radius,accept,[](Seam){return false;});
	}
}
