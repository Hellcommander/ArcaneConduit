// Orthographic, supersampled depth buffer for small animated paperdolls.
#include <algorithm>
#include <cmath>
#include <vector>
using namespace std;
struct V { float x,y,z; };
extern "C" __declspec(dllexport) void render(int w,int h,int count,V* verts,int* indices,V* rgb,unsigned char* dst){
    vector<float> depth(w*h,-1e10f);
    // Normals are shared only across welded vertices of the same component.
    int n=*max_element(indices,indices+count*3)+1;
    vector<V> normals(n,V{0,0,0});
    for(int i=0;i<count;i++){
        V a=verts[indices[3*i]],b=verts[indices[3*i+1]],c=verts[indices[3*i+2]];
        V u{b.x-a.x,b.y-a.y,b.z-a.z},v{c.x-a.x,c.y-a.y,c.z-a.z};
        V f{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};
        float inv=1.f/sqrt(f.x*f.x+f.y*f.y+f.z*f.z+1.e-16f);
        for(int l=0;l<3;l++){
            V &r=normals[indices[3*i+l]];
            r.x+=inv*f.x;r.y+=inv*f.y;r.z+=inv*f.z;
        }
    }
    for(auto &r:normals){
        float inv=1.f/sqrt(r.x*r.x+r.y*r.y+r.z*r.z+1.e-16f);
        r.x*=inv;r.y*=inv;r.z*=inv;
    }
    for(int i=0;i<count;i++){
        V a=verts[indices[3*i]],b=verts[indices[3*i+1]],c=verts[indices[3*i+2]];
        float u=b.x-a.x,v=b.y-a.y,k=b.z-a.z,s=c.x-a.x,t=c.y-a.y,l=c.z-a.z;
        float det=u*t-v*s;
        if(abs(det)<.0001f)continue;
        float nx=v*l-k*t,ny=k*s-u*l,nz=det;
        float inv=(det<0?-1.f:1.f)/sqrt(nx*nx+ny*ny+nz*nz);
        V aa=normals[indices[3*i]],bb=normals[indices[3*i+1]],cc=normals[indices[3*i+2]];
        int xmin=max(0,(int)floor(min({a.x,b.x,c.x}))),xmax=min(w-1,(int)ceil(max({a.x,b.x,c.x})));
        int ymin=max(0,(int)floor(min({a.y,b.y,c.y}))),ymax=min(h-1,(int)ceil(max({a.y,b.y,c.y})));
        for(int y=ymin;y<=ymax;y++)for(int x=xmin;x<=xmax;x++){
            float m=((x-a.x)*t-(y-a.y)*s)/det,n=(u*(y-a.y)-v*(x-a.x))/det;
            if(m<0||n<0||m+n>1)continue;
            int j=y*w+x;
            float z=a.z+k*m+l*n;
            if(z<=depth[j])continue;
            depth[j]=z;
            auto p=dst+j*4;
            float side=det>0?1.f:-1.f;
            float X=.29f*nx*inv+.71f*side*((1-m-n)*aa.x+m*bb.x+n*cc.x);
            float Y=.29f*ny*inv+.71f*side*((1-m-n)*aa.y+m*bb.y+n*cc.y);
            float Z=.29f*nz*inv+.71f*side*((1-m-n)*aa.z+m*bb.z+n*cc.z);
            float dot=max(0.f,-.44f*X-.74f*Y+.51f*Z);
            float rim=max(0.f,.82f*X-.52f*Y-.24f*Z);
            float light=.52f+.123f*floorf(6.2f*dot+.26f)+.42f*rim*rim;
            float glint=dot>.961f?17.f:0.f;
            p[0]=min(255.f,rgb[i].x*light+glint);
            p[1]=min(255.f,rgb[i].y*light+glint+3);
            p[2]=min(255.f,rgb[i].z*light+glint+9+14*rim);
            p[3]=255;
        }
    }

    // Depth separation at the silhouette and the overlap of articulated parts.
    const int dx[]={-1,1,0,0,-1,1,1,-1},dy[]={0,0,-1,1,-1,-1,1,1};
    for(int y=3;y<h-3;y++)for(int x=3;x<w-3;x++){
        int j=y*w+x;
        auto p=dst+4*j;
        if(depth[j]<-1e8f){
            for(int k=0;k<8;k++){
                if(depth[j+dx[k]+dy[k]*w]>-1e8f){
                    p[0]=32;p[1]=25;p[2]=39;p[3]=234;break;
                }
            }
            continue;
        }
        float shade=0;
        bool edge=false;
        for(int k=0;k<8;k++){
            int dir=dx[k]+dy[k]*w;
            edge|=depth[j+dir]<-1e8f;
            float jump=depth[j+2*dir]-depth[j];
            if(jump>5.f)shade+=.112f;
            if(depth[j+3*dir]-depth[j]>9.f)shade+=.033f;
        }
        float brightness=1.f-min(.48f,shade);
        if(edge)brightness*=.67f;
        for(int k=0;k<3;k++)p[k]=(unsigned char)min(255.f,p[k]*brightness+shade*(k==2?12:4));
    }
}

// Resolve four depth-tested subpixels to a single palette index. The
// palette is shared by all poses, so motion cannot change the colour ramps.
extern "C" __declspec(dllexport) void resolve(int w,int h,unsigned char* src,V* ramp,int count,unsigned char* dst){
    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
        int a=0,b=0;
        float r=0,g=0,t=0;
        for(int k=0;k<4;k++){
            auto p=src+4*((2*y+k/2)*2*w+2*x+k%2);
            if(!p[3])continue;
            b++;
            if(p[3]==255){a++;r+=p[0];g+=p[1];t+=p[2];}
        }
        if(!a && b<3)continue;
        int idx=0;
        if(a>=2){
            float f=(a==2?.75f:1.f)/a;
            r*=f;g*=f;t*=f;
            float best=1e9f;
            for(int i=0;i<count;i++){
                float dr=r-ramp[i].x,dg=g-ramp[i].y,db=t-ramp[i].z;
                float loss=2*dr*dr+3*dg*dg+2*db*db;
                if(loss<best){idx=i;best=loss;}
            }
        }
        auto p=dst+4*(y*w+x);
        p[0]=ramp[idx].x;p[1]=ramp[idx].y;p[2]=ramp[idx].z;p[3]=255;
    }
}
