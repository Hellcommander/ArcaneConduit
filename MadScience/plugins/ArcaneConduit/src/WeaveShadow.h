#pragma once
#include "WeaveMesh.h"

namespace ARC::WeaveShadow
{
	using WeaveSpatial::Point;
	// Positive/negative X, Y, Z. Each byte is axial depth in 1/160 m units.
	// The shader uses the same cyclic ordering for the other two axes.
	struct Cube {
		static constexpr unsigned edge=32, words=6*edge*edge/4;
		std::array<unsigned,words> data{};
		unsigned triangles{},samples{},hits{},blocks{};
		static constexpr unsigned blockWords=48;
		static_assert(words==32*blockWords);
		static constexpr unsigned rays=6*edge*edge;
		static constexpr double halfEdge=edge*.5,mid=halfEdge-.5;
		// Compare only initialized blocks within the current command list.
		unsigned Changed(const Cube* prior) const {
			if(!prior) return blocks;
			unsigned changed=blocks;
			for(unsigned i=0;i<32;++i) {
				const unsigned bit=1u<<i;
				if(!(blocks & prior->blocks & bit)) continue;
				auto first=data.begin()+i*blockWords;
				if(std::equal(first,first+blockWords,prior->data.begin()+i*blockWords)) changed&=~bit;
			}
			return changed;
		}
		void Merge(const Cube& other) {
			// The smallest nonzero depth wins independently in each byte.
			blocks|=other.blocks;
			for(unsigned block=0;block<words/blockWords;++block) {
				if(!(other.blocks&(1u<<block))) continue;
				for(unsigned i=block*blockWords;i<(block+1)*blockWords;++i) {
					const unsigned b=other.data[i];
					if(!b) continue;
					if(!data[i]) {data[i]=b;continue;}
					for(unsigned j=0;j<32;j+=8) {
						const unsigned old=(data[i]>>j)&255,d=(b>>j)&255;
						if(d && (!old || d<old)) data[i]=(data[i]&~(255u<<j))|(d<<j);
					}
				}
			}
			hits+=other.hits;
		}
		bool Full() const {return triangles>=12288 || samples>=49152;}
		void Triangle(Point a,Point b,Point c) {
			if(Full()) return;
			++triangles;
			const auto e=b-a,f=c-a;
			const auto normal=WeaveMesh::Cross(e,f);
			const double plane=a.Dot(normal);
			if(!(std::abs(plane)>1e-12)) return;
			// Edge planes through the light. Two-sided, including near-plane crossings.
			const auto ab=WeaveMesh::Cross(a,b),bc=WeaveMesh::Cross(b,c),ca=WeaveMesh::Cross(c,a);
			const double A[]={a.x,a.y,a.z},B[]={b.x,b.y,b.z},C[]={c.x,c.y,c.z};
			for(unsigned side=0;side<6;++side) {
				const auto axis=side/2;
				const double sign=side%2 ? -1.:1.;
				const double x=A[axis]*sign,y=B[axis]*sign,z=C[axis]*sign;
				if(std::max({x,y,z})<=.01 || std::min({x,y,z})>=1.6) continue;
				int lo[2]{},hi[2]{edge-1,edge-1};
				for(unsigned j=0;j<2;++j) {
					const auto k=(axis+j+1)%3;
					if(std::min({A[k]-x,B[k]-y,C[k]-z})>0 ||
					   std::max({A[k]+x,B[k]+y,C[k]+z})<0) {hi[j]=-1;break;}
					if(std::min({x,y,z})<=.001) continue;
					const auto u=A[k]/x,v=B[k]/y,w=C[k]/z;
					lo[j]=int(std::ceil(mid+halfEdge*std::max(-1.,std::min({u,v,w}))));
					hi[j]=int(std::floor(mid+halfEdge*std::min(1.,std::max({u,v,w}))));
					if(hi[j]<lo[j]) break;
				}
				if(hi[0]<lo[0] || hi[1]<lo[1]) continue;
				for(int v=lo[1];v<=hi[1];++v) for(int u=lo[0];u<=hi[0];++u) {
					if(samples>=49152) return;
					++samples;
					const double i=(u-mid)/halfEdge,j=(v-mid)/halfEdge;
					const Point ray=axis==0 ? Point{sign,i,j}:axis==1 ? Point{j,sign,i}:Point{i,j,sign};
					if(ab.Dot(ray)*plane<0 || bc.Dot(ray)*plane<0 || ca.Dot(ray)*plane<0) continue;
					const auto denom=normal.Dot(ray);
					if(std::abs(denom)<1e-12) continue;
					const double depth=plane/denom;
					if(!(depth>.01 && depth<1.6)) continue;
					const auto idx=side*edge*edge+unsigned(v*edge+u),shift=8*(idx%4);
					auto& word=data[idx/4];
					const unsigned old=(word>>shift)&255,d=std::min(255u,unsigned(depth*160+.5));
					if(!old || old>d) {blocks|=1u<<(idx/(4*blockWords));word=(word&~(255u<<shift))|(d<<shift);++hits;}
				}
			}
		}
	};
}
