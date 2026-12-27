// CPU decoding of the BC1-BC5 texture formats, for GPUs that cannot sample them (Mali, PowerVR and the stock drivers
// of most phones). The backend then creates the image as RGBA8 / R8 / RG8 and decodes the blocks when they are copied
// from an upload buffer.
#pragma once

#include <cstdint>
#include <cstring>

namespace plume::bc {
    enum class Codec : uint8_t { None, BC1, BC2, BC3, BC4, BC4S, BC5, BC5S };

    inline uint32_t blockBytes(Codec c) {
        return (c == Codec::BC1 || c == Codec::BC4 || c == Codec::BC4S) ? 8u : 16u;
    }

    inline uint32_t texelBytes(Codec c) {
        return (c == Codec::BC4 || c == Codec::BC4S) ? 1u : (c == Codec::BC5 || c == Codec::BC5S) ? 2u : 4u;
    }

    inline uint32_t rgba(uint32_t r, uint32_t g, uint32_t b, uint32_t a) {
        return r | (g << 8) | (b << 16) | (a << 24);
    }

    // 'out' is 16 RGBA8 texels. BC2 and BC3 always use the four-colour palette; their alpha is written afterwards.
    inline void color(const uint8_t *src, uint32_t *out, bool bc1) {
        uint16_t c0, c1;
        uint32_t bits;
        std::memcpy(&c0, src, 2);
        std::memcpy(&c1, src + 2, 2);
        std::memcpy(&bits, src + 4, 4);
        const auto r5 = [](uint32_t c) { const uint32_t v = (c >> 11) & 31; return (v << 3) | (v >> 2); };
        const auto g6 = [](uint32_t c) { const uint32_t v = (c >> 5) & 63; return (v << 2) | (v >> 4); };
        const auto b5 = [](uint32_t c) { const uint32_t v = c & 31; return (v << 3) | (v >> 2); };
        const uint32_t r0 = r5(c0), g0 = g6(c0), b0 = b5(c0), r1 = r5(c1), g1 = g6(c1), b1 = b5(c1);
        uint32_t palette[4];
        palette[0] = rgba(r0, g0, b0, 255);
        palette[1] = rgba(r1, g1, b1, 255);
        if (!bc1 || c0 > c1) {
            palette[2] = rgba((2 * r0 + r1 + 1) / 3, (2 * g0 + g1 + 1) / 3, (2 * b0 + b1 + 1) / 3, 255);
            palette[3] = rgba((r0 + 2 * r1 + 1) / 3, (g0 + 2 * g1 + 1) / 3, (b0 + 2 * b1 + 1) / 3, 255);
        }
        else {
            palette[2] = rgba((r0 + r1) / 2, (g0 + g1) / 2, (b0 + b1) / 2, 255);
            palette[3] = 0;
        }

        for (uint32_t i = 0; i < 16; ++i, bits >>= 2) {
            out[i] = palette[bits & 3];
        }
    }

    // One 8-byte alpha/channel block into 16 values, 'step' bytes apart.
    template <typename T>
    inline void channel(const uint8_t *src, uint8_t *dst, uint32_t step) {
        int32_t e0 = T(src[0]), e1 = T(src[1]);
        if constexpr (T(-1) < T(0)) {
            e0 = e0 < -127 ? -127 : e0;
            e1 = e1 < -127 ? -127 : e1;
        }

        int32_t palette[8] = { e0, e1 };
        if (e0 > e1) {
            for (int32_t i = 1; i < 7; ++i) {
                palette[i + 1] = ((7 - i) * e0 + i * e1) / 7;
            }
        }
        else {
            for (int32_t i = 1; i < 5; ++i) {
                palette[i + 1] = ((5 - i) * e0 + i * e1) / 5;
            }

            palette[6] = T(-1) < T(0) ? -127 : 0;
            palette[7] = T(-1) < T(0) ? 127 : 255;
        }

        uint64_t bits = 0;
        std::memcpy(&bits, src + 2, 6);
        for (uint32_t i = 0; i < 16; ++i, bits >>= 3) {
            dst[i * step] = uint8_t(palette[bits & 7]);
        }
    }

    // 'out' holds 16 texels of texelBytes(c).
    inline void block(Codec c, const uint8_t *src, uint8_t *out) {
        uint32_t texels[16];
        switch (c) {
        case Codec::BC1:
            color(src, texels, true);
            std::memcpy(out, texels, sizeof(texels));
            break;
        case Codec::BC2: {
            color(src + 8, texels, false);
            std::memcpy(out, texels, sizeof(texels));
            uint64_t alpha;
            std::memcpy(&alpha, src, 8);
            for (uint32_t i = 0; i < 16; ++i, alpha >>= 4) {
                out[i * 4 + 3] = uint8_t((alpha & 15) * 17);
            }
            break;
        }
        case Codec::BC3:
            color(src + 8, texels, false);
            std::memcpy(out, texels, sizeof(texels));
            channel<uint8_t>(src, out + 3, 4);
            break;
        case Codec::BC4:
            channel<uint8_t>(src, out, 1);
            break;
        case Codec::BC4S:
            channel<int8_t>(src, out, 1);
            break;
        case Codec::BC5:
            channel<uint8_t>(src, out, 2);
            channel<uint8_t>(src + 8, out + 1, 2);
            break;
        case Codec::BC5S:
            channel<int8_t>(src, out, 2);
            channel<int8_t>(src + 8, out + 1, 2);
            break;
        default:
            break;
        }
    }

    // 'width' x 'height' texels, tightly packed at 'dst'. The rows of blocks are taken to the stack first: upload
    // memory is usually uncached, where small reads are slow.
    inline void image(Codec c, const uint8_t *src, uint32_t srcRowBytes, uint8_t *dst, uint32_t width, uint32_t height) {
        constexpr uint32_t kBatch = 32;
        const uint32_t bb = blockBytes(c), tb = texelBytes(c), blocks = (width + 3) / 4;
        alignas(16) uint8_t cached[kBatch * 16];
        alignas(16) uint8_t texels[64];
        for (uint32_t y = 0; y < height; y += 4, src += srcRowBytes) {
            const uint32_t rows = height - y < 4 ? height - y : 4;
            for (uint32_t bx = 0; bx < blocks; ++bx) {
                const uint32_t slot = bx % kBatch;
                if (slot == 0) {
                    const uint32_t count = blocks - bx < kBatch ? blocks - bx : kBatch;
                    std::memcpy(cached, src + bx * bb, count * bb);
                }

                block(c, cached + slot * bb, texels);
                const uint32_t x = bx * 4, columns = width - x < 4 ? width - x : 4;
                for (uint32_t row = 0; row < rows; ++row) {
                    std::memcpy(dst + (size_t(y + row) * width + x) * tb, texels + row * 4 * tb, columns * tb);
                }
            }
        }
    }
}
