#include "Settings.hlsli"
#include "Vyrthland.hlsli"
#include "Field.hlsli"
float4 main(float4 frag : SV_Position) : SV_Target
{
    int mode=(int)frag.y;
    float f=(frag.x-0.5)/1023.0;
    float dist=(mode==0)?(3.0*f):0.4;
    float size=(mode==1)?f*0.32:0.01;
    float2 vis=Microgeometry::Visibility(dist/0.01428,float3(size,0,0),float3(0,size,0));
    if(mode<2) return float4(vis,0,1);
    if(mode==2) return float4(Microgeometry::BaseOffset(float2(0.1,-0.2),0,0,1,1,1),1);
    if(mode==3) return float4(Microgeometry::BaseOffset(float2(0.1,-0.2),float2(0.1,0),float2(0,0.1),float3(1,0,0),float3(0,1,0),1),1);
    float3 n = float3(0,0,1), albedo=0.4;
    float r=0.55, ao=0.75;
    float3 world=float3(-287998.0,103680.0,1872.0);
    float3 cam=world+float3((mode==4?-3.0:4.0),0,0);
    float3 rel=world-cam+float3(frag.x*0.03125,1.0,0.625);
    Microgeometry::Apply(float4(1,0,0,0),vis,rel,cam,float3x3(1,0,0,0,1,0,0,0,1),float3(0,0,1),n,albedo,r,ao);
    return float4(n,r);
}
