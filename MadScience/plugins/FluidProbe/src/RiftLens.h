// World-space Riftcaller effects. Each lens snapshots its own tile before refraction.
// No pixel reads a neighbouring colour that another shader invocation is changing.
#pragma once
namespace FLP::Particles
{
constexpr auto kRiftLens = R"rift(
Texture2D<float> Depth : register(t1);
RWTexture2D<float4> Color : register(u0);
RWStructuredBuffer<uint2> Scene : register(u1);
cbuffer Aperture : register(b1) {
    float2 Center; float Radius; float Z;
    float Age; float Fade; uint Kind; uint Side;
    uint Capture; uint Reversed; float2 Parallax;
    float4 U; float4 V;
};
float rim(float r, float at, float width) {
    float q=(r-at)/width;
    return exp2(-q*q);
}
bool behind(float depth, float z) {
    return Reversed ? (1-z)*1.04 < depth : z > depth + 0.001;
}
float3 sampleScene(int2 at, float3 fallback) {
    at = clamp(at, int2(0,0), int2(Side-1,Side-1));
    uint2 p = Scene[at.y * Side + at.x];
    float3 decoded=float3(f16tof32(p.x & 65535u),f16tof32(p.x >> 16u),f16tof32(p.y & 65535u));
    return (p.y & 0x80000000u) != 0u ? fallback : decoded;
}
[numthreads(8,8,1)]
void main(uint3 tid:SV_DispatchThreadID) {
    if(any(tid.xy>=Side)) return;
    uint w,h,dw,dh;
    Color.GetDimensions(w,h);
    Depth.GetDimensions(dw,dh);
    int2 pixel = int2(floor(Center)) + int2(tid.xy) - int(Side/2);
    bool outside=any(pixel<0)||any(pixel>=int2(w,h));
    uint idx=tid.y*Side+tid.x;
    if(outside) {
        if(Capture) Scene[idx]=uint2(0,0x80000000u);
        return;
    }
    int2 dp=int2((float2(pixel)+0.5)*float2(dw,dh)/float2(w,h));
    float2 delta=float2(pixel)+0.5-Center;
    float2 u=U.xy-delta*U.w, v=V.xy-delta*V.w;
    float det=u.x*v.y-u.y*v.x;
    float2 plane=float2(delta.x*v.y-delta.y*v.x, u.x*delta.y-u.y*delta.x) /
        (abs(det)>0.001?det:1.0);
    float wClip=1+dot(plane,float2(U.w,V.w));
    float z=Z+dot(plane,float2(U.z,V.z))/max(wClip,0.0001);
    bool blocked=abs(det)<=0.001 || wClip<=0 || z<0 || z>1 || behind(Depth.Load(int3(dp,0)),z);
    float4 bg=Color[pixel];
    if(Capture) {
        Scene[idx]=uint2(f32tof16(bg.r)|(f32tof16(bg.g)<<16),f32tof16(bg.b)|(blocked?0x80000000u:0u));
        return;
    }
    if(blocked) return;
    float2 uv=(float2(pixel)+0.5-Center)/Radius;
    bool outlet=Kind==1, vortex=Kind==2, tear=Kind==3, press=Kind==4;
    float2 p=plane;
    if(tear) p.x=p.x*2.2+0.19*sin(p.y*3.2+Age);
    if(vortex) p*=1.0+0.045*sin(3*Age+length(p)*7);
    float r=length(p);
    if(r>=1) return;
    float a=atan2(p.y, p.x+0.00001);
    float t=Age*(Kind==6?3.4:outlet?-1:1);
    float swirl=sin(a*3+5*r+2*t)*0.55+sin(7*a-9*r-3*t)*0.23;
    float horizon=0.53+0.016*swirl;
    float warp=rim(r,horizon,0.24);
    float2 offset=(uv*(outlet?-0.14:0.14)+float2(-uv.y,uv.x)*0.14)*warp;
    float3 curved=sampleScene(int2(round(float2(tid.xy)+Radius*offset)),bg.rgb);
    float3 tint=outlet?float3(0.35,0.86,1.0):(press?float3(0.75,0.54,1):float3(0.47,0.14,1));
    float3 ice=outlet?float3(0.96,1,1):float3(0.88,0.69,1);
    float pulse=0.5+0.5*sin(27*r+6*t+2*swirl);
    // Exposure-independent dark surround keeps the arcs legible in bright interiors.
    float3 col=lerp(curved,curved/(1.0+curved*3.5),0.85*rim(r,0.60,0.26));
    if(Kind==5) col+=tint*rim(r,0.77+0.05*sin(a*5+t*3),0.022);
    if(Kind==6) col+=ice*rim(r,0.85-0.5*frac(Age*2),0.035);
    if(press) {
        float ring=rim(r,0.80,0.012)+0.4*rim(r,0.73,0.025);
        float band=1-smoothstep(0.055,0.12,abs(r-0.77));
        col=lerp(col,float3(0.015,0.006,0.065),band);
        col+=tint*(ring*(0.7+0.3*cos(a*16+Age*2))+0.025*pulse);
    } else {
        // Sample a receding helix in depth. Its throat bends and tapers with distance.
        float tunnel=0;
        if(r<0.67) {
            [unroll] for(int i=0;i<10;i++) {
                float z=(i+0.5)*0.1;
                float2 q=p*(1+4*z)+z*(Parallax*1.6+float2(sin(4*z+t),cos(5*z-t))*0.21);
                float wall=rim(length(q),0.52,0.10);
                float spiral=sin(2*a+z*16+t*3+swirl);
                tunnel+=wall*(0.36+0.28*spiral)*(1-z*0.68);
            }
        }
        float interior=1-smoothstep(horizon-0.06,horizon+0.03,r);
        float3 core=outlet?float3(0.04,0.16,0.36):float3(0.018,0.006,0.052);
        col=lerp(col,core+tint*tunnel*0.62,interior*0.995);
        float arc=pow(saturate(0.5+0.5*cos(a*2-12*r-t*3+swirl)),3);
        float filament=rim(r,horizon+0.15+0.055*swirl,0.027)*arc;
        col+=ice*(rim(r,horizon,0.018)*0.92+filament);
        col+=tint*(warp*(0.18+0.28*pulse+0.34*arc)+0.36*rim(r,horizon,0.05));
    }
    if(outlet) {
        float edge=1-smoothstep(0.018,0.062,abs(r-0.67));
        col=lerp(col,float3(0.007,0.021,0.074),edge);
    }
    float alpha=Fade*(1-smoothstep(0.86,1.0,r))*(1-smoothstep(0.90,1.0,length(uv)));
    Color[pixel]=float4(lerp(bg.rgb,col,alpha),bg.a);
}
)rift";
}
