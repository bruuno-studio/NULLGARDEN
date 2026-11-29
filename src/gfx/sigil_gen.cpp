// NULLGARDEN - Deterministic Procedural Cyber-Occult Sigil Engine
// Pure uint32_t integer & bitwise arithmetic (ZERO floating point).
// Strictly bit-identical to the contract in include/sim_api.h and data/index.html.

#include <stdint.h>
#include <string.h>
#include "sim_api.h"

namespace {

inline uint32_t xorshift32(uint32_t s) {
    if (s == 0U) s = 0x9E3779B9U;
    s ^= (s << 13);
    s ^= (s >> 17);
    s ^= (s << 5);
    return s;
}

inline int8_t iabs8(int8_t v) {
    return (v < 0) ? static_cast<int8_t>(-v) : v;
}

void plotSym(uint8_t bmp[11], uint8_t x, uint8_t y, uint8_t sym_class) {
    if (x >= 9U || y >= 9U) return;
    switch (sym_class & 0x03U) {
        case 0U: // Vertical mirror
            sigilSetPixel(bmp, x, y, true);
            sigilSetPixel(bmp, static_cast<uint8_t>(8U - x), y, true);
            break;
        case 1U: // 4-way radial (8-fold dihedral)
            sigilSetPixel(bmp, x, y, true);
            sigilSetPixel(bmp, static_cast<uint8_t>(8U - x), y, true);
            sigilSetPixel(bmp, x, static_cast<uint8_t>(8U - y), true);
            sigilSetPixel(bmp, static_cast<uint8_t>(8U - x), static_cast<uint8_t>(8U - y), true);
            sigilSetPixel(bmp, y, x, true);
            sigilSetPixel(bmp, static_cast<uint8_t>(8U - y), x, true);
            sigilSetPixel(bmp, y, static_cast<uint8_t>(8U - x), true);
            sigilSetPixel(bmp, static_cast<uint8_t>(8U - y), static_cast<uint8_t>(8U - x), true);
            break;
        case 2U: // 180-degree rotational chiral
            sigilSetPixel(bmp, x, y, true);
            sigilSetPixel(bmp, static_cast<uint8_t>(8U - x), static_cast<uint8_t>(8U - y), true);
            break;
        default: // 3: Asymmetric broken-circuit
            sigilSetPixel(bmp, x, y, true);
            if (((x + y) & 2U) != 0U) {
                uint8_t nx = static_cast<uint8_t>(x ^ 1U);
                if (nx < 9U) {
                    sigilSetPixel(bmp, nx, y, true);
                }
            }
            break;
    }
}

void drawLineRaw(uint8_t bmp[11], int8_t x0, int8_t y0, int8_t x1, int8_t y1) {
    int8_t dx = iabs8(static_cast<int8_t>(x1 - x0));
    int8_t dy = static_cast<int8_t>(-iabs8(static_cast<int8_t>(y1 - y0)));
    int8_t sx = (x0 < x1) ? 1 : -1;
    int8_t sy = (y0 < y1) ? 1 : -1;
    int8_t err = static_cast<int8_t>(dx + dy);

    for (;;) {
        if (x0 >= 0 && x0 < 9 && y0 >= 0 && y0 < 9) {
            sigilSetPixel(bmp, static_cast<uint8_t>(x0), static_cast<uint8_t>(y0), true);
        }
        if (x0 == x1 && y0 == y1) break;
        int8_t e2 = static_cast<int8_t>(err << 1);
        if (e2 >= dy) {
            err = static_cast<int8_t>(err + dy);
            x0 = static_cast<int8_t>(x0 + sx);
        }
        if (e2 <= dx) {
            err = static_cast<int8_t>(err + dx);
            y0 = static_cast<int8_t>(y0 + sy);
        }
    }
}

void drawLineSym(uint8_t bmp[11], int8_t x0, int8_t y0, int8_t x1, int8_t y1, uint8_t sym_class) {
    int8_t dx = iabs8(static_cast<int8_t>(x1 - x0));
    int8_t dy = static_cast<int8_t>(-iabs8(static_cast<int8_t>(y1 - y0)));
    int8_t sx = (x0 < x1) ? 1 : -1;
    int8_t sy = (y0 < y1) ? 1 : -1;
    int8_t err = static_cast<int8_t>(dx + dy);

    for (;;) {
        if (x0 >= 0 && x0 < 9 && y0 >= 0 && y0 < 9) {
            plotSym(bmp, static_cast<uint8_t>(x0), static_cast<uint8_t>(y0), sym_class);
        }
        if (x0 == x1 && y0 == y1) break;
        int8_t e2 = static_cast<int8_t>(err << 1);
        if (e2 >= dy) {
            err = static_cast<int8_t>(err + dy);
            x0 = static_cast<int8_t>(x0 + sx);
        }
        if (e2 <= dx) {
            err = static_cast<int8_t>(err + dx);
            y0 = static_cast<int8_t>(y0 + sy);
        }
    }
}

void drawAnchorFrame(uint8_t bmp[11], uint8_t anchor_frame) {
    switch (anchor_frame & 0x07U) {
        case 0U: // None
            break;
        case 1U: // Hollow Diamond: |x-4| + |y-4| == 4
            for (uint8_t y = 0; y < 9U; ++y) {
                for (uint8_t x = 0; x < 9U; ++x) {
                    int8_t d = static_cast<int8_t>(iabs8(static_cast<int8_t>(x) - 4) +
                                                   iabs8(static_cast<int8_t>(y) - 4));
                    if (d == 4) sigilSetPixel(bmp, x, y, true);
                }
            }
            break;
        case 2U: // Outer Ring: box x in 1..7, y in 1..7 perimeter without corners
            for (uint8_t i = 2U; i <= 6U; ++i) {
                sigilSetPixel(bmp, i, 1U, true);
                sigilSetPixel(bmp, i, 7U, true);
                sigilSetPixel(bmp, 1U, i, true);
                sigilSetPixel(bmp, 7U, i, true);
            }
            break;
        case 3U: // Vertical Spine: x == 4, y = 0..8
            for (uint8_t y = 0; y < 9U; ++y) {
                sigilSetPixel(bmp, 4U, y, true);
            }
            break;
        case 4U: // Horizontal Horizon: y == 4, x = 0..8
            for (uint8_t x = 0; x < 9U; ++x) {
                sigilSetPixel(bmp, x, 4U, true);
            }
            break;
        case 5U: // Corner Brackets mirrored 4 ways
            sigilSetPixel(bmp, 0U, 0U, true); sigilSetPixel(bmp, 1U, 0U, true); sigilSetPixel(bmp, 0U, 1U, true);
            sigilSetPixel(bmp, 8U, 0U, true); sigilSetPixel(bmp, 7U, 0U, true); sigilSetPixel(bmp, 8U, 1U, true);
            sigilSetPixel(bmp, 0U, 8U, true); sigilSetPixel(bmp, 1U, 8U, true); sigilSetPixel(bmp, 0U, 7U, true);
            sigilSetPixel(bmp, 8U, 8U, true); sigilSetPixel(bmp, 7U, 8U, true); sigilSetPixel(bmp, 8U, 7U, true);
            break;
        case 6U: // Inverted Triangle: y==1 x=1..7, diagonals to (4,7)
            for (uint8_t x = 1U; x <= 7U; ++x) {
                sigilSetPixel(bmp, x, 1U, true);
            }
            drawLineRaw(bmp, 1, 1, 4, 7);
            drawLineRaw(bmp, 7, 1, 4, 7);
            break;
        case 7U: // Crossed Axis: x==4 y=1..7 and y==4 x=1..7
            for (uint8_t i = 1U; i <= 7U; ++i) {
                sigilSetPixel(bmp, 4U, i, true);
                sigilSetPixel(bmp, i, 4U, true);
            }
            break;
    }
}

uint8_t countSigilPixels(const uint8_t bmp[11]) {
    uint8_t count = 0U;
    for (uint8_t y = 0; y < 9U; ++y) {
        for (uint8_t x = 0; x < 9U; ++x) {
            if (sigilGetPixel(bmp, x, y)) ++count;
        }
    }
    return count;
}

} // namespace

void generateSigil(uint32_t seed, uint8_t out_bitmap[11],
                   bool invert_heresy, uint32_t seed_b) {
    memset(out_bitmap, 0, 11U);

    // 1..5: Bit-field extraction (pure uint32_t)
    const uint8_t  sym_class    = static_cast<uint8_t>(seed & 0x03U);
    const uint8_t  anchor_frame = static_cast<uint8_t>((seed >> 2) & 0x07U);
    const uint32_t path_bits    = (seed >> 5) & 0xFFFFU;
    uint32_t       diacritics   = (seed >> 21) & 0x1FU;
    const uint32_t mod_hint     = ((seed >> 26) % 7U) + 3U; // 3..9

    // 7: Anchor frame before Kamea path
    drawAnchorFrame(out_bitmap, anchor_frame);

    // 8: Kamea Path Tracing (4..6 vertices)
    const uint8_t num_verts = static_cast<uint8_t>(4U + (((path_bits >> 14) & 0x03U) % 3U));
    uint32_t s = (seed ^ 0x9E3779B9U) | 1U;
    uint8_t vx[6];
    uint8_t vy[6];

    for (uint8_t i = 0; i < num_verts; ++i) {
        s = xorshift32(s);
        uint8_t px = static_cast<uint8_t>((sym_class == 1U || sym_class == 0U) ? (s % 5U) : (s % 9U));
        uint8_t py = static_cast<uint8_t>((s >> 4) % 9U);
        if (sym_class == 1U && py > 4U) {
            py = static_cast<uint8_t>(8U - py);
        }
        vx[i] = px;
        vy[i] = py;
    }

    for (uint8_t i = 0; i + 1U < num_verts; ++i) {
        drawLineSym(out_bitmap,
                    static_cast<int8_t>(vx[i]), static_cast<int8_t>(vy[i]),
                    static_cast<int8_t>(vx[i + 1U]), static_cast<int8_t>(vy[i + 1U]),
                    sym_class);
    }

    // 9 & 10: Diacritics + Syncretic Fusion with seed_b
    if (seed_b != 0U) {
        diacritics |= ((seed_b >> 21) & 0x1FU);
        // OR sparse anchor accents of seed_b before density clamp
        uint8_t tmp_b[11];
        memset(tmp_b, 0, sizeof(tmp_b));
        drawAnchorFrame(tmp_b, static_cast<uint8_t>((seed_b >> 2) & 0x07U));
        for (uint8_t y = 0; y < 9U; ++y) {
            for (uint8_t x = 0; x < 9U; ++x) {
                if (((x + y) & 1U) == 0U && sigilGetPixel(tmp_b, x, y)) {
                    sigilSetPixel(out_bitmap, x, y, true);
                }
            }
        }
    }

    // Apply 5-bit diacritics
    if ((diacritics & 0x01U) != 0U) {
        // bit 0: hollow center eye
        sigilSetPixel(out_bitmap, 4U, 4U, false);
        sigilSetPixel(out_bitmap, 3U, 4U, true);
        sigilSetPixel(out_bitmap, 5U, 4U, true);
        sigilSetPixel(out_bitmap, 4U, 3U, true);
        sigilSetPixel(out_bitmap, 4U, 5U, true);
    }
    if ((diacritics & 0x02U) != 0U) {
        // bit 1: terminal hooks
        if ((seed & 0x10U) == 0U) {
            sigilSetPixel(out_bitmap, 1U, 1U, true);
            sigilSetPixel(out_bitmap, 7U, 1U, true);
        } else {
            sigilSetPixel(out_bitmap, 1U, 7U, true);
            sigilSetPixel(out_bitmap, 7U, 7U, true);
        }
    }
    if ((diacritics & 0x04U) != 0U) {
        // bit 2: orbital dots around perimeter
        static constexpr uint8_t kOrbitX[8] = { 4, 8, 4, 0, 2, 6, 2, 6 };
        static constexpr uint8_t kOrbitY[8] = { 0, 4, 8, 4, 0, 0, 8, 8 };
        uint8_t orb_count = static_cast<uint8_t>((mod_hint % 4U) + 2U);
        uint8_t orb_off   = static_cast<uint8_t>(seed & 0x03U);
        for (uint8_t i = 0; i < orb_count; ++i) {
            uint8_t idx = static_cast<uint8_t>((i + orb_off) & 0x07U);
            sigilSetPixel(out_bitmap, kOrbitX[idx], kOrbitY[idx], true);
        }
    }
    if ((diacritics & 0x08U) != 0U) {
        // bit 3: crown dots
        sigilSetPixel(out_bitmap, 3U, 0U, true);
        sigilSetPixel(out_bitmap, 5U, 0U, true);
    }
    if ((diacritics & 0x10U) != 0U) {
        // bit 4: base plinth
        sigilSetPixel(out_bitmap, 2U, 8U, true);
        sigilSetPixel(out_bitmap, 4U, 8U, true);
        sigilSetPixel(out_bitmap, 6U, 8U, true);
    }

    // 11: Heretical Inversion
    if (invert_heresy) {
        uint8_t flipped[11];
        memset(flipped, 0, sizeof(flipped));
        for (uint8_t y = 0; y < 9U; ++y) {
            for (uint8_t x = 0; x < 9U; ++x) {
                if (sigilGetPixel(out_bitmap, x, y)) {
                    sigilSetPixel(flipped, x, static_cast<uint8_t>(8U - y), true);
                }
            }
        }
        memcpy(out_bitmap, flipped, 11U);
        sigilSetPixel(out_bitmap, 4U, 4U, false);
        for (uint8_t i = 1U; i <= 7U; ++i) {
            if (i != 4U) {
                sigilSetPixel(out_bitmap, i, i, true);
            }
        }
    }

    // 12: Legibility Constraint (strict 25%..55% fill -> 21 <= count <= 44 out of 81)
    uint8_t count = countSigilPixels(out_bitmap);
    uint16_t guard = 0U;

    while (count < 21U && guard < 512U) {
        ++guard;
        s = xorshift32(s);
        uint8_t px = static_cast<uint8_t>(s % 9U);
        uint8_t py = static_cast<uint8_t>((s >> 4) % 9U);
        if (!sigilGetPixel(out_bitmap, px, py)) {
            sigilSetPixel(out_bitmap, px, py, true);
            ++count;
            uint8_t mx = static_cast<uint8_t>(8U - px);
            if (count < 21U && sym_class != 3U && !sigilGetPixel(out_bitmap, mx, py)) {
                sigilSetPixel(out_bitmap, mx, py, true);
                ++count;
            }
        }
    }
    // Deterministic fallback sweep if needed
    for (uint8_t y = 1U; y < 8U && count < 21U; ++y) {
        for (uint8_t x = 1U; x < 8U && count < 21U; ++x) {
            if (!sigilGetPixel(out_bitmap, x, y)) {
                sigilSetPixel(out_bitmap, x, y, true);
                ++count;
            }
        }
    }

    guard = 0U;
    while (count > 44U && guard < 512U) {
        ++guard;
        s = xorshift32(s);
        uint8_t px = static_cast<uint8_t>(s % 9U);
        uint8_t py = static_cast<uint8_t>((s >> 4) % 9U);
        if (!sigilGetPixel(out_bitmap, px, py)) continue;

        bool outer_or_even = (px == 0U || px == 8U || py == 0U || py == 8U ||
                              (((px & 1U) == 0U) && ((py & 1U) == 0U)));
        if (guard < 256U && !outer_or_even) continue;

        sigilSetPixel(out_bitmap, px, py, false);
        --count;
        uint8_t mx = static_cast<uint8_t>(8U - px);
        if (count > 44U && sym_class != 3U && mx != px && sigilGetPixel(out_bitmap, mx, py)) {
            sigilSetPixel(out_bitmap, mx, py, false);
            --count;
        }
    }
    // Deterministic fallback prune sweep if needed
    for (uint8_t y = 0U; y < 9U && count > 44U; ++y) {
        for (uint8_t x = 0U; x < 9U && count > 44U; ++x) {
            if (sigilGetPixel(out_bitmap, x, y)) {
                sigilSetPixel(out_bitmap, x, y, false);
                --count;
            }
        }
    }
}

void generateGroundSigil15x15(uint32_t seed, uint16_t out_rows[15],
                              bool invert_heresy, uint32_t seed_b) {
    memset(out_rows, 0, sizeof(uint16_t) * 15U);

    uint8_t bmp[11];
    generateSigil(seed, bmp, invert_heresy, seed_b);

    // Embed the canonical 9x9 sigil centered at (3..11, 3..11) for crisp 1:1 clarity
    for (uint8_t y = 0; y < 9U; ++y) {
        for (uint8_t x = 0; x < 9U; ++x) {
            if (sigilGetPixel(bmp, x, y)) {
                out_rows[y + 3U] |= static_cast<uint16_t>(1U << (x + 3U));
            }
        }
    }

    // Ceremonial 15x15 outer arcane circle / frame notches derived from seed
    const uint8_t frame_style = static_cast<uint8_t>((seed >> 2) & 0x03U);
    // Cardinal sanctuary dots
    out_rows[0]  |= (1U << 7);
    out_rows[14] |= (1U << 7);
    out_rows[7]  |= (1U << 0) | (1U << 14);

    if (frame_style == 0U || frame_style == 2U) {
        // Dotted ritual circle perimeter (radius ~7 around center 7,7)
        static constexpr uint8_t kRingX[16] = { 5, 9, 3, 11, 1, 13, 1, 13, 0, 14, 0, 14, 3, 11, 5, 9 };
        static constexpr uint8_t kRingY[16] = { 0, 0, 1, 1,  3, 3, 11, 11, 5, 5,  9, 9, 13, 13, 14, 14 };
        for (uint8_t i = 0; i < 16U; ++i) {
            out_rows[kRingY[i]] |= static_cast<uint16_t>(1U << kRingX[i]);
        }
    } else {
        // Corner sacred brackets + diamond accents
        out_rows[1]  |= (1U << 1) | (1U << 2) | (1U << 12) | (1U << 13);
        out_rows[2]  |= (1U << 1) | (1U << 13);
        out_rows[12] |= (1U << 1) | (1U << 13);
        out_rows[13] |= (1U << 1) | (1U << 2) | (1U << 12) | (1U << 13);
        out_rows[0]  |= (1U << 6) | (1U << 8);
        out_rows[14] |= (1U << 6) | (1U << 8);
    }

    if (invert_heresy) {
        // Broken diagonal heresy cuts on outer ring
        out_rows[1]  |= (1U << 1);
        out_rows[2]  |= (1U << 2);
        out_rows[12] |= (1U << 12);
        out_rows[13] |= (1U << 13);
    }
}
