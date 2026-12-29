// Controlled material study on a tilted plane.
// This pass renders the installed DDS with the same feature include as Lighting.hlsl.
#include "Settings.hlsli"
#include "Vyrthland.hlsli"
#include "Field.hlsli"
Texture2D<float4> Base : register(t0);
Texture2D<float4> Normal : register(t1);
Texture2D<float4> Packed : register(t2);
Texture2D<float4> Height : register(t3);
SamplerState wrapSampler : register(s0);

float4 main(float4 frag : SV_Position) : SV_Target
{
    float2 q = (frag.xy - 0.5*float2(WIDTH,HEIGHT)) / WIDTH;
    float3 v = normalize(float3(0,-0.70,0.71414));
    float3 ray = normalize(-v + float3(q.x,-q.y*v.z,q.y*v.y) * SPAN);
    float3 eye = v * (DISTANCE / 0.01428);
    float3 rel = ray * (-eye.z / ray.z);
    float3 plane = rel + eye;
    float3 observer = eye + float3(16423.125, -71643.25, 27.5);
    float2 uv = CENTER + plane.xy / TILE;
    float3 view = -ray;
    float3 dx=ddx(rel), dy=ddy(rel);
    float2 ux=ddx(uv), uy=ddy(uv);
    // Simple reference parallax, independent of the host's Extended Materials tuning.
    float2 travel = -view.xy * 1.12 / (max(0.25,view.z)*TILE);
    float2 probe = uv - 0.5 * travel;
    float depth = 0.0;
    float previous = 1.0;
    [loop] for (int i=0; i<=28; ++i)
    {
        float d = i/28.0;
        float error = 1.0 - Height.SampleGrad(wrapSampler,probe+travel*d,ux,uy).r - d;
        if(error <= 0.0) {
            depth = max(0.0, d + (error/max(1e-6,previous-error))/28.0);
            break;
        }
        previous = error;
    }
    float2 hit = probe + depth*travel;
    float3 macroOffset=Microgeometry::BaseOffset(hit-uv,ux,uy,dx,dy,1.0);
    float3 color = pow(saturate(Base.SampleGrad(wrapSampler,hit,ux,uy).rgb),2.2);
    float4 rma = Packed.SampleGrad(wrapSampler,hit,ux,uy);
    float3 n = Normal.SampleGrad(wrapSampler,hit,ux,uy).rgb * 2.0 - 1.0;
    if (n.z == -1.0) n.z=sqrt(saturate(1.0-dot(n.xy,n.xy)));
    n = normalize(n);
    float2 fade = Microgeometry::Visibility(length(rel),dx,dy);
    float4 w = Microgeometry::Identify(Packed);
    if (!BASELINE && SharedData::microgeometrySettings.Enabled != 0)
        Microgeometry::Apply(w,fade,rel+macroOffset,observer,float3x3(1,0,0,0,1,0,0,0,1),view,n,color,rma.x,rma.z);
#if MODE == 1
    return float4(n,rma.x);
#else
    return float4(color,rma.z);
#endif
}
