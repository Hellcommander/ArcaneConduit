#pragma once
#include "WeaveContact.h"
#include <fstream>
#include <cstring>
#include <unordered_map>
#include <memory>
#include <string>

namespace ARC::WeaveSkin
{
	using namespace WeaveContact;
	struct Bind { std::string name; float m[12]; };
	struct Weight {std::uint16_t bone,value;};
	struct Position {std::int16_t x,y,z;};
	struct Shape {
		// Built only for sections that actually burn.
		std::vector<unsigned> neighbors;
		std::vector<Bind> bones;
		std::array<bool,512> used{};
		std::vector<std::uint16_t> indices;
		std::vector<Position> positions;
		// Subdivision vertices stay in local metres, without another quantization.
		std::vector<Point> extra;
		Point Local(std::size_t i) const {
			if(i>=positions.size()) return extra[i-positions.size()];
			const auto p=positions[i];
			return Point{double(p.x),double(p.y),double(p.z)}*scale;
		}
		std::vector<Weight> weights;
		unsigned width{};
		float scale{};
	};
	struct Reader {
		std::ifstream file;
		template<typename T> bool Get(T& val) {
			return bool(file.read(reinterpret_cast<char*>(&val),sizeof(val)));
		}
		template<typename T> bool Array(std::vector<T>& v,unsigned n) {
			v.resize(n);
			return bool(file.read(reinterpret_cast<char*>(v.data()),sizeof(T)*n));
		}
		bool Name(std::string& name) {
			unsigned char size{};
			if(!Get(size)) return false;
			name.resize(size);
			return bool(file.read(name.data(),size)) && name.find('\0')==std::string::npos;
		}
		bool Read(Shape& s) {
			unsigned ni,nv,nb;
			if(!Get(ni)||!Get(nv)||!Get(s.width)||!Get(nb)||!Get(s.scale)||
				!ni||ni>600000||ni%3||!nv||nv>65536||nb>512||s.width>12||
				bool(nb)!=bool(s.width)||!(s.scale>0 && s.scale<1)) return false;
			s.bones.resize(nb);
			for(auto& bone:s.bones) {
				if(!Name(bone.name)||bone.name.empty()||!Get(bone.m)) return false;
				for(auto x:bone.m) if(!std::isfinite(x)) return false;
			}
			if(!Array(s.indices,ni)||!Array(s.positions,nv)||
				(s.width && !Array(s.weights,nv*s.width))) return false;
			for(auto i:s.indices) if(i>=nv) return false;
			for(auto w:s.weights) if(w.value) {
				if(w.bone>=nb) return false;
				s.used[w.bone]=true;
			}
			return true;
		}
	};
	struct Catalog {
		struct Entry {std::streamoff start; unsigned size; std::shared_ptr<Shape> shape;};
		Reader reader;
		std::unordered_map<std::string,Entry> entries;
		std::vector<Entry*> resident;
		explicit Catalog(const char* path) {
			reader.file.open(path,std::ios::binary);
			unsigned magic;
			if(!reader.Get(magic)) return;
			// WSK2 streams a contiguous directory so opening a world cache
			// does not issue a random read for every model.
			if(magic==0x324b5357) {
				std::uint64_t directory;
				if(!reader.Get(directory) || directory<12 || directory>(1ull<<36)) return;
				// One bounded read instead of four formatted stream operations
				// per entry. WSK2 ends with a single zero-length name.
				reader.file.seekg(0,std::ios::end);
				const auto end=std::streamoff(reader.file.tellg());
				if(end<=std::streamoff(directory)) return;
				const auto length=std::size_t(end-std::streamoff(directory));
				if(length>500000ull*(1+255+8+4)+1) return;
				reader.file.seekg(std::streamoff(directory));
				std::vector<char> index(length);
				if(!reader.file.read(index.data(),std::streamsize(length))) return;
				entries.reserve(std::min<std::size_t>(500000,length/68));
				std::uint64_t expected=12;
				std::size_t cursor=0;
				while(cursor<length) {
					const auto n=static_cast<unsigned char>(index[cursor++]);
					if(!n && expected==directory && cursor==length) return;
					if(!n || length-cursor<std::size_t(n)+12 ||
						std::memchr(index.data()+cursor,0,n)) break;
					std::string key(index.data()+cursor,n);
					cursor+=n;
					std::uint64_t offset{};
					unsigned bytes{};
					std::memcpy(&offset,index.data()+cursor,8);
					std::memcpy(&bytes,index.data()+cursor+8,4);
					cursor+=12;
					if(offset!=expected || !bytes || bytes>24000000 || bytes>directory-offset ||
						entries.size()>=500000 ||
						!entries.emplace(std::move(key),Entry{std::streamoff(offset),bytes,{}}).second) break;
					expected+=bytes;
				}
				entries.clear();
				return;
			}
			if(magic!=0x314b5357) return;
			std::string name;
			unsigned size;
			while(reader.Name(name)) {
				if(name.empty()) return;
				if(!reader.Get(size)||!size||size>24000000||entries.size()>=65536) break;
				entries.emplace(name,Entry{reader.file.tellg(),size,{}});
				reader.file.seekg(size,std::ios::cur);
			}
			entries.clear();
		}
		std::shared_ptr<Shape> Find(const char* name) {
			if(!name || !*name) return {};
			const auto it=entries.find(name);
			if(it==entries.end()) return {};
			auto& e=it->second;
			if(e.shape) return e.shape;
			reader.file.clear();
			reader.file.seekg(e.start);
			auto s=std::make_shared<Shape>();
			if(!reader.Read(*s)||reader.file.tellg()!=std::streampos(e.start+e.size)) return {};
			resident.push_back(&e);
			return e.shape=s;
		}
		void Trim() {
			// The directory is immutable. Touch only loaded entries.
			std::erase_if(resident,[](Entry* e) {
				if(e->shape.use_count()>1) return false;
				e->shape.reset();
				return true;
			});
		}
	};
	// Closest point to the origin on a triangle, including degenerate edges.
	inline Point Nearest(Point a,Point b,Point c) {
		const auto ab=b-a,ac=c-a;
		const auto normal=WeaveMesh::Cross(ab,ac);
		const double n2=normal.Dot(normal);
		if(n2>1e-24) {
			const auto p=normal*(a.Dot(normal)/n2);
			const double u=WeaveMesh::Cross(p-a,ac).Dot(normal)/n2;
			const double v=WeaveMesh::Cross(ab,p-a).Dot(normal)/n2;
			if(u>=0 && v>=0 && u+v<=1) return p;
		}
		Point best=a;
		auto edge=[&](Point p,Point q) {
			auto e=q-p;
			const auto d=e.Dot(e);
			if(d>0) p=p+e*std::clamp(-p.Dot(e)/d,0.,1.);
			if(p.Dot(p)<best.Dot(best)) best=p;
		};
		edge(a,b); edge(b,c); edge(c,a);
		return best;
	}
	// Relative motion bounds the speed of every barycentric point. A step
	// of gap / maximum speed cannot skip the first sphere contact.
	struct Ball {
		Point from,to;
		double radius,first{2},finish{1};
		Box box;
		Ball(Point a,Point b,double r,double endTime=1):from(a),to(b),radius(r),finish(std::clamp(endTime,0.,1.)) {
			const double extent=r+1e-5;
			const Point size{extent,extent,extent};
			box.Add(a-size);box.Add(a+size);box.Add(b-size);box.Add(b+size);
		}
		void Test(Triangle tri) {
			// Split on absolute animation knots even when world clipping
			// truncates the projectile before the end of the frame.
			for(int piece=0;piece<4;++piece) {
				const double begin=finish>0 ? .25*piece/finish : 0.;
				if(begin>=first || begin>=1) break;
				const double end=finish>0 ? std::min(1.,.25*(piece+1)/finish) : 1.;
				double speed2=0;
				Triangle relative{};
				for(unsigned j=0;j<3;++j) {
					auto at=[&](double u){return tri[j].At(u*finish)-(from+(to-from)*u);};
					auto& v=relative[j];
					v={at(begin),at(end)};
					auto delta=v.b-v.a;
					speed2=std::max(speed2,delta.Dot(delta));
				}
				const double speed=std::sqrt(speed2);
				double t=0;
				for(int i=0;i<48 && t<=1;++i) {
					const auto p=Nearest(relative[0].At(t),relative[1].At(t),relative[2].At(t));
					const double gap=std::sqrt(p.Dot(p))-radius;
					if(gap<=1e-5) {first=std::min(first,std::lerp(begin,end,t));return;}
					if(!(speed>0)) break;
					t+=gap/speed;
				}
				if(end==1) break;
			}
		}
	};
	struct Plume {
		Point source,hit{};
		double distance2;
		Box box;
		std::array<Point,8> normals{};
		bool cone{},found{};
		unsigned face{~0u};
		Plume(Point from,Point axis,double radius,bool directed):source(from),distance2(radius*radius),cone(directed) {
			const Point r{radius,radius,radius};
			box.Add(from-r);box.Add(from+r);
			if(!cone) return;
			auto side=WeaveMesh::Cross(axis,std::abs(axis.z)<.9 ? Point{0,0,1}:Point{1,0,0});
			side=side*(1/std::sqrt(side.Dot(side)));
			const auto up=WeaveMesh::Cross(axis,side);
			// Inscribed octagon within the .65 cosine half-angle.
			for(unsigned i=0;i<8;++i) {
				double a=i*.7853981633974483;
				normals[i]=side*std::cos(a)+up*std::sin(a)-axis*(.9238795325*std::sqrt(1-.65*.65)/.65);
			}
		}
		void Test(Point a,Point b,Point c,unsigned triangle=~0u) {
			a=a-source;b=b-source;c=c-source;
			auto accept=[&](Point p) {
				const double d=p.Dot(p);
				if(d<=distance2) {found=true;face=triangle;distance2=d;hit=source+p;}
			};
			if(!cone) {accept(Nearest(a,b,c));return;}
			Domain polygon;
			for(auto n:normals) if(!polygon.Clip({n.Dot(a),n.Dot(b),n.Dot(c)})) return;
			auto at=[&](unsigned i){auto w=polygon.p[i];return a*w.x+b*w.y+c*w.z;};
			for(unsigned i=1;i+1<polygon.n;++i) accept(Nearest(at(0),at(i),at(i+1)));
		}
	};
	struct Part {
		std::shared_ptr<Shape> shape;
		std::vector<Vertex> points;
		Box bounds;
		// Retain native index locality. Refit the two levels from both poses
		// once per frame, shared by ray, lobe, tip and fragment queries.
		static constexpr std::size_t block=32*3, fan=8;
		std::vector<Box> leaves,groups;
		std::string surfaceName;
		static Box* Scratch(std::size_t n) {
			thread_local std::vector<Box> scratch;
			scratch.assign(n,Box{});
			return scratch.data();
		}
		void Refit(bool stationary=false,Box* boxes=nullptr) {
			const auto& idx=shape->indices;
			leaves.assign((idx.size()+block-1)/block,Box{});
			groups.assign((leaves.size()+fan-1)/fan,Box{});
			// Indexed triangles often reuse each vertex six times. Evaluate
			// its five pose samples once. Scratch is bounded by the u16 mesh.
			if(!stationary && !boxes && idx.size()>points.size()*2) {
				boxes=Scratch(points.size());
				for(std::size_t i=0;i<points.size();++i) points[i].Bound(boxes[i]);
			}
			for(std::size_t n=0;n<leaves.size();++n) {
				Box leaf;
				const auto end=std::min(idx.size(),(n+1)*block);
				if(stationary) {
					// Independent extrema avoid a 96-element dependency chain.
					Box second;
					auto i=n*block;
					for(;i+1<end;i+=2) {
						leaf.Add(points[idx[i]].b);
						second.Add(points[idx[i+1]].b);
					}
					if(i<end) leaf.Add(points[idx[i]].b);
					leaf.Include(second);
				} else if(boxes) {
					Box second;
					auto i=n*block;
					for(;i+1<end;i+=2) {
						leaf.Include(boxes[idx[i]]);
						second.Include(boxes[idx[i+1]]);
					}
					if(i<end) leaf.Include(boxes[idx[i]]);
					leaf.Include(second);
				} else {
					for(auto i=n*block;i<end;++i) points[idx[i]].Bound(leaf);
				}
				leaves[n]=leaf;
				groups[n/fan].Include(leaf);
			}
		}
		template<class F> void Visit(const Box& query,F visit,std::size_t resume=0) const {
			if(!bounds.Overlaps(query)) return;
			const auto count=shape->indices.size();
			if(resume>=count) return;
			if(groups.empty()) {visit(resume,count);return;}
			for(std::size_t g=resume/(block*fan);g<groups.size();++g) {
				if(!groups[g].Overlaps(query)) continue;
				const auto end=std::min(leaves.size(),(g+1)*fan);
				for(auto n=std::max(g*fan,resume/block);n<end;++n) if(leaves[n].Overlaps(query))
					visit(std::max(resume,n*block),std::min(count,(n+1)*block));
			}
		}
		// Stationary rigid geometry needs one transform per unique vertex
		// and a single position per bound, regardless of triangle valence.
		template<class F> bool Stationary(F transform) {
			if(!shape || shape->width) return false;
			bounds={};
			points.resize(shape->positions.size()+shape->extra.size());
			for(std::size_t i=0;i<points.size();++i) {
				const auto w=transform(shape->Local(i));
				if(!std::isfinite(w.Dot(w))) return false;
				points[i]={w,w};
				bounds.Add(w);
			}
			Refit(true);
			return true;
		}
		// A previous frame can contain motion. Freeze unchanged vertices at
		// its endpoint and discard the old sweep, even for blended joints.
		template<class Transform> bool Pose(Transform transform,const std::vector<unsigned char>* dirty=nullptr) {
			const auto& s=*shape;
			bounds={};
			if(points.size()!=(s.positions.size()+s.extra.size()) || (dirty && dirty->size()!=s.bones.size())) dirty=nullptr;
			points.resize((s.positions.size()+s.extra.size()));
			auto* boxes=s.indices.size()>points.size()*2 ? Scratch(points.size()):nullptr;
			bool discontinuity=false;
			for(std::size_t i=0;i<points.size();++i) {
				if(dirty && s.width) {
					bool changed=false;
					for(unsigned j=0;j<s.width;++j) {
						const auto w=s.weights[i*s.width+j];
						if(w.value && (*dirty)[w.bone]) {changed=true;break;}
					}
					if(!changed) {
						auto& v=points[i];
						v={v.b,v.b};
						if(boxes) boxes[i].Add(v.b);
						bounds.Add(v.b);
						continue;
					}
				}
				const Point v=s.Local(i);
				auto& dst=points[i];
				if(!s.width) dst=transform(0,v);
				else {
					double sum=0;
					Vertex result{};
					for(unsigned j=0;j<s.width;++j) {
						auto w=s.weights[i*s.width+j];
						if(!w.value) continue;
						const auto& m=s.bones[w.bone].m;
						auto x=transform(w.bone,{v.x*m[0]+v.y*m[3]+v.z*m[6]+m[9],
							v.x*m[1]+v.y*m[4]+v.z*m[7]+m[10],
							v.x*m[2]+v.y*m[5]+v.z*m[8]+m[11]});
						sum+=w.value;
						result.a=result.a+x.a*w.value;
						result.b=result.b+x.b*w.value;
						result.bend=result.bend+x.bend*w.value;
						result.early=result.early+x.early*w.value;
						result.late=result.late+x.late*w.value;
					}
					if(!sum) return false;
					dst={result.a*(1/sum),result.b*(1/sum),result.bend*(1/sum),result.early*(1/sum),result.late*(1/sum)};
				}
				if(!std::isfinite(dst.b.Dot(dst.b))) return false;
				auto delta=dst.a-dst.b;
				// Finite squared norms check all three residuals without square
				// roots. A straight track has extrema only at its two endpoints.
				const auto curvature=dst.bend.Dot(dst.bend)+dst.early.Dot(dst.early)+dst.late.Dot(dst.late);
				if(!(delta.Dot(delta)<4) || !std::isfinite(curvature)) discontinuity=true;
				auto& extent=boxes ? boxes[i]:bounds;
				if(curvature==0) {extent.Add(dst.a);extent.Add(dst.b);}
				else dst.Bound(extent);
				if(boxes) bounds.Include(extent);
			}
			// Never stretch triangles between reset and still-moving vertices.
			if(discontinuity) {
				bounds={};
				for(auto& v:points) {v={v.b,v.b}; bounds.Add(v.b);}
			}
			Refit(discontinuity,discontinuity ? nullptr:boxes);
			return true;
		}
		// Nearest two-sided Moller-Trumbore intersection at the requested frame fraction.
		double Ray(Point from,Point to,double limit,double time=1) const {
			Box box;
			box.Add(from);box.Add(to);
			const auto d=to-from;
			const auto& idx=shape->indices;
			Visit(box,[&](auto first,auto last) {
				for(std::size_t i=first;i<last;i+=3) {
					const auto a=points[idx[i]].At(time);
					const auto e=points[idx[i+1]].At(time)-a,f=points[idx[i+2]].At(time)-a;
					const auto h=WeaveMesh::Cross(d,f);
					const double det=e.Dot(h);
					if(std::abs(det)<1e-12) continue;
					const auto v=from-a;
					const double u=v.Dot(h)/det;
					if(u<0 || u>1) continue;
					const auto q=WeaveMesh::Cross(v,e);
					const double w=d.Dot(q)/det;
					if(w<0 || u+w>1) continue;
					const double t=f.Dot(q)/det;
					if(t>=0 && t<=1 && t<limit) limit=t;
				}
			});
			return limit;
		}
		void SweepBall(Ball& ball,bool current=false) const {
			const auto& idx=shape->indices;
			Visit(ball.box,[&](auto first,auto last) {
				for(auto i=first;i<last && ball.first>0;i+=3) {
					Triangle tri{points[idx[i]],points[idx[i+1]],points[idx[i+2]]};
					if(current) for(auto& v:tri) v={v.b,v.b};
					ball.Test(tri);
				}
			});
		}
		void Sample(Plume& plume,double time) const {
			const auto& idx=shape->indices;
			Visit(plume.box,[&](auto first,auto last) {
				for(auto i=first;i<last;i+=3)
					plume.Test(points[idx[i]].At(time),points[idx[i+1]].At(time),points[idx[i+2]].At(time),unsigned(i/3));
			});
		}
		template<class Query> void Test(Query& sweep,double limit) const {
			const auto& idx=shape->indices;
			Visit(sweep.bounds,[&](auto first,auto last) {
				for(auto i=first;i<last;i+=3)
					sweep.Add({points[idx[i]],points[idx[i+1]],points[idx[i+2]]},limit);
			});
		}
	};
	struct Body {
		std::vector<Part> skin,shield;
		Interval Test(const WeaveSurface::SweepMesh& mesh,double a,double b,double limit,bool block) const {
			WeaveContact::Sweep sweep(mesh,a,b);
			for(auto& part:block?shield:skin) part.Test(sweep,limit);
			return sweep.First(block);
		}
	};
}
