#pragma once
// NULLGARDEN - 4-Bit Pixel-Art UI Icons (12x12 Dock, 8x8 Biome) & 5x7 Font (PROGMEM)
// All icon sprites packed 2 pixels/byte (index 0 = transparent).

#include <stdint.h>
#include <pgmspace.h>
#include "palettes.h"

namespace ng_assets {

// ============================================================================
// Bottom Dock Icons: 12x12 (72 bytes each, 4-bit packed PROGMEM)
// Order matches DockTool: 0=EYE, 1=DROP, 2=SIG, 3=EDIT, 4=MAP, 5=SYS
// ============================================================================
static const uint8_t DOCK_ICONS_12X12[6][72] PROGMEM = {
    // 0: TOOL_EYE (watchful pixel eye with cyan iris and cream specular glint)
    {
        NG_ROW12("............"),
        NG_ROW12("...111111..."),
        NG_ROW12("..18BBBB81.."),
        NG_ROW12(".18B1EE1B81."),
        NG_ROW12("18B1EBB1EB81"),
        NG_ROW12("18B1E11EEB81"),
        NG_ROW12("18B1E11EEB81"),
        NG_ROW12(".18B1EE1B81."),
        NG_ROW12("..188BB881.."),
        NG_ROW12("...111111..."),
        NG_ROW12("....1..1...."),
        NG_ROW12("............")
    },
    // 1: TOOL_DROP (luminous falling berry/seed gift droplet with sparkle motes)
    {
        NG_ROW12(".....11....."),
        NG_ROW12("..D.1DB1...."),
        NG_ROW12("....1BB1..E."),
        NG_ROW12("...1ABBA1..."),
        NG_ROW12("..1AABBA91.."),
        NG_ROW12(".1AAABBA991."),
        NG_ROW12(".1AABDDA991."),
        NG_ROW12(".1AAADDA991."),
        NG_ROW12("..19AAAA91.."),
        NG_ROW12("...199991..."),
        NG_ROW12("....1111...."),
        NG_ROW12("............")
    },
    // 2: TOOL_SIG (radiating beacon spire with concentric cyan/magenta signal arcs)
    {
        NG_ROW12("..E......E.."),
        NG_ROW12(".E..E..E..E."),
        NG_ROW12(".E.E.11.E.E."),
        NG_ROW12(".E..1FF1..E."),
        NG_ROW12("..E.1FE1.E.."),
        NG_ROW12("....1EE1...."),
        NG_ROW12(".....11....."),
        NG_ROW12("....1871...."),
        NG_ROW12("...187761..."),
        NG_ROW12("..18777661.."),
        NG_ROW12(".1111111111."),
        NG_ROW12("............")
    },
    // 3: TOOL_EDIT (masonry wall & glowing chisel/trowel builder icon)
    {
        NG_ROW12(".......111.."),
        NG_ROW12("......1DB81."),
        NG_ROW12(".....1D8871."),
        NG_ROW12("....17771..."),
        NG_ROW12("...1761....."),
        NG_ROW12(".1111111111."),
        NG_ROW12(".1888188881."),
        NG_ROW12(".1777177761."),
        NG_ROW12(".1111111111."),
        NG_ROW12(".1881888181."),
        NG_ROW12(".1761776161."),
        NG_ROW12(".1111111111.")
    },
    // 4: TOOL_MAP (3x3 parchment world grid with active golden sector & bridges)
    {
        NG_ROW12(".1111111111."),
        NG_ROW12(".18B8888871."),
        NG_ROW12(".18418C18A1."),
        NG_ROW12(".1811811811."),
        NG_ROW12(".18888D8871."),
        NG_ROW12(".1871DD18E1."),
        NG_ROW12(".1811DD1811."),
        NG_ROW12(".18888D8871."),
        NG_ROW12(".18A18418C1."),
        NG_ROW12(".1777777661."),
        NG_ROW12(".1111111111."),
        NG_ROW12("............")
    },
    // 5: TOOL_SYS (crisp 8-tooth pixel gear with illuminated core hub)
    {
        NG_ROW12("....1111...."),
        NG_ROW12(".11.1881.11."),
        NG_ROW12("188118711881"),
        NG_ROW12(".1888877881."),
        NG_ROW12("..18111171.."),
        NG_ROW12("11181DE17111"),
        NG_ROW12("18871ED16881"),
        NG_ROW12("..17111161.."),
        NG_ROW12(".1877766671."),
        NG_ROW12("176117611661"),
        NG_ROW12(".11.1661.11."),
        NG_ROW12("....1111....")
    }
};

// ============================================================================
// Top HUD Biome Icons: 8x8 (32 bytes each, 4-bit packed PROGMEM)
// Order matches BiomeType: 0=MEADOW, 1=CIRCUIT, 2=CRYSTAL, 3=ARID, 4=FUNGAL
// ============================================================================
static const uint8_t BIOME_ICONS_8X8[BIOME_COUNT][32] PROGMEM = {
    // 0: MEADOW (sunlit sprout)
    {
        NG_ROW8("..11.11."),
        NG_ROW8(".1541451"),
        NG_ROW8(".1431341"),
        NG_ROW8("..11111."),
        NG_ROW8("...141.."),
        NG_ROW8("...131.."),
        NG_ROW8("..17771."),
        NG_ROW8(".1111111")
    },
    // 1: CIRCUIT (gold-pinned silicon chip)
    {
        NG_ROW8(".D.D.D.."),
        NG_ROW8("1111111."),
        NG_ROW8("168E861D"),
        NG_ROW8("16EDE61."),
        NG_ROW8("168E861D"),
        NG_ROW8("1666661."),
        NG_ROW8("1111111."),
        NG_ROW8(".D.D.D..")
    },
    // 2: CRYSTAL (sparkling diamond prism)
    {
        NG_ROW8("...11..."),
        NG_ROW8("..1BE1.."),
        NG_ROW8(".1BEEE1."),
        NG_ROW8("1BECEEC1"),
        NG_ROW8("1ECEE8C1"),
        NG_ROW8(".1C88C1."),
        NG_ROW8("..1661.."),
        NG_ROW8("...11...")
    },
    // 3: ARID (desert sun over warm dune)
    {
        NG_ROW8("....11.."),
        NG_ROW8("...1DD1."),
        NG_ROW8("...1DD1."),
        NG_ROW8("....11.."),
        NG_ROW8(".111...."),
        NG_ROW8("155411.."),
        NG_ROW8("14433411"),
        NG_ROW8("13322331")
    },
    // 4: FUNGAL (glowing spotted mushroom)
    {
        NG_ROW8("..1111.."),
        NG_ROW8(".1AEFA1."),
        NG_ROW8("1FAEAFA1"),
        NG_ROW8("1AAAAAA1"),
        NG_ROW8(".118811."),
        NG_ROW8("..1871.."),
        NG_ROW8("..1871.."),
        NG_ROW8(".111111.")
    }
};

// ============================================================================
// Tiny 6x6 Neutral Signal Icons (for Thought Bubbles & SIG Picker)
// Packed as 6 rows of uint8_t bitmasks (bits 0..5 = cols 0..5)
// 0=Pulse, 1=Wave, 2=Chime, 3=Star, 4=Spiral, 5=Eye
// ============================================================================
static const uint8_t SIGNAL_ICONS_6X6[NUM_SIGNALS][6] PROGMEM = {
    // 0: Pulse (concentric dot/ring)
    { 0x1E, 0x21, 0x2D, 0x2D, 0x21, 0x1E },
    // 1: Wave (sine ripple)
    { 0x00, 0x0E, 0x11, 0x22, 0x1C, 0x00 },
    // 2: Chime (diamond bell)
    { 0x0C, 0x1E, 0x33, 0x3F, 0x0C, 0x0C },
    // 3: Star (4-point spark)
    { 0x0C, 0x0C, 0x3F, 0x3F, 0x0C, 0x0C },
    // 4: Spiral (vortex)
    { 0x1E, 0x20, 0x2E, 0x2A, 0x22, 0x1C },
    // 5: Eye (observer gaze)
    { 0x00, 0x1E, 0x2D, 0x2D, 0x1E, 0x00 }
};

// ============================================================================
// Crisp 5x7 ASCII Bitmap Font (Characters 32..126, 95 glyphs x 5 columns)
// Column-major: bit 0 = top row (y=0), bit 6 = bottom row (y=6)
// ============================================================================
static const uint8_t FONT_5X7[95][5] PROGMEM = {
    {0x00,0x00,0x00,0x00,0x00}, // ' ' 32
    {0x00,0x00,0x5F,0x00,0x00}, // '!' 33
    {0x00,0x07,0x00,0x07,0x00}, // '"' 34
    {0x14,0x7F,0x14,0x7F,0x14}, // '#' 35
    {0x24,0x2A,0x7F,0x2A,0x12}, // '$' 36
    {0x23,0x13,0x08,0x64,0x62}, // '%' 37
    {0x36,0x49,0x55,0x22,0x50}, // '&' 38
    {0x00,0x05,0x03,0x00,0x00}, // ''' 39
    {0x00,0x1C,0x22,0x41,0x00}, // '(' 40
    {0x00,0x41,0x22,0x1C,0x00}, // ')' 41
    {0x14,0x08,0x3E,0x08,0x14}, // '*' 42
    {0x08,0x08,0x3E,0x08,0x08}, // '+' 43
    {0x00,0x50,0x30,0x00,0x00}, // ',' 44
    {0x08,0x08,0x08,0x08,0x08}, // '-' 45
    {0x00,0x60,0x60,0x00,0x00}, // '.' 46
    {0x20,0x10,0x08,0x04,0x02}, // '/' 47
    {0x3E,0x51,0x49,0x45,0x3E}, // '0' 48
    {0x00,0x42,0x7F,0x40,0x00}, // '1' 49
    {0x42,0x61,0x51,0x49,0x46}, // '2' 50
    {0x21,0x41,0x45,0x4B,0x31}, // '3' 51
    {0x18,0x14,0x12,0x7F,0x10}, // '4' 52
    {0x27,0x45,0x45,0x45,0x39}, // '5' 53
    {0x3C,0x4A,0x49,0x49,0x30}, // '6' 54
    {0x01,0x71,0x09,0x05,0x03}, // '7' 55
    {0x36,0x49,0x49,0x49,0x36}, // '8' 56
    {0x06,0x49,0x49,0x29,0x1E}, // '9' 57
    {0x00,0x36,0x36,0x00,0x00}, // ':' 58
    {0x00,0x56,0x36,0x00,0x00}, // ';' 59
    {0x08,0x14,0x22,0x41,0x00}, // '<' 60
    {0x14,0x14,0x14,0x14,0x14}, // '=' 61
    {0x00,0x41,0x22,0x14,0x08}, // '>' 62
    {0x02,0x01,0x51,0x09,0x06}, // '?' 63
    {0x32,0x49,0x79,0x41,0x3E}, // '@' 64
    {0x7E,0x11,0x11,0x11,0x7E}, // 'A' 65
    {0x7F,0x49,0x49,0x49,0x36}, // 'B' 66
    {0x3E,0x41,0x41,0x41,0x22}, // 'C' 67
    {0x7F,0x41,0x41,0x22,0x1C}, // 'D' 68
    {0x7F,0x49,0x49,0x49,0x41}, // 'E' 69
    {0x7F,0x09,0x09,0x09,0x01}, // 'F' 70
    {0x3E,0x41,0x49,0x49,0x7A}, // 'G' 71
    {0x7F,0x08,0x08,0x08,0x7F}, // 'H' 72
    {0x00,0x41,0x7F,0x41,0x00}, // 'I' 73
    {0x20,0x40,0x41,0x3F,0x01}, // 'J' 74
    {0x7F,0x08,0x14,0x22,0x41}, // 'K' 75
    {0x7F,0x40,0x40,0x40,0x40}, // 'L' 76
    {0x7F,0x02,0x0C,0x02,0x7F}, // 'M' 77
    {0x7F,0x04,0x08,0x10,0x7F}, // 'N' 78
    {0x3E,0x41,0x41,0x41,0x3E}, // 'O' 79
    {0x7F,0x09,0x09,0x09,0x06}, // 'P' 80
    {0x3E,0x41,0x51,0x21,0x5E}, // 'Q' 81
    {0x7F,0x09,0x19,0x29,0x46}, // 'R' 82
    {0x46,0x49,0x49,0x49,0x31}, // 'S' 83
    {0x01,0x01,0x7F,0x01,0x01}, // 'T' 84
    {0x3F,0x40,0x40,0x40,0x3F}, // 'U' 85
    {0x1F,0x20,0x40,0x20,0x1F}, // 'V' 86
    {0x3F,0x40,0x38,0x40,0x3F}, // 'W' 87
    {0x63,0x14,0x08,0x14,0x63}, // 'X' 88
    {0x07,0x08,0x70,0x08,0x07}, // 'Y' 89
    {0x61,0x51,0x49,0x45,0x43}, // 'Z' 90
    {0x00,0x7F,0x41,0x41,0x00}, // '[' 91
    {0x02,0x04,0x08,0x10,0x20}, // '\' 92
    {0x00,0x41,0x41,0x7F,0x00}, // ']' 93
    {0x04,0x02,0x01,0x02,0x04}, // '^' 94
    {0x40,0x40,0x40,0x40,0x40}, // '_' 95
    {0x00,0x01,0x02,0x04,0x00}, // '`' 96
    {0x20,0x54,0x54,0x54,0x78}, // 'a' 97
    {0x7F,0x48,0x44,0x44,0x38}, // 'b' 98
    {0x38,0x44,0x44,0x44,0x20}, // 'c' 99
    {0x38,0x44,0x44,0x48,0x7F}, // 'd' 100
    {0x38,0x54,0x54,0x54,0x18}, // 'e' 101
    {0x08,0x7E,0x09,0x01,0x02}, // 'f' 102
    {0x0C,0x52,0x52,0x52,0x3E}, // 'g' 103
    {0x7F,0x08,0x04,0x04,0x78}, // 'h' 104
    {0x00,0x44,0x7D,0x40,0x00}, // 'i' 105
    {0x20,0x40,0x44,0x3D,0x00}, // 'j' 106
    {0x7F,0x10,0x28,0x44,0x00}, // 'k' 107
    {0x00,0x41,0x7F,0x40,0x00}, // 'l' 108
    {0x7C,0x04,0x18,0x04,0x78}, // 'm' 109
    {0x7C,0x08,0x04,0x04,0x78}, // 'n' 110
    {0x38,0x44,0x44,0x44,0x38}, // 'o' 111
    {0x7C,0x14,0x14,0x14,0x08}, // 'p' 112
    {0x08,0x14,0x14,0x18,0x7C}, // 'q' 113
    {0x7C,0x08,0x04,0x04,0x08}, // 'r' 114
    {0x48,0x54,0x54,0x54,0x20}, // 's' 115
    {0x04,0x3F,0x44,0x40,0x20}, // 't' 116
    {0x3C,0x40,0x40,0x20,0x7C}, // 'u' 117
    {0x1C,0x20,0x40,0x20,0x1C}, // 'v' 118
    {0x3C,0x40,0x30,0x40,0x3C}, // 'w' 119
    {0x44,0x28,0x10,0x28,0x44}, // 'x' 120
    {0x0C,0x50,0x50,0x50,0x3C}, // 'y' 121
    {0x44,0x64,0x54,0x4C,0x44}, // 'z' 122
    {0x00,0x08,0x36,0x41,0x00}, // '{' 123
    {0x00,0x00,0x7F,0x00,0x00}, // '|' 124
    {0x00,0x41,0x36,0x08,0x00}, // '}' 125
    {0x08,0x04,0x08,0x10,0x08}  // '~' 126
};

} // namespace ng_assets
