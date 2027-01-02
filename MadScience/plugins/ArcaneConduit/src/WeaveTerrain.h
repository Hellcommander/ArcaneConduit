#pragma once
#include "WeaveContact.h"
#include <unordered_map>
#include <mutex>
#include <cstdint>

namespace ARC::WeaveTerrain
{
	using namespace WeaveSpatial;
	struct Sample {
		Point point{},normal{};
		unsigned body{0xffffff};
		bool Valid(double minimum=.45) const {
			return body<0xffffff && std::isfinite(point.Dot(point)) &&
				normal.z>minimum && normal.Dot(normal)>.8 && normal.Dot(normal)<1.2;
		}
	};
	struct Key {
		unsigned cell;
		int x,y,z;
		bool operator==(const Key&) const=default;
	};
	struct Hash {
		std::size_t operator()(const Key& k) const {
			return k.cell^(unsigned(k.x)*73856093u)^(unsigned(k.y)*19349663u)^(unsigned(k.z)*83492791u);
		}
	};
	// The existing overlay and alignment callbacks own the tile only during
	// generation. Copy full-resolution data, never retain a game pointer.
	struct Heights {
		struct Tile {
			std::array<std::uint16_t,128*128> h;
			int x{},y{},step{};
			bool valid{},identified{};
			std::uint64_t generation{};
			unsigned world{};
			const void *context{},*modifier{},*key{};
			std::uint64_t observed{};
		};
		std::array<Tile,32> tiles{};
		std::mutex gate;
		unsigned cursor{};
		struct Identity {const void *world{},*manager{},*cell{};unsigned id{};};
		Identity live{};
		struct LoadedOwner {Identity value{};std::uint64_t frame{};};
		std::array<LoadedOwner,32> recent{};
		unsigned nextOwner{};
		std::uint64_t frame{};
		// Generation can finish before TESCellFullyLoadedEvent. Match the
		// exact world, cell or manager of that event without dereferencing
		// the retired worker context. Never bind by proximity or tile number.
		static bool Matches(const Identity& owner,const Tile& t) {
			for(auto p:{t.context,t.modifier,t.key})
				if(p && (p==owner.world || p==owner.cell || p==owner.manager)) return true;
			return false;
		}
		void Loaded(Identity owner) {
			if(!owner.id || !owner.world) return;
			std::scoped_lock lock(gate);
			recent[nextOwner++%recent.size()]={owner,frame};
			for(auto& t:tiles) if(t.valid && !t.identified && frame-t.observed<=30 && Matches(owner,t)) {
				t.world=owner.id;t.identified=true;t.generation=++revision;
			}
		}
		void Observe(Identity value) {
			std::scoped_lock lock(gate);
			live=value;++frame;
		}
		std::uint64_t revision{};
		void Clear() {
			std::scoped_lock lock(gate);
			for(auto& t:tiles) t.valid=false;
			cursor=nextOwner=0;++revision;live={};recent={};
		}
		void Publish(int x,int y,unsigned edge,const std::uint16_t* values,
			const void* context=nullptr,const void* modifier=nullptr,unsigned direct=0,const void* key=nullptr) {
			if((edge!=128 && edge!=64 && edge!=32 && edge!=16) || !values ||
				x< -4096 || x>4096 || y< -4096 || y>4096) return;
			const int step=128/int(edge);
			std::scoped_lock lock(gate);
			// Only compare opaque identities, never chase worker-thread pointers.
			const auto matches=[&](const void* p) {
				return p && (p==live.world || p==live.manager || p==live.cell);
			};
			unsigned native=direct;
			if(!native) {
				if(matches(context) || matches(modifier) || matches(key)) native=live.id;
				// A loaded cell may precede generation, including streaming
				// jobs outside the player cell. Reject conflicting identities.
				for(const auto& seen:recent) {
					if(!seen.value.id || frame-seen.frame>30) continue;
					auto same=[&](const void* p) {
						return p && (p==seen.value.world || p==seen.value.cell || p==seen.value.manager);
					};
					if(!same(context) && !same(modifier) && !same(key)) continue;
					if(native && native!=seen.value.id) return;
					native=seen.value.id;
				}
			}
			Tile* dst=nullptr;
			for(auto& t:tiles) if(t.valid && t.x==x && t.y==y && t.step==step && ((native && t.world==native) ||
				(!native && !t.identified && t.context==context && t.key==key && t.modifier==modifier))) {dst=&t;break;}
			if(!dst) dst=&tiles[cursor++%tiles.size()];
			dst->context=context;dst->modifier=modifier;dst->key=key;dst->observed=frame;
			dst->x=x;dst->y=y;dst->step=step;dst->valid=true;dst->world=native;dst->identified=native!=0;dst->generation=++revision;
			std::copy_n(values,edge*edge,dst->h.begin());
		}
		unsigned Levels(int x,int y,unsigned world) {
			std::scoped_lock lock(gate);
			unsigned mask=0;
			for(const auto& t:tiles)
				if(t.valid && (!t.world || t.world==world) && x==t.x && y==t.y) mask|=unsigned(t.step);
			return mask;
		}
		// Only associate generation buffers with a native WRLD after both
		// triangles pass Havok verification. Streaming may replace them
		// during the probes, so commit all four corners atomically.
		struct Ticket {std::uint64_t stamp{};unsigned world{},mask{};};
		bool CurrentLocked(Ticket ticket) const {
			if(!ticket.world || !ticket.mask) return false;
			for(unsigned i=0;i<tiles.size();++i)
				if((ticket.mask>>i)&1u && (!tiles[i].valid || tiles[i].generation>ticket.stamp ||
					(tiles[i].world && tiles[i].world!=ticket.world))) return false;
			return true;
		}
		bool Current(Ticket ticket) {
			std::scoped_lock lock(gate);
			return CurrentLocked(ticket);
		}
		bool Bind(Ticket ticket) {
			std::scoped_lock lock(gate);
			if(!CurrentLocked(ticket)) return false;
			for(unsigned i=0;i<tiles.size();++i)
				if((ticket.mask>>i)&1u && !tiles[i].world) tiles[i].world=ticket.world;
			return true;
		}
		bool Quad(int x,int y,std::array<Point,4>& v,int step=1,Ticket* ticket=nullptr,unsigned world=0) {
			std::scoped_lock lock(gate);
			if(ticket) *ticket={revision,world,0};
			for(unsigned i=0;i<4;++i) {
				const int a=x+step*(i==1 || i==2),b=y+step*(i>=2);
				bool found=false;
				// Prefer an identified tile over a speculative stream at the same address.
				for(unsigned pass=0;pass<(world?3u:1u) && !found;++pass) for(auto& t:tiles) {
					if(!t.valid || t.step!=step || t.world!=(pass==2?0u:world) ||
						(world && pass<2 && t.identified!=(pass==0))) continue;
					const int u=a-128*t.x,w=b-128*t.y;
					if(unsigned(u)>=128 || unsigned(w)>=128) continue;
					v[i]={double(a),double(b),-500.+1500.*t.h[(w/step)*(128/step)+u/step]/65535.};
					if(ticket) ticket->mask|=1u<<unsigned(&t-tiles.data());
					found=true;
					break;
				}
				if(!found) return false;
			}
			return true;
		}
	};
	inline Heights heights;

	// Shared local terrain samples. Never bridge missing probes, separate
	// physics bodies, sharp changes of normal or vertical discontinuities.
	struct Grid {
		static constexpr double spacing=.08;
		std::unordered_map<Key,Sample,Hash> samples;
		static constexpr unsigned budget=192;
		std::unordered_map<Key,std::vector<WeaveContact::Triangle>,Hash> native;
		unsigned casts{};
		std::unordered_map<Key,Heights::Ticket,Hash> tickets;
		bool Current(const Key& key) const {
			const auto it=tickets.find(key);
			return it!=tickets.end() && heights.Current(it->second);
		}
		std::unordered_map<Key,unsigned,Hash> levels;
		void Reset() {samples.clear();native.clear();tickets.clear();levels.clear();casts=0;}
		// Generation may precede a world switch, sculpt or a later modifier.
		// Resolve the diagonal and reject stale tiles using three independent
		// interior points on the same live body. Never query under the tile lock.
		template<class Probe,class Visit>
		void Native(unsigned world,const WeaveContact::Box& box,Probe probe,Visit visit,unsigned limit=budget/2) {
			if(!world || !(box.lo.Dot(box.lo)+box.hi.Dot(box.hi)<1e12)) return;
			const int x0=int(std::floor(box.lo.x)),x1=int(std::floor(box.hi.x));
			const int y0=int(std::floor(box.lo.y)),y1=int(std::floor(box.hi.y));
			if(x1-x0>3 || y1-y0>3) return;
			// A coarse quad can cover all sixteen unit cells in this query.
			// Visit each validated pair only once, including mixed LOD seams.
			std::array<const void*,16> visited{};
			unsigned count=0;
			for(int y=y0;y<=y1;++y) for(int x=x0;x<=x1;++x) {
				const Key tile{world,int(std::floor(double(x)/128)),int(std::floor(double(y)/128)),0};
				auto found=levels.find(tile);
				if(found==levels.end()) {
					if(levels.size()>=32) return;
					found=levels.emplace(tile,heights.Levels(tile.x,tile.y,world)).first;
				}
				if(!found->second) continue;
				for(int scale:{1,2,4,8}) {
					if(!(found->second&unsigned(scale))) continue;
					const int gx=int(std::floor(double(x)/scale))*scale;
					const int gy=int(std::floor(double(y)/scale))*scale;
					const Key key{world,gx,gy,scale};
					auto it=native.find(key);
					if(it!=native.end() && !it->second.empty() && !Current(key)) {
						native.erase(it);tickets.erase(key);it=native.end();
					}
					if(it==native.end()) {
						if(native.size()>=32) return;
						auto& result=native[key];
						std::array<Point,4> v;
						Heights::Ticket ticket;
						if(!heights.Quad(gx,gy,v,scale,&ticket,world)) continue;
						unsigned body=0xffffff;
						for(unsigned i:{0u,2u,1u,3u}) {
							const auto a=v[i],b=v[(i+1)%4],c=v[(i+2)%4];
							auto n=WeaveMesh::Cross(b-a,c-a);
							n=n*(1./std::sqrt(n.Dot(n)));
							bool good=true;
							for(auto p:{a,b,c}) {
								if(casts>=limit) {good=false;break;}
								++casts;
								const auto at=p*.55+(a+b+c)*.15;
								const auto hit=probe(at+Point{0,0,.15},at-Point{0,0,.15});
								if(!hit.Valid(.10) || (body!=0xffffff && body!=hit.body) ||
									!(std::abs(hit.point.z-at.z)<.002 && hit.normal.Dot(n)>.9999)) {good=false;break;}
								body=hit.body;
							}
							if(good) result.push_back({{{a,a},{b,b},{c,c}}});
							// Use one complete, consistent diagonal only.
							if(i>=2) {
								if(result.size()==2) break;
								result.clear();
								body=0xffffff;
							}
						}
						if(!result.empty()) {
							if(heights.Bind(ticket)) tickets.emplace(key,ticket);
							else result.clear();
						}
						it=native.find(key);
					}
					if(it->second.empty()) continue;
					const auto end=visited.begin()+count;
					if(std::find(visited.begin(),end,&it->second)==end) {
						visited[count++]=&it->second;
						for(const auto& tri:it->second) visit(tri);
					}
					break;
				}
			}
		}
		template<class Probe,class Visit>
		void Scan(unsigned cell,const WeaveContact::Box& box,Probe probe,Visit visit) {
			if(!cell || !std::isfinite(box.lo.Dot(box.lo)+box.hi.Dot(box.hi)) ||
				box.lo.Dot(box.lo)>1e12 || box.hi.Dot(box.hi)>1e12) return;
			const int z=int(std::floor((box.lo.z+box.hi.z)*2));
			const int x0=int(std::floor(box.lo.x/spacing)),x1=int(std::floor(box.hi.x/spacing));
			const int y0=int(std::floor(box.lo.y/spacing)),y1=int(std::floor(box.hi.y/spacing));
			if(x1-x0>12 || y1-y0>12) return;
			auto sample=[&](int x,int y)->Sample {
				const Key key{cell,x,y,z};
				if(auto it=samples.find(key);it!=samples.end()) return it->second;
				if(casts>=budget) return {};
				++casts;
				const Point p{x*spacing*.5,y*spacing*.5,(z+.5)*.25};
				auto hit=probe(p+Point{0,0,.34},p-Point{0,0,.34});
				samples.emplace(key,hit);
				return hit;
			};
			for(int y=y0;y<=y1;++y) for(int x=x0;x<=x1;++x) {
				const auto center=sample(2*x+1,2*y+1);
				if(!center.Valid() || center.point.z>box.hi.z+.11 || center.point.z<box.lo.z-.11) continue;
				const Sample v[]={sample(2*x,2*y),sample(2*x+2,2*y),sample(2*x+2,2*y+2),sample(2*x,2*y+2)};
				auto aligned=[&](const Sample& a){
					return a.Valid() && a.body==center.body && a.normal.Dot(center.normal)>.95 &&
						std::abs((a.point-center.point).Dot(center.normal))<.004;
				};
				for(unsigned j=0;j<4;++j) {
					const auto& a=v[j];
					const auto& b=v[(j+1)%4];
					if(!aligned(a) || !aligned(b)) continue;
					WeaveContact::Triangle tri{};
					tri[0]={center.point,center.point};
					tri[1]={a.point,a.point};
					tri[2]={b.point,b.point};
					visit(tri);
				}
			}
		}
	};
}
