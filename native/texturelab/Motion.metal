// Two consecutive SDR presents, already scaled to the display. Vectors are
// offsets from the midpoint, in output pixels. Neither the game nor the
// compositor provides depth, camera matrices or object identifiers.
#include <metal_stdlib>
using namespace metal;

constexpr sampler bilinear(coord::normalized, address::clamp_to_edge,
                           filter::linear, mip_filter::nearest);

static half difference(half3 a, half3 b) {
    return dot(abs(a - b), half3(0.28h, 0.55h, 0.17h));
}

struct Search {
    float2 inverse;
    float2 center;
    float step;
    uint mip;
};

// Symmetric block matching. At the coarsest level cover up to 128 pixels
// between game frames. Refine one level at a time, keeping the zero-motion
// hypothesis available even in a rapidly panning scene.
static float cost(texture2d<half> a, texture2d<half> b, Search grid, float2 delta) {
    float2 offset = delta * grid.inverse;
    half error = 0;
    for (int j = -1; j <= 1; ++j) {
        for (int i = -1; i <= 1; ++i) {
            float2 p = grid.center + float2(i,j) * grid.step * grid.inverse;
            half3 x = a.sample(bilinear, p - offset, level(grid.mip)).rgb;
            half3 y = b.sample(bilinear, p + offset, level(grid.mip)).rgb;
            error += min(difference(x,y), 0.35h);
        }
    }
    return float(error) / 9.0f;
}

// Search in parallel across a wide region. A larger support window gives
// camera pans a stable seed even on repeating patterns (fences, windows).
kernel void vfgCamera(texture2d<half> a [[texture(0)]],
                      texture2d<half> b [[texture(1)]],
                      texture2d<half, access::write> seeds [[texture(2)]],
                      uint2 tile [[threadgroup_position_in_grid]],
                      uint i [[thread_index_in_threadgroup]]) {
    float2 size = float2(a.get_width(),a.get_height());
    float2 inset = min(size*0.5f,float2(108));
    float2 center = clamp((float2(tile)+0.5f)*256.0f,inset,size-inset);
    Search broad = {1.0f / size,center / size,41.0f,1};
    Search fine = {1.0f / size,(center + float2(9,-6)) / size,14.5f,1};
    float3 best = float3(0,0,1);
    for (uint n=i; n<65u*65u+17u*17u; n+=256u) {
        float2 v = float2(n%65u,n/65u)*2.0f-64.0f;
        if (n>=65u*65u) {
            uint k=n-65u*65u;
            v = float2(k%17u,k/17u) - 8.0f;
        }
        float score = cost(a,b,broad,v) + cost(a,b,fine,v) + length(v)*0.0001f;
        if (score < best.z) best = float3(v,score);
    }
    threadgroup float3 values[256];
    values[i] = best;
    threadgroup_barrier(mem_flags::mem_threadgroup);
    // Keep sixteen hypotheses, then refine their local neighborhoods
    // together. This avoids one full-resolution search at every offset.
    for (uint step=128; step>=16; step>>=1) {
        if (i<step && values[i+step].z < values[i].z) values[i] = values[i+step];
        threadgroup_barrier(mem_flags::mem_threadgroup);
    }
    float2 v = clamp(values[i>>4].xy + float2(i&3u,(i>>2)&3u)-1.0f,-64.0f,64.0f);
    threadgroup_barrier(mem_flags::mem_threadgroup);
    values[i] = float3(v, cost(a,b,broad,v) + cost(a,b,fine,v) + length(v)*0.0001f);
    threadgroup_barrier(mem_flags::mem_threadgroup);
    for (uint step=128; step; step>>=1) {
        if (i<step && values[i+step].z < values[i].z) values[i] = values[i+step];
        threadgroup_barrier(mem_flags::mem_threadgroup);
    }
    if (i==0) seeds.write(half4(half3(values[0]),0),tile);
}

kernel void vfgMotion(texture2d<half> a [[texture(0)]],
                      texture2d<half> b [[texture(1)]],
                      texture2d<half, access::read> coarse [[texture(2)]],
                      texture2d<half, access::write> field [[texture(3)]],
                      texture2d<half, access::read> seeds [[texture(4)]],
                      constant uint &mip [[buffer(0)]],
                      uint2 tile [[thread_position_in_grid]]) {
    float scale = float(1u << mip);
    float2 inv = 1.0f / float2(a.get_width(), a.get_height());
    Search grid = {inv, (float2(tile) + 0.5f) * max(8.0f, 4.0f * scale) * inv,
                   max(1.75f, 1.35f * scale), min(3u,mip)};
    float zero = cost(a,b,grid,float2(0));
    if (zero < 0.001f && mip >= 2) {
        field.write(half4(0,0,half(zero),half(zero)),tile);
        return;
    }
    float2 camera = float2(seeds.read(tile / (256u / max(8u,4u<<mip))).xy);
    float global = all(camera == 0.0f) ? zero : cost(a,b,grid,camera);
    // Local costs are nonnegative. Below the camera preference the
    // local search cannot win. Preserve the final still-pixel veto.
    constexpr float preference = 0.004f;
    if (global < preference) {
        bool still = global >= 0.001f && (zero + 0.001f < global || zero == 0);
        field.write(still ? half4(0,0,half(zero),half(zero)) :
                            half4(half2(camera),half(global),half(zero)),tile);
        return;
    }
    float2 seed = 0;
    if (mip < 4) {
        uint2 parent = mip == 0 ? tile : tile / 2;
        seed = float2(coarse.read(parent).xy);
    }
    float2 best = seed;
    float score = all(seed == camera) ? global :
                  all(seed == 0.0f) ? zero : cost(a,b,grid,seed);
    float match = score;
    // An adjacent sample cannot beat even the smallest distance penalty.
    float penalty = mip == 4 ? 0.000025f : 0.001f;
    int radius = score <= penalty ? 0 : (mip == 4 ? 4 : 1);
    for (int y = -radius; y <= radius; ++y) {
        for (int x = -radius; x <= radius; ++x) {
            if (!(x || y)) continue;
            float2 d = float2(x,y);
            float2 v = seed + d * max(0.5f, scale * 0.5f);
            float error = cost(a,b,grid,v);
            float value = error + penalty * dot(d,d);
            if (value < score) {
                best = v;
                score = value;
                match = error;
            }
        }
    }
    if (global < score + preference) {
        best = camera;
        score = global;
        match = global;
    }
    if (zero + 0.001f < score || zero == 0) {
        best = 0;
        match = zero;
    }
    // Store both residuals so the compositor can reject a bad warp.
    field.write(half4(half2(best),half(match),half(zero)),tile);
}

// Reject large discontinuities entirely on the GPU. One workgroup samples
// residuals across the image. No frame, optical flow or readback leaves Metal.
kernel void vfgContinuity(texture2d<half, access::read> field [[texture(0)]],
                          device uint &cut [[buffer(0)]],
                          uint i [[thread_index_in_threadgroup]]) {
    threadgroup float sums[256];
    float2 p = (float2(i & 15, i >> 4) + 0.5f) / 16.0f;
    sums[i] = float(field.read(uint2(p * float2(field.get_width(),field.get_height()))).z);
    threadgroup_barrier(mem_flags::mem_threadgroup);
    for (uint width = 128; width; width >>= 1) {
        if (i < width) sums[i] += sums[i+width];
        threadgroup_barrier(mem_flags::mem_threadgroup);
    }
    if (i == 0) cut = sums[0] > 256.0f * 0.115f;
}

vertex float4 vfgTriangle(uint id [[vertex_id]]) {
    return float4(id == 1 ? 3 : -1, id == 2 ? 3 : -1, 0, 1);
}

fragment half4 vfgMidpoint(float4 pos [[position]],
                           texture2d<half> a [[texture(0)]],
                           texture2d<half> b [[texture(1)]],
                           texture2d<half> field [[texture(2)]],
                           device const uint &cut [[buffer(0)]]) {
    uint2 pixel = uint2(pos.xy);
    half4 x = a.read(pixel);
    if (cut) return x;
    half4 y = b.read(pixel);
    if (all(abs(x.rgb - y.rgb) <= 0.003h)) return x;
    float2 uv = pos.xy / (8.0f * float2(field.get_width(),field.get_height()));
    half4 vector = field.sample(bilinear,uv,level(0));
    half4 center = field.read(pixel/8);
    // Do not average two unrelated velocities at a silhouette.
    if (distance(center.xy,vector.xy) > 2.25h) vector = center;
    if (vector.z > 0.105h) return x;
    float2 inv = 1.0f / float2(a.get_width(),a.get_height());
    float2 delta = float2(vector.xy);
    half4 left = a.sample(bilinear,(pos.xy - delta) * inv,level(0));
    half4 right = b.sample(bilinear,(pos.xy + delta) * inv,level(0));
    half warped = difference(left.rgb,right.rgb);
    half original = difference(x.rgb,y.rgb);
    if (warped > 0.13h || warped > original + 0.025h) return x;
    return half4((left.rgb+right.rgb) * 0.5h, x.a);
}
