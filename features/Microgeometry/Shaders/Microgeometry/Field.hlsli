// Vyrthland Microgeometry. Input and output are in the tangent frame used by Lighting.
namespace Microgeometry
{
    // Compare the full R/B pattern, not just a table bucket. The packed surface
    // texture is linear BC7. No new samplers, constant buffers or texture slots.
    float4 Identify(Texture2D<float4> tex)
    {
        uint4 bytes = (uint4)round(255.0 * float4(tex.Load(int3(2,3,6)).rb, tex.Load(int3(13,1,6)).rb));
        uint key = bytes.x | (bytes.y << 8) | (bytes.z << 16) | (bytes.w << 24);
        uint2 record = Materials[((key ^ (key >> 16)) * Multiplier) >> 24];
        uint id = (key == record.x) ? record.y : 0u;
        return float4(id == 1u, id == 2u, id == 3u, id == 4u);
    }

    void Layer(inout float4 selection, Texture2D<float4> tex, float weight, bool pbr)
    {
        [branch] if (pbr && weight > 0.01)
            selection += weight * Identify(tex);
    }

    // Game units per pixel. Filter both bands separately at grazing angles and
    // low resolution. No frame index or screen-space jitter in the field.
    float2 Visibility(float distanceGU, float3 dx, float3 dy)
    {
        float size = sqrt(max(dot(dx, dx), dot(dy, dy)));
        float range = 1.0 - smoothstep(SharedData::microgeometrySettings.FullMetres, max(SharedData::microgeometrySettings.FullMetres + 0.01, SharedData::microgeometrySettings.EndMetres), distanceGU * 0.01428);
        return range * (1.0 - smoothstep(float2(0.068,0.018),float2(0.225,0.064),size));
    }

    // Pull back the material's original UV displacement to its world-space
    // tangent plane. Ignore missing height and degenerate or implausible UVs.
    float3 BaseOffset(float2 duv, float2 ux, float2 uy, float3 dx, float3 dy, float hasHeight)
    {
        float det = ux.x * uy.y - ux.y * uy.x;
        float3 d = 0;
        if (hasHeight > 0 && det*det > max(1e-20, dot(ux,ux)*dot(uy,uy)*1e-8))
        {
            float2 delta = float2(duv.x*uy.y-duv.y*uy.x, duv.y*ux.x-duv.x*ux.y) / det;
            d = dx * delta.x + dy * delta.y;
            d *= 1.0 - smoothstep(64.0,256.0,dot(d,d));
        }
        return d;
    }

    // Each point contributes a compact cubic radial kernel. At most two
    // centres in each cubic sublattice can be inside the support sphere.
    // The last three components are the analytic gradient in lattice units.
    float4 Kernel(float3 p, int3 cell, uint seed)
    {
        uint h = (asuint(cell.x)*1597334677u) ^ (asuint(cell.y)*3812015801u) ^
                 (asuint(cell.z)*2798796415u) ^ seed;
        h = (h ^ (h >> 16)) * 2246822519u;
        // Each kernel has its own randomly tilted facet, without a fixed
        // peak at its centre. Different tilts break up the lattice in plane cuts.
        float3 tilt = (float3((h >> uint3(0,8,16)) & 255u) - 127.5) * (4.4/127.5);
        float value = dot(tilt,p) + (float(h >> 24)-127.5) * (0.55/127.5);
        float r = saturate(1.0 - 2.0 * dot(p,p));
        return (r*r) * float4(r*value,r*tilt - (12.0*value)*p);
    }

    float4 Pair(float3 p, int3 tile, uint seed)
    {
        float3 center = floor(p + 0.5);
        float3 delta = p - center;
        float3 d = abs(delta);
        float3 axis = (d.x >= max(d.y,d.z)) ? float3(1,0,0) :
                      (d.y >= d.z ? float3(0,1,0) : float3(0,0,1));
        float3 stepToNext = axis * sign(delta);
        int3 key = tile + (int3)center;
        return Kernel(delta,key,seed) + Kernel(delta-stepToNext,key+(int3)stepToNext,seed);
    }

    float4 Grain(float3 p, int3 tile)
    {
        return Pair(p,tile,1234567u) + Pair(p+0.5,tile,36434153u);
    }

    // Two orthonormal rotations with integer numerators preserve continuity
    // across rebasing boundaries, even at distant Tamriel cell coordinates.
    static const float3x3 CoarseAxes = float3x3(-1,2,2, 2,-1,2, 2,2,-1);
    static const float3x3 FineAxes   = float3x3(2,2,1, -1,2,-2, -2,1,2);

    void Apply(float4 weights, float2 fade, float3 relativePos, float3 camera,
               float3x3 tbnTr, float3 view, inout float3 n, inout float3 albedo,
               inout float roughness, inout float ao)
    {
        float4 mix = max(SharedData::microgeometrySettings.Gains,0.0) * weights;
        float coverage = dot(mix,1.0);
        float gain = clamp(coverage * SharedData::microgeometrySettings.Strength,0.0,1.75);
        if (gain <= 0 || fade.x <= 0)
            return;
        mix /= max(coverage,1e-6);
        [branch] if (SharedData::microgeometrySettings.ShowMaterials != 0)
        {
            float3 label = mix.x*float3(0.08,0.55,0.95) + mix.y*float3(0.95,0.27,0.05) +
                           mix.z*float3(0.11,0.8,0.21) + mix.w*float3(0.93,0.76,0.12);
            albedo = lerp(albedo,label,saturate(fade.x*coverage));
            return;
        }
        float3 tile = floor(camera / 144.0);
        float3 p = relativePos + (camera - tile * 144.0);
        // 0.75 and 0.15 game units = 10.71 mm and 2.14 mm pitches.
        int3 baseCell = (int3)(mul(CoarseAxes,tile) * 64.0);
        float3 pos = mul(CoarseAxes,p) / 2.25;
        float relief = gain * (0.58 + 0.42*saturate(ao*1.5));
        float amplitude = dot(mix,float4(0.075,0.082,0.052,0.035)) * relief * fade.x;
        float3 shift = 0;
        [branch] if (SharedData::microgeometrySettings.Parallax != 0)
        {
            // One bounded view-ray correction from signed coarse height. Keep
            // the fine field attached to the same displaced point, even on slopes.
            float ndv = dot(tbnTr[2],view);
            float3 lateral = view - tbnTr[2]*ndv;
            float h = Grain(pos,baseCell).x;
            shift = lateral * (0.75 * amplitude * h / max(abs(ndv),0.48));
            pos += mul(CoarseAxes,shift) / 2.25;
        }
        float4 coarse = Grain(pos,baseCell);
        float4 fine = 0;
        [branch] if (fade.y > 0.0 && SharedData::microgeometrySettings.FineGrain != 0)
        {
            int3 fineCell = (int3)(mul(FineAxes,tile) * 320.0);
            fine = Grain(mul(FineAxes,p+shift)/0.45 + 0.3125,fineCell);
        }
        // Narrow mineral boundaries on stone, rounder aggregates elsewhere.
        // The smooth groove and its derivative are filtered together.
        float x = (coarse.x + 0.22) * 5.0;
        float edge = saturate(1.0-x*x);
        float mineral = mix.x * fade.y;
        float bevel = 1.0 + 2.9 * x * edge * mineral;
        float fineAmp = dot(mix,float4(0.082,0.070,0.047,0.091)) * relief * fade.y;
        float3 slopeWS = (mul(coarse.yzw,CoarseAxes) * (amplitude * bevel) +
                          mul(fine.yzw,FineAxes) * fineAmp) / 3.0;
        float2 slope = mul(tbnTr,slopeWS).xy;
        slope *= rsqrt(1.0 + 3.4 * dot(slope,slope));
        float3 combined = float3(n.xy - slope * max(n.z,0.0), n.z);
        float norm2 = dot(combined,combined);
        n = norm2 > 1e-8 ? combined * rsqrt(max(norm2,1e-8)) : n;

        float groove = edge*edge * mineral;
        float grain = (coarse.x*fade.x + fine.x*fade.y*0.71) * relief;
        float fleck = smoothstep(0.28,0.86,fine.x) * mineral * gain;
        float contrast = dot(mix,float4(0.17,0.12,0.082,0.09));
        albedo *= max(0.5,1.0 + contrast * grain - 0.10 * groove * gain + 0.21 * fleck);
        roughness = saturate(roughness - 0.070 * grain - 0.17 * fleck + 0.028 * groove * gain);
        ao *= 1.0 - saturate(0.06 * groove * gain + 0.055 * max(-grain,0.0));
    }
}
