// PES18-NX (2026-12-20, pes18_resolve_mip_fused, A/B 903): a colour resolve into a scaled destination with one host level,
// fused: each thread reads a 2x2 block of the target once, writes it to level 0 (the copy DrawResolveCopy draws: the texel
// load stored back, the same bits for these formats) and writes level 1 as texture_mip_ps would make it from that level 0
// (the same four loads, summed in the same order, divided by 4). The mip pass no longer reads level 0 again.
//   set 0 : bindless Texture2D table (t0, space0): the target (its sampling slot)
//   set 2 : RWTexture2D u0 = level 0, u1 = level 1 (deko3d image bindings 0 and 1: a level's load / store descriptor,
//           plume::Deko3DSetStorageImageLevel, bound by plume::Deko3DBindComputeImage)
//   push  : ResolveMipPush (b0, space3)
// FORMAT is the destination's image format (rgba8, rgba16f, rgba16): one shader each.

struct ResolveMipPush
{
    uint textureIndex;
    int srcX;      // the target's host texel of level 0's first texel
    int srcY;
    uint dstX;     // level 0's first texel (even)
    uint dstY;
    uint width;    // level 0 texels (even)
    uint height;
    uint pad0;
};

#ifdef __spirv__
[[vk::push_constant]] ConstantBuffer<ResolveMipPush> g_Push;
#else
ConstantBuffer<ResolveMipPush> g_Push : register(b0, space3);
#endif

Texture2D<float4> g_Textures[] : register(t0, space0);
[[vk::image_format(FORMAT)]] RWTexture2D<float4> g_Level0 : register(u0, space2);
[[vk::image_format(FORMAT)]] RWTexture2D<float4> g_Level1 : register(u1, space2);

[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    if (id.x * 2u >= g_Push.width || id.y * 2u >= g_Push.height)
        return;
    Texture2D<float4> source = g_Textures[NonUniformResourceIndex(g_Push.textureIndex)];
    const int2 src = int2(g_Push.srcX, g_Push.srcY) + int2(id.xy) * 2;
    const uint2 dst = uint2(g_Push.dstX, g_Push.dstY) + id.xy * 2u;
    float4 sum = 0.0;
    for (int y = 0; y < 2; ++y)
    {
        for (int x = 0; x < 2; ++x)
        {
            const float4 v = source.Load(int3(src + int2(x, y), 0));
            g_Level0[dst + uint2(x, y)] = v;
            sum += v;
        }
    }
    g_Level1[dst / 2u] = sum / 4.0;
}
