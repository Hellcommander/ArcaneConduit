#pragma once
#include "WeaveMesh.h"
#include <chrono>
#include <bit>
#include <mutex>
#include <vector>
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include "WeaveDeformation.h"

namespace ARC::WeaveRender {
	using WeaveSpatial::Point;
	using Clock=std::chrono::steady_clock;
	// Match an opaque BSGeometry identity on both sides of the readback.
	// Never dereference a scene object from a render or copy callback.
	// Game-thread snapshot of one completed native buffer window. Only
	// accept a unique ordered match against the independently posed mesh.
	struct NativeWindow {
		static constexpr unsigned bytes=512*1024;
		std::vector<std::byte> data;
		unsigned attempts{},eligible{},skip{};
		// A successful match asks the render callback to revisit the same
		// batch, but never bypasses validation on the next frame.
		bool matched{};
		unsigned batch{};
		std::uint64_t offset{};
		struct Observation {
			std::uint64_t serial{},start{},end{};
			unsigned batch{},pitch{};
			bool packed{},relative{};
			Clock::time_point stamp{};
		};
		std::vector<Observation> observations;
		// Require the same BSGeometry registration and layout on two
		// independent copies. A range cannot switch owners while still live.
		bool Confirm(Observation hit) {
			std::erase_if(observations,[&](const auto& p) {
				return hit.stamp<p.stamp || hit.stamp-p.stamp>std::chrono::milliseconds(180);
			});
			for(auto& p:observations) {
				if(p.batch!=hit.batch || p.start>=hit.end || hit.start>=p.end) continue;
				if(p.serial!=hit.serial || p.start!=hit.start || p.end!=hit.end || p.pitch!=hit.pitch ||
					p.packed!=hit.packed || p.relative!=hit.relative || p.stamp==hit.stamp) return false;
				p=hit;
				matched=true;
				return true;
			}
			if(observations.size()<32) {observations.push_back(hit);matched=true;}
			return false;
		}
		static float Half(std::uint16_t h) {
			const unsigned exp=(h>>10)&31u,mantissa=h&1023u;
			if(!exp) return float(mantissa)*((h&32768u) ? -0x1p-24f:0x1p-24f);
			const auto bits=(unsigned(h&32768u)<<16)|((exp==31 ? 255u:exp+112u)<<23)|(mantissa<<13);
			return std::bit_cast<float>(bits);
		}
		struct Basis {
			Point origin,x,y,z;
			Point Apply(Point p) const {return origin+x*p.x+y*p.y+z*p.z;}
		};
		Clock::time_point stamp{};
		void Reset(bool clear=false) {
			// Rotate through large wardrobes across completed readbacks. Frames
			// without a readback do not consume a turn.
			if(clear) {skip=0;observations.clear();}
			else if(eligible && !matched) skip=skip+attempts<eligible ? skip+attempts:0;
			attempts=eligible=0;matched=false;data.clear();
		}
		bool Fit(WeaveSkin::Part& part,Clock::time_point now,const Basis* local=nullptr,std::uint64_t serial=0) {
			using XYZ=WeaveDeformation::XYZ;
			const auto n=part.points.size();
			if(n<16 || n>bytes/8 || data.size()<8*n-2 || data.size()>bytes ||
				now<stamp || now-stamp>std::chrono::milliseconds(70)) return false;
			if(eligible++<skip || attempts>=3) return false;
			++attempts;
			const auto sample=[&](std::size_t at,bool packed) {
				if(packed) {
					std::uint16_t v[3];std::memcpy(v,data.data()+at,6);
					return Point{Half(v[0]),Half(v[1]),Half(v[2])};
				}
				XYZ p;std::memcpy(&p,data.data()+at,12);
				return Point{p.x,p.y,p.z};
			};
			const auto first=part.points.front().b;
			std::size_t base=0,pitch=0;
			bool relative=false,compact=false;
			// Invert only the X coordinate once to reject most anchors before
			// transforming a float3. Preserve the full forward distance test.
			double anchor=0,tolerance=0;
			if(local) {
				const auto d=local->Apply(first)-first;
				const auto yz=WeaveMesh::Cross(local->y,local->z);
				const auto det=local->x.Dot(yz);
				if(!(d.Dot(d)>.0004 && std::abs(det)>1e-12)) local=nullptr;
				else {
					anchor=(first-local->origin).Dot(yz)/det;
					tolerance=.01001*std::sqrt(yz.Dot(yz))/std::abs(det);
				}
			}
			for(bool packed:{false,true}) {
				unsigned trials=0;
				const unsigned width=packed ? 6u:12u;
				const auto minimum=(n-1)*(packed ? 8:12)+width;
				for(std::size_t at=0;at+minimum<=data.size();at+=4) {
					// Reject unrelated attributes using only the first component.
					float x;
					if(packed) {
						std::uint16_t h;std::memcpy(&h,data.data()+at,2);
						x=Half(h);
					} else std::memcpy(&x,data.data()+at,4);
					if(!(std::abs(x-first.x)<=.01 || (local && std::abs(x-anchor)<=tolerance))) continue;
					const auto raw=sample(at,packed);
					const auto error=raw-first;
					const bool transform=!(error.Dot(error)<.0001);
					if(transform) {
						if(!local || !(std::abs(raw.x-anchor)<=tolerance)) continue;
						const auto delta=local->Apply(raw)-first;
						if(!(delta.Dot(delta)<.0001)) continue;
					}
					if(++trials>64) return false;
					for(unsigned stride:{8u,12u,16u,20u,24u,32u,48u}) {
						if(stride<width) continue;
						if(at+(n-1)*stride+width>data.size()) break;
						bool match=true,wide=false;
						for(unsigned i=1;i<=15;++i) {
							const auto k=(n-1)*i/15;
							auto p=sample(at+k*stride,packed);
							if(transform) p=local->Apply(p);
							const auto d=p-part.points[k].b;
							if(!(d.Dot(d)<.0004)) {match=false;break;}
							wide|=(p-first).Dot(p-first)>.01;
						}
						if(!match || !wide) continue;
						if(pitch) return false;
						base=at;pitch=stride;relative=transform;compact=packed;
					}
				}
			}
			if(!pitch) return false;
			const auto position=[&](std::size_t i) {
				const auto p=sample(base+i*pitch,compact);
				return relative ? local->Apply(p):p;
			};
			for(std::size_t i=0;i<n;++i) {
				const auto delta=position(i)-part.points[i].b;
				if(!(delta.Dot(delta)<.001225)) return false;
			}
			if(serial && !Confirm({serial,offset+base,offset+base+(n-1)*pitch+(compact?6u:12u),
				batch,unsigned(pitch),compact,relative,stamp})) return false;
			// Keep the existing curved motion. Blend in the endpoint residual
			// linearly, so the start sample and rotational bends are preserved.
			part.bounds={};
			for(std::size_t i=0;i<n;++i) {
				auto& v=part.points[i];
				v.b=position(i);
				v.Bound(part.bounds);
			}
			part.Refit();
			matched=true;
			return true;
		}
	};
	inline NativeWindow window;
	struct Registry {
		struct Entry {unsigned actor{},cell{};std::string parent,name;std::uint64_t serial{},frame{};};
		std::mutex gate;
		std::unordered_map<const void*,Entry> entries;
		std::uint64_t frame{},serial{};
		void Advance(bool reset) {
			std::scoped_lock lock(gate);
			++frame;
			if(reset) entries.clear();
			else std::erase_if(entries,[&](const auto& e){return e.second.frame+1<frame;});
		}
		std::uint64_t See(const void* geometry,unsigned actor,unsigned cell,const std::string& parent,const std::string& name) {
			if(!geometry || !actor || !cell) return 0;
			std::scoped_lock lock(gate);
			if(entries.size()>=4096 && !entries.contains(geometry)) return 0;
			auto& e=entries[geometry];
			if(e.actor!=actor || e.cell!=cell || e.parent!=parent || e.name!=name)
				e={actor,cell,parent,name,++serial,frame};
			e.frame=frame;
			return e.serial;
		}
		Entry Get(const void* geometry) {
			std::scoped_lock lock(gate);
			auto it=entries.find(geometry);
			return it==entries.end()?Entry{}:it->second;
		}
	};
	inline Registry registry;
	inline std::string NativeKey(std::uint64_t serial) {return "\x1e"+std::to_string(serial);}
	// A renderer readback buffer may contain padding and unrelated attributes.
	// Only read the XYZ channels from the five completed world-space streams.
	struct Layout {
		unsigned vertices,stride;
		std::uint64_t offset,pitch;
		bool Range(std::uint64_t size,std::uint64_t& end) const {
			if(vertices<3 || vertices>65536 || stride<12 || stride>1024 || offset>=size) return false;
			const auto span=std::uint64_t(vertices-1)*stride+12;
			if(pitch<span || span>size-offset || pitch>(size-offset-span)/4) return false;
			end=offset+4*pitch+span;
			return true;
		}
		bool Extract(const void* bytes,std::uint64_t size,std::vector<WeaveDeformation::XYZ>& out) const {
			std::uint64_t end{};
			if(!bytes || !Range(size,end)) return false;
			out.resize(vertices*5);
			for(unsigned t=0;t<5;++t) {
				auto* stream=static_cast<const std::byte*>(bytes)+offset+pitch*t;
				for(unsigned i=0;i<vertices;++i)
					std::memcpy(&out[t*vertices+i],stream+stride*i,12);
			}
			return true;
		}
	};
	// A native stream normally contains only the current post-skin pose.
	// Use a linear sweep only across consecutive matching topology.
	struct Endpoint {
		std::vector<WeaveDeformation::XYZ> positions;
		std::vector<std::uint16_t> indices;
		std::uint64_t frame{};
		bool Expand(const std::vector<WeaveDeformation::XYZ>& now,const std::vector<std::uint16_t>& topology,
			std::uint64_t tick,std::vector<WeaveDeformation::XYZ>& poses) {
			if(tick<=frame || now.size()<3 || now.size()>65536 || topology.empty() || topology.size()%3) return false;
			for(auto i:topology) if(i>=now.size()) return false;
			for(auto p:now) if(!(double(p.x)*p.x+double(p.y)*p.y+double(p.z)*p.z<1e12)) return false;
			const bool same=frame+1==tick && positions.size()==now.size() && indices==topology;
			poses.resize(5*now.size());
			for(unsigned i=0;i<now.size();++i) {
				const auto b=now[i],a=same?positions[i]:b;
				for(unsigned t=0;t<5;++t) {
					float f=t*.25f;
					poses[t*now.size()+i]={std::lerp(a.x,b.x,f),std::lerp(a.y,b.y,f),std::lerp(a.z,b.z,f)};
				}
			}
			positions=now;indices=topology;frame=tick;
			return true;
		}
	};
	// The occupancy pass supplies quantized clip W, not Euclidean distance.
	// Solve the three clip equations using the matrix recorded with the copy.
	struct Surface {
		static constexpr unsigned cols=256,rows=144;
		unsigned cell{},width{},height{};
		Clock::time_point stamp{};
		std::array<Point,3> axes{};
		Point translation{};
		std::vector<std::uint16_t> depth;
		bool Vertex(unsigned x,unsigned y,Point& out) const {
			if(x>=cols || y>=rows || !width || !height || depth.size()!=cols*rows) return false;
			const auto w=depth[y*cols+x]*.005;
			if(!(w>.05 && w<100)) return false;
			const auto u=(std::floor((x+.5)*width/cols)+.5)*2/width-1;
			const auto v=1-(std::floor((y+.5)*height/rows)+.5)*2/height;
			const auto a=WeaveMesh::Cross(axes[1],axes[2]);
			const auto b=WeaveMesh::Cross(axes[2],axes[0]);
			const auto c=WeaveMesh::Cross(axes[0],axes[1]);
			const auto det=axes[0].Dot(a);
			if(!(std::abs(det)>1e-9)) return false;
			const auto q=Point{u*w,v*w,w}-translation;
			out=(a*q.x+b*q.y+c*q.z)*(1./det);
			return out.Dot(out)<1e12;
		}
		// Depth contains no actor identity. Only refine an already-authorized
		// impact visual within 3 cm on a locally continuous surface.
		Point Refine(unsigned id,Point at,Clock::time_point now) const {
			if(!id || id!=cell || now<stamp || now-stamp>std::chrono::milliseconds(100)) return at;
			const double w=axes[2].Dot(at)+translation.z;
			if(!(w>.05)) return at;
			const double u=(axes[0].Dot(at)+translation.x)/w;
			const double v=(axes[1].Dot(at)+translation.y)/w;
			if(!(std::abs(u)<1 && std::abs(v)<1)) return at;
			const auto x=unsigned((1+u)*cols*.5),y=unsigned((1-v)*rows*.5);
			Point p,right,down;
			if(!Vertex(x,y,p)||!Vertex(x+1,y,right)||!Vertex(x,y+1,down)) return at;
			const auto a=right-p,b=down-p,d=at-p;
			if(a.Dot(a)>.0064 || b.Dot(b)>.0064 || d.Dot(d)>.0009) return at;
			return p;
		}
	};
	struct Channel {
		std::mutex gate;
		unsigned wanted{},generation{};
		Clock::time_point requested{};
		Surface latest;
		void Request(unsigned id) {
			std::scoped_lock lock(gate);
			wanted=id;requested=Clock::now();
		}
		bool Start(Surface& dst,unsigned& token,const float (&m)[4][4],unsigned width,unsigned height) {
			std::scoped_lock lock(gate);
			if(!wanted || Clock::now()-requested>std::chrono::milliseconds(60)) return false;
			dst.cell=wanted;wanted=0;token=generation;
			dst.width=width;dst.height=height;dst.stamp=Clock::now();
			for(unsigned i=0;i<3;++i) {
				const auto& a=m[i==2?3:i];
				dst.axes[i]={a[0],a[1],a[2]};
			}
			dst.translation={m[0][3],m[1][3],m[3][3]};
			return true;
		}
		void Finish(Surface& src,unsigned token,const std::vector<std::uint16_t>& data) {
			if(!src.cell) return;
			src.depth=data;
			std::scoped_lock lock(gate);
			if(token==generation) latest=std::move(src);
			src={};
		}
		Point Refine(unsigned cell,Point at) {
			std::scoped_lock lock(gate);
			return latest.Refine(cell,at,Clock::now());
		}
		void Reset() {
			std::scoped_lock lock(gate);
			++generation;wanted=0;latest={};
		}
	};
	inline Channel channel;
	void Drain(bool reset);
}
