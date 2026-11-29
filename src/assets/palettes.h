#pragma once
// NULLGARDEN - 16-Color Semantic RGB565 Palettes (PROGMEM)
// Universal index layout across all 4-bit pixel art assets:
//   0  : Transparent
//   1  : Outline / Deep Shadow (warm umber in Era 0/1, slate in Era 2/3)
//   2  : Deep Ground / Bark / Deep Water
//   3  : Mid Ground / Soil / Water Mid
//   4  : Light Ground / Sunlit Turf / Shallow Water
//   5  : Ground Highlight / Specular Tip / Foam / Sand Crest
//   6  : Dark Stone / Wall Shadow / Roof Shadow
//   7  : Mid Stone / Terracotta / Timber
//   8  : Light Stone / Plaster / Highlighted Wood
//   9  : Organic Accent Dark (foliage / moss / creature shade)
//   10 : Organic Accent Mid (leaf / berry / creature body)
//   11 : Organic Accent Bright (blossom / specular highlight / eye sclera)
//   12 : Secondary Tech / Mineral / Water Trim
//   13 : EMISSIVE 1 - Lantern Gold / Amber Glow (luminous in Eclipse)
//   14 : EMISSIVE 2 - Arcane Cyan / Bio-Spore Teal (luminous in Eclipse)
//   15 : EMISSIVE 3 - Signal Magenta / High-Awareness Spark (luminous in Eclipse)

#include <stdint.h>
#include <pgmspace.h>
#include "world_types.h"
#include "sim_api.h"

namespace ng_assets {

constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
    return static_cast<uint16_t>(((static_cast<uint16_t>(r) & 0xF8U) << 8) |
                                 ((static_cast<uint16_t>(g) & 0xFCU) << 3) |
                                 (static_cast<uint16_t>(b) >> 3));
}

// Compile-time 4-bit pixel art packing helpers (2 pixels per byte, high nibble = left px)
constexpr uint8_t hexNib(char c) {
    return (c >= '0' && c <= '9') ? static_cast<uint8_t>(c - '0') :
           (c >= 'A' && c <= 'F') ? static_cast<uint8_t>(c - 'A' + 10) :
           (c >= 'a' && c <= 'f') ? static_cast<uint8_t>(c - 'a' + 10) : 0U;
}

constexpr uint8_t pack2(uint8_t hi, uint8_t lo) {
    return static_cast<uint8_t>(((hi & 0x0FU) << 4) | (lo & 0x0FU));
}

} // namespace ng_assets

#ifndef NG_PIX2
#define NG_PIX2(s, i) ng_assets::pack2(ng_assets::hexNib((s)[(i)]), ng_assets::hexNib((s)[(i) + 1]))
#define NG_ROW8(s)    NG_PIX2(s, 0), NG_PIX2(s, 2), NG_PIX2(s, 4), NG_PIX2(s, 6)
#define NG_ROW12(s)   NG_PIX2(s, 0), NG_PIX2(s, 2), NG_PIX2(s, 4), NG_PIX2(s, 6), NG_PIX2(s, 8), NG_PIX2(s, 10)
#define NG_ROW16(s)   NG_PIX2(s, 0), NG_PIX2(s, 2), NG_PIX2(s, 4), NG_PIX2(s, 6), \
                      NG_PIX2(s, 8), NG_PIX2(s, 10), NG_PIX2(s, 12), NG_PIX2(s, 14)
#endif

namespace ng_assets {

// 5 Biomes x 3 Era Variants: [biome][era_bucket][16]
// era_bucket: 0 = Era 0/1 Garden Warmth, 1 = Era 2 Settlement, 2 = Era 3 Null / High-Awareness
static const uint16_t BIOME_PALETTES[BIOME_COUNT][3][16] PROGMEM = {
    // =========================================================================
    // 0: BIOME_MEADOW
    // =========================================================================
    {
        // Era 0/1 - Garden Warmth (sunlit meadow, warm umber outlines)
        {
            rgb565(0, 0, 0),       // 0: transparent
            rgb565(44, 30, 24),    // 1: warm dark umber outline
            rgb565(58, 86, 50),    // 2: deep moss turf
            rgb565(88, 132, 68),   // 3: meadow green
            rgb565(132, 180, 88),  // 4: sunlit grass
            rgb565(214, 232, 134), // 5: golden dew tip
            rgb565(94, 75, 59),    // 6: warm dark stone / bark
            rgb565(142, 114, 88),  // 7: cobblestone / timber
            rgb565(198, 174, 142), // 8: sunlit limestone / plaster
            rgb565(138, 56, 48),   // 9: berry shadow / deep coral
            rgb565(214, 104, 78),  // 10: ripe berry / terracotta blossom
            rgb565(250, 236, 206), // 11: warm cream highlight
            rgb565(68, 124, 148),  // 12: pond teal / slate blue
            rgb565(255, 208, 76),  // 13: EMISSIVE warm lantern gold
            rgb565(92, 244, 232),  // 14: EMISSIVE quartz / dew cyan
            rgb565(255, 112, 204)  // 15: EMISSIVE signal magenta
        },
        // Era 2 - Settlement (terracotta, weathered masonry, lantern amber)
        {
            rgb565(0, 0, 0),
            rgb565(42, 28, 26),
            rgb565(68, 84, 56),
            rgb565(104, 126, 76),
            rgb565(148, 166, 98),
            rgb565(218, 212, 148),
            rgb565(96, 68, 56),
            rgb565(168, 102, 72),  // terracotta brick
            rgb565(216, 178, 136), // weathered plaster
            rgb565(126, 62, 42),
            rgb565(196, 118, 64),  // warm ochre roof
            rgb565(248, 230, 194),
            rgb565(74, 112, 128),
            rgb565(255, 186, 54),  // lantern amber
            rgb565(84, 238, 224),
            rgb565(248, 106, 192)
        },
        // Era 3 - Null / High-Awareness (brutalist slate, cyan/ochre emissives)
        {
            rgb565(0, 0, 0),
            rgb565(18, 20, 28),
            rgb565(42, 50, 56),
            rgb565(66, 78, 84),
            rgb565(96, 112, 116),
            rgb565(152, 172, 174),
            rgb565(52, 56, 68),
            rgb565(92, 98, 114),
            rgb565(158, 166, 182),
            rgb565(86, 62, 56),
            rgb565(156, 114, 72),
            rgb565(234, 240, 248),
            rgb565(56, 98, 124),
            rgb565(255, 184, 44),  // sharp ochre emissive
            rgb565(48, 248, 255),  // electric cyan emissive
            rgb565(244, 96, 255)   // hyperstition violet
        }
    },

    // =========================================================================
    // 1: BIOME_CIRCUIT
    // =========================================================================
    {
        // Era 0/1 - Ancient Silicon Garden (patina teal, oxidized copper)
        {
            rgb565(0, 0, 0),
            rgb565(28, 30, 38),
            rgb565(34, 60, 68),
            rgb565(52, 92, 100),
            rgb565(82, 134, 134),
            rgb565(150, 196, 188),
            rgb565(58, 66, 78),
            rgb565(98, 110, 124),
            rgb565(162, 174, 188),
            rgb565(140, 72, 44),   // oxidized copper dark
            rgb565(204, 116, 56),  // warm copper mid
            rgb565(244, 232, 206), // solder cream
            rgb565(62, 108, 152),  // bus trace blue
            rgb565(255, 178, 42),  // amber LED
            rgb565(48, 246, 224),  // trace cyan
            rgb565(232, 96, 255)   // signal violet
        },
        // Era 2 - Settlement (forge bronze, riveted iron, lantern amber)
        {
            rgb565(0, 0, 0),
            rgb565(26, 24, 32),
            rgb565(44, 58, 66),
            rgb565(68, 88, 96),
            rgb565(104, 126, 128),
            rgb565(172, 188, 180),
            rgb565(68, 64, 72),
            rgb565(126, 104, 92),  // riveted bronze
            rgb565(186, 168, 150),
            rgb565(146, 74, 42),
            rgb565(216, 128, 62),
            rgb565(248, 232, 202),
            rgb565(68, 104, 138),
            rgb565(255, 192, 48),
            rgb565(56, 242, 232),
            rgb565(244, 98, 236)
        },
        // Era 3 - Null / High-Awareness (obsidian slate, stark silicon)
        {
            rgb565(0, 0, 0),
            rgb565(14, 16, 24),
            rgb565(30, 38, 48),
            rgb565(52, 64, 78),
            rgb565(82, 98, 114),
            rgb565(140, 162, 178),
            rgb565(44, 48, 62),
            rgb565(84, 92, 110),
            rgb565(148, 160, 178),
            rgb565(104, 68, 46),
            rgb565(172, 120, 62),
            rgb565(234, 246, 255),
            rgb565(50, 96, 140),
            rgb565(255, 174, 26),
            rgb565(32, 255, 255),
            rgb565(255, 68, 240)
        }
    },

    // =========================================================================
    // 2: BIOME_CRYSTAL
    // =========================================================================
    {
        // Era 0/1 - Resonant Quartz Garden (warm plum-umber, amethyst & alabaster)
        {
            rgb565(0, 0, 0),
            rgb565(40, 28, 52),
            rgb565(64, 50, 88),
            rgb565(100, 84, 132),
            rgb565(146, 128, 182),
            rgb565(208, 196, 234),
            rgb565(72, 68, 96),
            rgb565(122, 118, 154),
            rgb565(196, 194, 220),
            rgb565(122, 58, 116),
            rgb565(194, 106, 166),
            rgb565(252, 242, 255),
            rgb565(88, 134, 186),
            rgb565(255, 224, 98),  // solar prism gold
            rgb565(88, 246, 255),  // crystal cyan
            rgb565(255, 122, 242)  // prism magenta
        },
        // Era 2 - Settlement (carved alabaster temples, gilded trim)
        {
            rgb565(0, 0, 0),
            rgb565(38, 28, 48),
            rgb565(68, 56, 86),
            rgb565(104, 92, 126),
            rgb565(150, 138, 170),
            rgb565(218, 210, 228),
            rgb565(86, 76, 98),
            rgb565(156, 138, 146),
            rgb565(222, 212, 214),
            rgb565(146, 86, 82),
            rgb565(212, 148, 98),  // gilded bronze
            rgb565(254, 246, 232),
            rgb565(86, 128, 168),
            rgb565(255, 204, 72),
            rgb565(86, 244, 252),
            rgb565(252, 116, 232)
        },
        // Era 3 - Null / High-Awareness (monochrome indigo-slate, blinding prism)
        {
            rgb565(0, 0, 0),
            rgb565(18, 16, 30),
            rgb565(42, 42, 64),
            rgb565(68, 70, 96),
            rgb565(104, 108, 138),
            rgb565(168, 174, 204),
            rgb565(50, 52, 72),
            rgb565(94, 98, 124),
            rgb565(166, 172, 198),
            rgb565(94, 64, 92),
            rgb565(154, 116, 136),
            rgb565(242, 244, 255),
            rgb565(64, 108, 152),
            rgb565(255, 196, 60),
            rgb565(64, 255, 255),
            rgb565(255, 96, 255)
        }
    },

    // =========================================================================
    // 3: BIOME_ARID
    // =========================================================================
    {
        // Era 0/1 - Sunlit Canyon Warmth (roasted umber, ochre dunes, oasis teal)
        {
            rgb565(0, 0, 0),
            rgb565(52, 30, 22),
            rgb565(112, 64, 40),
            rgb565(178, 110, 62),
            rgb565(222, 160, 96),
            rgb565(246, 214, 158),
            rgb565(78, 60, 54),
            rgb565(140, 104, 84),
            rgb565(204, 168, 142),
            rgb565(74, 110, 76),   // agave sage
            rgb565(218, 96, 68),   // cactus bloom
            rgb565(254, 240, 212), // warm bone ivory
            rgb565(64, 140, 142),  // desert oasis teal
            rgb565(255, 186, 48),  // furnace gold
            rgb565(74, 242, 224),  // mirage cyan
            rgb565(255, 102, 168)  // desert dusk magenta
        },
        // Era 2 - Settlement (adobe terracotta, kiln brick, dusty gold)
        {
            rgb565(0, 0, 0),
            rgb565(48, 28, 22),
            rgb565(104, 62, 42),
            rgb565(162, 102, 66),
            rgb565(204, 148, 98),
            rgb565(238, 204, 154),
            rgb565(88, 60, 50),
            rgb565(166, 94, 64),
            rgb565(218, 174, 136),
            rgb565(84, 106, 72),
            rgb565(208, 108, 62),
            rgb565(250, 234, 202),
            rgb565(66, 126, 132),
            rgb565(255, 194, 52),
            rgb565(78, 238, 226),
            rgb565(248, 104, 178)
        },
        // Era 3 - Null / High-Awareness (ash wastes, charred basalt, blazing ochre)
        {
            rgb565(0, 0, 0),
            rgb565(22, 18, 20),
            rgb565(58, 52, 54),
            rgb565(90, 82, 82),
            rgb565(132, 122, 118),
            rgb565(186, 178, 170),
            rgb565(52, 48, 54),
            rgb565(98, 90, 94),
            rgb565(162, 154, 156),
            rgb565(104, 72, 54),
            rgb565(178, 118, 68),
            rgb565(242, 236, 228),
            rgb565(62, 104, 118),
            rgb565(255, 172, 34),
            rgb565(68, 242, 255),
            rgb565(255, 80, 184)
        }
    },

    // =========================================================================
    // 4: BIOME_FUNGAL
    // =========================================================================
    {
        // Era 0/1 - Bioluminescent Spore Glade (plum umber, damp mycelium, jade)
        {
            rgb565(0, 0, 0),
            rgb565(28, 22, 42),
            rgb565(44, 40, 72),
            rgb565(72, 66, 112),
            rgb565(116, 108, 162),
            rgb565(178, 172, 218),
            rgb565(56, 70, 82),
            rgb565(92, 110, 122),
            rgb565(148, 170, 178),
            rgb565(42, 108, 98),   // deep gill jade
            rgb565(68, 170, 140),  // bright spore mint
            rgb565(218, 252, 236), // misty spore cream
            rgb565(106, 84, 148),  // dusk violet
            rgb565(255, 200, 68),  // amber spore glow
            rgb565(56, 255, 232),  // bio-cyan glow
            rgb565(246, 102, 255)  // mycelial magenta
        },
        // Era 2 - Settlement (lantern caverns, mossy timber, warm amber spores)
        {
            rgb565(0, 0, 0),
            rgb565(28, 22, 38),
            rgb565(50, 44, 72),
            rgb565(80, 72, 108),
            rgb565(120, 114, 152),
            rgb565(184, 178, 206),
            rgb565(70, 68, 76),
            rgb565(126, 106, 94),  // aged wood
            rgb565(182, 168, 154),
            rgb565(48, 112, 96),
            rgb565(92, 166, 130),
            rgb565(234, 246, 226),
            rgb565(98, 86, 134),
            rgb565(255, 194, 58),
            rgb565(58, 248, 228),
            rgb565(244, 106, 240)
        },
        // Era 3 - Null / High-Awareness (void mycelium, bleached bone, hyper-cyan)
        {
            rgb565(0, 0, 0),
            rgb565(14, 14, 24),
            rgb565(34, 34, 52),
            rgb565(56, 58, 82),
            rgb565(88, 94, 122),
            rgb565(152, 160, 186),
            rgb565(46, 52, 62),
            rgb565(86, 96, 110),
            rgb565(156, 168, 180),
            rgb565(46, 86, 86),
            rgb565(82, 142, 134),
            rgb565(234, 248, 248),
            rgb565(78, 74, 112),
            rgb565(255, 184, 46),
            rgb565(40, 255, 248),
            rgb565(255, 76, 230)
        }
    }
};

// LDR Eclipse / Dark Room Twilight-Indigo Palette (indices 13, 14, 15 remain fully luminous!)
static const uint16_t ECLIPSE_PALETTE_BASE[16] PROGMEM = {
    rgb565(0, 0, 0),       // 0: transparent
    rgb565(8, 10, 20),     // 1: deep midnight outline
    rgb565(16, 20, 40),    // 2: deep indigo ground
    rgb565(24, 30, 58),    // 3: twilight ground
    rgb565(34, 44, 80),    // 4: moonlit ridge
    rgb565(54, 68, 112),   // 5: faint moonlight rim
    rgb565(20, 24, 46),    // 6: dark moonlit masonry
    rgb565(34, 40, 72),    // 7: mid twilight stone
    rgb565(58, 66, 106),   // 8: pale moonlight stone
    rgb565(24, 38, 62),    // 9: night foliage dark
    rgb565(38, 56, 88),    // 10: night foliage mid
    rgb565(92, 112, 154),  // 11: pale lunar catchlight
    rgb565(28, 52, 86),    // 12: deep nocturnal water/tech
    rgb565(255, 204, 52),  // 13: EMISSIVE 1 - luminous lantern gold
    rgb565(46, 255, 244),  // 14: EMISSIVE 2 - luminous bio-cyan
    rgb565(255, 86, 238)   // 15: EMISSIVE 3 - luminous occult magenta
};

// 9 Distinct Vibrant Tribe Accent Tints [tribe_color_idx][0=dark, 1=mid, 2=bright]
static const uint16_t TRIBE_TINTS[MAX_TRIBES][3] PROGMEM = {
    { rgb565(156, 58, 50),  rgb565(228, 102, 74),  rgb565(255, 212, 178) }, // 0: Meadow Coral
    { rgb565(38, 72, 138),  rgb565(74, 132, 218),  rgb565(184, 220, 255) }, // 1: Cobalt Azure
    { rgb565(150, 94, 24),  rgb565(228, 162, 48),  rgb565(255, 240, 168) }, // 2: Goldenrod Amber
    { rgb565(38, 110, 66),  rgb565(74, 184, 110),  rgb565(194, 250, 208) }, // 3: Emerald Sage
    { rgb565(106, 50, 140), rgb565(174, 92, 226),  rgb565(238, 200, 255) }, // 4: Orchid Violet
    { rgb565(28, 110, 108), rgb565(58, 196, 186),  rgb565(186, 255, 246) }, // 5: Teal Mint
    { rgb565(140, 34, 66),  rgb565(220, 68, 108),  rgb565(255, 194, 212) }, // 6: Crimson Berry
    { rgb565(138, 68, 36),  rgb565(210, 120, 66),  rgb565(255, 216, 182) }, // 7: Terracotta Ochre
    { rgb565(76, 86, 116),  rgb565(138, 152, 194), rgb565(228, 238, 255) }  // 8: Pearl Indigo
};

// Modern Dark-Slate UI Chrome for Top HUD, Bottom Dock, and Modals
namespace ui_col {
    constexpr uint16_t BG_DARK      = rgb565(13, 17, 23);
    constexpr uint16_t BG_PANEL     = rgb565(22, 27, 34);
    constexpr uint16_t BG_BTN       = rgb565(33, 39, 49);
    constexpr uint16_t BG_BTN_ACT   = rgb565(42, 74, 98);
    constexpr uint16_t BORDER_DIM   = rgb565(48, 56, 68);
    constexpr uint16_t BORDER_HI    = rgb565(112, 132, 158);
    constexpr uint16_t TEXT_MAIN    = rgb565(238, 241, 246);
    constexpr uint16_t TEXT_MUTED   = rgb565(139, 148, 162);
    constexpr uint16_t ACCENT_GOLD  = rgb565(242, 198, 92);
    constexpr uint16_t ACCENT_CYAN  = rgb565(82, 214, 224);
    constexpr uint16_t ACCENT_MAG   = rgb565(204, 134, 238);
    constexpr uint16_t ACCENT_GREEN = rgb565(110, 206, 132);
    constexpr uint16_t ACCENT_CORAL = rgb565(235, 102, 94);
    constexpr uint16_t ACCENT_AMBER = rgb565(242, 164, 72);
    constexpr uint16_t DOT_OFF      = rgb565(52, 58, 68);
}

// Fast RGB565 math utilities
inline uint16_t darken50(uint16_t c) {
    return static_cast<uint16_t>((c >> 1) & 0x7BEFU);
}

inline uint16_t blend50(uint16_t a, uint16_t b) {
    return static_cast<uint16_t>(((a & 0xF7DEU) >> 1) + ((b & 0xF7DEU) >> 1) + (a & b & 0x0821U));
}

inline uint16_t desaturate565(uint16_t c) {
    uint16_t r = (c >> 11) & 0x1FU;
    uint16_t g = (c >> 6) & 0x1FU; // 5-bit green approx
    uint16_t b = c & 0x1FU;
    uint16_t luma = static_cast<uint16_t>((r * 3U + g * 5U + b * 2U) / 10U);
    uint16_t gray = static_cast<uint16_t>((luma << 11) | (luma << 6) | luma);
    return blend50(c, gray);
}

inline uint16_t eclipseTint565(uint16_t c) {
    // Shift arbitrary custom color into cool twilight-indigo shadow
    uint16_t r = ((c >> 11) & 0x1FU) >> 2;
    uint16_t g = ((c >> 5) & 0x3FU) >> 2;
    uint16_t b = ((c & 0x1FU) >> 1) + 4U;
    if (b > 31U) b = 31U;
    return static_cast<uint16_t>((r << 11) | (g << 5) | b);
}

inline uint16_t duskTint565(uint16_t c) {
    // Gentle warm golden-hour tint (25% warm amber)
    return blend50(c, blend50(c, rgb565(228, 146, 78)));
}

inline uint16_t nightTint565(uint16_t c) {
    // Natural calm moonlit twilight tint (softer than full dark-room eclipse)
    uint16_t r = ((c >> 11) & 0x1FU) * 3U / 7U;
    uint16_t g = ((c >> 5) & 0x3FU) * 4U / 8U;
    uint16_t b = ((c & 0x1FU) * 5U / 7U) + 3U;
    if (b > 31U) b = 31U;
    return static_cast<uint16_t>((r << 11) | (g << 5) | b);
}

inline void resolveActivePalette(uint8_t biome, uint8_t era, bool eclipse, uint16_t out_lut[16],
                                 uint8_t day_phase = 100U) {
    if (biome >= BIOME_COUNT) biome = BIOME_MEADOW;
    uint8_t era_bucket = (era <= 1U) ? 0U : ((era == 2U) ? 1U : 2U);

    const bool is_night = (!eclipse && day_phase >= 204U);
    const bool is_dusk  = (!eclipse && !is_night && (day_phase < 40U || day_phase >= 166U));

    if (g_custom_palettes.active[biome]) {
        for (uint8_t i = 0; i < 16; ++i) {
            uint16_t c = g_custom_palettes.colors[biome][i];
            if (i >= 1 && i <= 12) {
                if (eclipse)       out_lut[i] = eclipseTint565(c);
                else if (is_night) out_lut[i] = nightTint565(c);
                else if (is_dusk)  out_lut[i] = duskTint565(c);
                else               out_lut[i] = c;
            } else {
                out_lut[i] = c;
            }
        }
        return;
    }

    if (eclipse) {
        for (uint8_t i = 0; i < 16; ++i) {
            if (i >= 13) {
                out_lut[i] = pgm_read_word(&BIOME_PALETTES[biome][era_bucket][i]);
            } else {
                out_lut[i] = pgm_read_word(&ECLIPSE_PALETTE_BASE[i]);
            }
        }
        return;
    }

    for (uint8_t i = 0; i < 16; ++i) {
        uint16_t c = pgm_read_word(&BIOME_PALETTES[biome][era_bucket][i]);
        if (i >= 1 && i <= 12) {
            if (is_night)     c = nightTint565(c);
            else if (is_dusk) c = duskTint565(c);
        }
        out_lut[i] = c;
    }
}

inline void getTribeTint(uint8_t color_idx, bool eclipse, uint16_t out_tint[3]) {
    uint8_t idx = color_idx % MAX_TRIBES;
    for (uint8_t i = 0; i < 3; ++i) {
        uint16_t c = pgm_read_word(&TRIBE_TINTS[idx][i]);
        out_tint[i] = eclipse ? blend50(c, rgb565(22, 28, 56)) : c;
    }
}

} // namespace ng_assets
