// CPU preview of the actual mesh UVs, in an orthographic camera.
#include <algorithm>
#include <cmath>
#include <vector>
extern "C" __declspec(dllexport) void render(int n, const double* points, const double* tex, const unsigned char* atlas,
 int w,int h,const double* flat,unsigned char* image,int width,int height,const double* light) {
 std::vector<double> depth(width*height,-1e9);
 for(int f=0;f<n;f++){
  auto a=points+9*f,b=a+3,c=b+3,uv=tex+6*f;
  double bx=b[0]-a[0],by=b[1]-a[1],cx=c[0]-a[0],cy=c[1]-a[1],d=bx*cy-by*cx;
  if(std::abs(d)<1e-7)continue;
  int xmin=std::max(0,(int)std::min({a[0],b[0],c[0]})),xmax=std::min(width-1,(int)std::max({a[0],b[0],c[0]}));
  int ymin=std::max(0,(int)std::min({a[1],b[1],c[1]})),ymax=std::min(height-1,(int)std::max({a[1],b[1],c[1]}));
  for(int y=ymin;y<=ymax;y++)for(int x=xmin;x<=xmax;x++){
   double dx=x+.5-a[0],dy=y+.5-a[1],s=(dx*cy-dy*cx)/d,t=(dy*bx-dx*by)/d,r=1-s-t;
   if(std::min({r,s,t})<-1e-6)continue;
   double z=r*a[2]+s*b[2]+t*c[2];
   int p=y*width+x;
   if(z<=depth[p])continue;
   depth[p]=z;
   int u=std::clamp(int((r*uv[0]+s*uv[2]+t*uv[4])*w),0,w-1);
   int v=std::clamp(int((1-r*uv[1]-s*uv[3]-t*uv[5])*h),0,h-1);
   for(int k=0;k<3;k++)image[3*p+k]=uv[0]<0 ? (unsigned char)flat[3*f+k] :
      (unsigned char)std::min(255.,light[f]*atlas[3*(v*w+u)+k]);
  }
 }
}
