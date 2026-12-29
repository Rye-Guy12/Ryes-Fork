#include "Settings.hlsli"
#include "Vyrthland.hlsli"
#include "Field.hlsli"
Texture2D<float4> A : register(t0);
Texture2D<float4> B : register(t1);
Texture2D<float4> C : register(t2);
Texture2D<float4> D : register(t3);
float4 main(float4 pos : SV_Position) : SV_Target {
#if BLEND
    float4 value = 0;
    Microgeometry::Layer(value, A, 0.125, true);
    Microgeometry::Layer(value, B, 0.250, true);
    Microgeometry::Layer(value, C, 0.500, true);
    Microgeometry::Layer(value, D, 0.125, true);
    if (pos.x < 1) return value;
    if (pos.x < 2) Microgeometry::Layer(value, A, 1.0, false);
    else Microgeometry::Layer(value, B, 0.0, true);
    return value;
#else
    if (pos.x < 1) return Microgeometry::Identify(A);
    if (pos.x < 2) return Microgeometry::Identify(B);
    if (pos.x < 3) return Microgeometry::Identify(C);
    return Microgeometry::Identify(D);
#endif
}
