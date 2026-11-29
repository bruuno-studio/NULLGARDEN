#pragma once
// NULLGARDEN - Modular 4-Layer 12x12 Creatures & 8x8 Wild Micro-Fauna (4-Bit PROGMEM)
// Body layers use indices 9 (dark), A (mid), B (highlight) which the renderer remaps
// dynamically per Tribe Accent Tint (plus subtle old-age desaturation).

#include <stdint.h>
#include <pgmspace.h>
#include "palettes.h"

namespace ng_assets {

// ============================================================================
// LAYER 1: Creature Body Silhouettes (5 Sub-Species x 2 Frames, 12x12 = 72 B)
// ============================================================================
static const uint8_t CREATURE_BODY_12X12[5][2][72] PROGMEM = {
    // 0: SUB_MEADOW (round bouncy little sprout-being)
    {
        // Frame 0: standing
        {
            NG_ROW12("............"),
            NG_ROW12("............"),
            NG_ROW12("....1111...."),
            NG_ROW12("..11ABBA11.."),
            NG_ROW12(".1ABAAAA9A1."),
            NG_ROW12(".1AAAAAAAA1."),
            NG_ROW12(".1AAAAAAAA1."),
            NG_ROW12(".19AAAAAA91."),
            NG_ROW12("..19999991.."),
            NG_ROW12("..19111191.."),
            NG_ROW12("..11....11.."),
            NG_ROW12("............")
        },
        // Frame 1: cheerful bounce hop
        {
            NG_ROW12("............"),
            NG_ROW12("....1111...."),
            NG_ROW12("..11ABBA11.."),
            NG_ROW12(".1ABAAAA9A1."),
            NG_ROW12(".1AAAAAAAA1."),
            NG_ROW12(".1AAAAAAAA1."),
            NG_ROW12(".19AAAAAA91."),
            NG_ROW12("..19999991.."),
            NG_ROW12(".1911..1191."),
            NG_ROW12(".11......11."),
            NG_ROW12("............"),
            NG_ROW12("............")
        }
    },
    // 1: SUB_ARID (faceted armored desert carapace)
    {
        // Frame 0: sturdy stance
        {
            NG_ROW12("............"),
            NG_ROW12("............"),
            NG_ROW12("...111111..."),
            NG_ROW12("..18BBBB81.."),
            NG_ROW12(".18BAAAA871."),
            NG_ROW12(".18AAAAAA71."),
            NG_ROW12(".179AAAA961."),
            NG_ROW12(".1799AA9961."),
            NG_ROW12("..16611661.."),
            NG_ROW12(".1611..1161."),
            NG_ROW12(".11......11."),
            NG_ROW12("............")
        },
        // Frame 1: stride
        {
            NG_ROW12("............"),
            NG_ROW12("...111111..."),
            NG_ROW12("..18BBBB81.."),
            NG_ROW12(".18BAAAA871."),
            NG_ROW12(".18AAAAAA71."),
            NG_ROW12(".179AAAA961."),
            NG_ROW12(".1799AA9961."),
            NG_ROW12("..16611661.."),
            NG_ROW12("..161..161.."),
            NG_ROW12("..11....11.."),
            NG_ROW12("............"),
            NG_ROW12("............")
        }
    },
    // 2: SUB_FUNGAL (elongated translucent bioluminescent wisp-spirit)
    {
        // Frame 0: floating sway left
        {
            NG_ROW12("............"),
            NG_ROW12("....1111...."),
            NG_ROW12("...1ABBA1..."),
            NG_ROW12("..1ABAAAE1.."),
            NG_ROW12("..1AAAAAE1.."),
            NG_ROW12("..19AAAA91.."),
            NG_ROW12("..19AAAA91.."),
            NG_ROW12("..1E9AA9E1.."),
            NG_ROW12(".1E191191E1."),
            NG_ROW12(".11.1..1.11."),
            NG_ROW12("............"),
            NG_ROW12("............")
        },
        // Frame 1: floating sway right
        {
            NG_ROW12("....1111...."),
            NG_ROW12("...1ABBA1..."),
            NG_ROW12("..1ABAAAE1.."),
            NG_ROW12("..1AAAAAE1.."),
            NG_ROW12("..19AAAA91.."),
            NG_ROW12("..19AAAA91.."),
            NG_ROW12("..1E9AA9E1.."),
            NG_ROW12("..11911911.."),
            NG_ROW12("...1E11E1..."),
            NG_ROW12("...1....1..."),
            NG_ROW12("............"),
            NG_ROW12("............")
        }
    },
    // 3: SUB_CIRCUIT (geometric beveled chassis with glowing core)
    {
        // Frame 0: planted
        {
            NG_ROW12("............"),
            NG_ROW12("............"),
            NG_ROW12("..11111111.."),
            NG_ROW12(".18BAAAA881."),
            NG_ROW12(".18AAAAAA71."),
            NG_ROW12(".18AAEEAA71."),
            NG_ROW12(".179AEE9961."),
            NG_ROW12(".1799999961."),
            NG_ROW12("..11111111.."),
            NG_ROW12("...171171..."),
            NG_ROW12("..111..111.."),
            NG_ROW12("............")
        },
        // Frame 1: step
        {
            NG_ROW12("............"),
            NG_ROW12("..11111111.."),
            NG_ROW12(".18BAAAA881."),
            NG_ROW12(".18AAAAAA71."),
            NG_ROW12(".18AADDAA71."),
            NG_ROW12(".179ADD9961."),
            NG_ROW12(".1799999961."),
            NG_ROW12("..11111111.."),
            NG_ROW12("..171..171.."),
            NG_ROW12("..11....11.."),
            NG_ROW12("............"),
            NG_ROW12("............")
        }
    },
    // 4: SUB_CRYSTAL (prismatic diamond-faceted levitating entity)
    {
        // Frame 0: low levitate
        {
            NG_ROW12(".....11....."),
            NG_ROW12("....1BB1...."),
            NG_ROW12("...1BAAE1..."),
            NG_ROW12("..1BAAAAE1.."),
            NG_ROW12(".1BAAAAAAE1."),
            NG_ROW12(".19AAAAAA91."),
            NG_ROW12("..19AAAA91.."),
            NG_ROW12("...19AA91..."),
            NG_ROW12("....1EE1...."),
            NG_ROW12(".....11....."),
            NG_ROW12("............"),
            NG_ROW12("............")
        },
        // Frame 1: high levitate with prism shimmer
        {
            NG_ROW12("....1BB1...."),
            NG_ROW12("...1BAAE1..."),
            NG_ROW12("..1BAAAAE1.."),
            NG_ROW12(".1BAAAAAAE1."),
            NG_ROW12(".19AAAAAA91."),
            NG_ROW12("..19AAAA91.."),
            NG_ROW12("...19AA91..."),
            NG_ROW12("....1FF1...."),
            NG_ROW12(".....11....."),
            NG_ROW12("....E..E...."),
            NG_ROW12("............"),
            NG_ROW12("............")
        }
    }
};

// ============================================================================
// LAYER 2: Expressive Eyes (4 expressions, 12x12 = 72 B each)
// 0=Idle/Happy, 1=Blinking, 2=Wide Alert (Fear/Eclipse), 3=Glowing Trance
// ============================================================================
enum EyeExpression : uint8_t {
    EYE_IDLE   = 0,
    EYE_BLINK  = 1,
    EYE_ALERT  = 2,
    EYE_TRANCE = 3
};

static const uint8_t CREATURE_EYES_12X12[4][72] PROGMEM = {
    // 0: Cute expressive eyes with specular highlight
    {
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("....B..B...."),
        NG_ROW12("....1..1...."),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............")
    },
    // 1: Peaceful blink
    {
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("...11..11..."),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............")
    },
    // 2: Wide alert eyes (fear / eclipse)
    {
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("...BB..BB..."),
        NG_ROW12("...B1..B1..."),
        NG_ROW12("...BB..BB..."),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............")
    },
    // 3: Glowing monochrome trance (high awareness / ritual / deja vu)
    {
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("...EE..EE..."),
        NG_ROW12("...FE..EF..."),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............")
    }
};

// ============================================================================
// LAYER 3: Evolution / Politics / Fashion Trait Overlays (7 traits, 12x12 = 72 B)
// ============================================================================
enum TraitOverlayId : uint8_t {
    TRAIT_NONE        = 0,
    TRAIT_FUNGAL_CAP  = 1,
    TRAIT_QUARTZ_CHIP = 2,
    TRAIT_ANTENNA_FIN = 3,
    TRAIT_CREST_PLUME = 4,
    TRAIT_ENVOY_HALO  = 5,
    TRAIT_ALPHA_CROWN = 6,
    TRAIT_BORDER_DOTS = 7
};

static const uint8_t CREATURE_TRAITS_12X12[7][72] PROGMEM = {
    // 0 -> TRAIT_FUNGAL_CAP (spotted mushroom cap)
    {
        NG_ROW12("...111111..."),
        NG_ROW12("..1FBFBBF1.."),
        NG_ROW12(".1FFFFFFFF1."),
        NG_ROW12("..11111111.."),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............")
    },
    // 1 -> TRAIT_QUARTZ_CHIP (gleaming brow quartz crystal)
    {
        NG_ROW12(".....11....."),
        NG_ROW12("....1BE1...."),
        NG_ROW12("....1EC1...."),
        NG_ROW12(".....11....."),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............")
    },
    // 2 -> TRAIT_ANTENNA_FIN (twin glowing circuit antennae)
    {
        NG_ROW12("..E......E.."),
        NG_ROW12("...1....1..."),
        NG_ROW12("....1..1...."),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............")
    },
    // 3 -> TRAIT_CREST_PLUME (faceted glowing crest plume)
    {
        NG_ROW12("....1E1....."),
        NG_ROW12("...1BE11...."),
        NG_ROW12("....11E1...."),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............")
    },
    // 4 -> TRAIT_ENVOY_HALO (floating golden-cyan Envoy halo)
    {
        NG_ROW12("...DEEEED..."),
        NG_ROW12("..D......D.."),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............")
    },
    // 5 -> TRAIT_ALPHA_CROWN (3-pointed golden Alpha crown)
    {
        NG_ROW12("..1.1111.1.."),
        NG_ROW12("..1D1DD1D1.."),
        NG_ROW12("..1DDDDDD1.."),
        NG_ROW12("..11111111.."),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............")
    },
    // 6 -> TRAIT_BORDER_DOTS (orbiting luminous fashion motes)
    {
        NG_ROW12(".E........E."),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("D..........D"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12(".E........E."),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............")
    }
};

// ============================================================================
// LAYER 4: Role / Action / Carry Overlays (7 overlays, 12x12 = 72 B each)
// ============================================================================
enum ActionOverlayId : uint8_t {
    ACT_OVL_NONE       = 0,
    ACT_OVL_CARRY_ORG  = 1,
    ACT_OVL_CARRY_CRYS = 2,
    ACT_OVL_CARRY_CIRC = 3,
    ACT_OVL_CARRY_COMP = 4,
    ACT_OVL_CARRY_TRIB = 5,
    ACT_OVL_BUILDER    = 6,
    ACT_OVL_SENTINEL   = 7
};

static const uint8_t CREATURE_ACTION_12X12[7][72] PROGMEM = {
    // 0 -> CARRY_ORG (berry/spore bundle)
    {
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("........111."),
        NG_ROW12(".......14B41"),
        NG_ROW12(".......14A41"),
        NG_ROW12("........111."),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............")
    },
    // 1 -> CARRY_CRYS (glowing quartz shard)
    {
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12(".........1.."),
        NG_ROW12("........1B1."),
        NG_ROW12(".......1BEE1"),
        NG_ROW12("........1C1."),
        NG_ROW12(".........1.."),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............")
    },
    // 2 -> CARRY_CIRC (silicon/copper plate)
    {
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12(".......1111."),
        NG_ROW12(".......18D1."),
        NG_ROW12(".......1761."),
        NG_ROW12(".......1111."),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............")
    },
    // 3 -> CARRY_COMP (glowing alchemy vial)
    {
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("........11.."),
        NG_ROW12(".......1FB1."),
        NG_ROW12(".......1FE1."),
        NG_ROW12(".......1FF1."),
        NG_ROW12("........11.."),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............")
    },
    // 4 -> CARRY_TRIB (golden tribute chest)
    {
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12(".......1111."),
        NG_ROW12(".......1DD1."),
        NG_ROW12(".......1DB1."),
        NG_ROW12(".......1111."),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............")
    },
    // 5 -> BUILDER / TINKERER wrench tool
    {
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12(".........11."),
        NG_ROW12("........181."),
        NG_ROW12("........1871"),
        NG_ROW12(".........171"),
        NG_ROW12("..........11"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............")
    },
    // 6 -> SENTINEL beveled shield bar
    {
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("........111."),
        NG_ROW12("........1B81"),
        NG_ROW12("........1E71"),
        NG_ROW12("........1E71"),
        NG_ROW12("........1861"),
        NG_ROW12(".........11."),
        NG_ROW12("............"),
        NG_ROW12("............"),
        NG_ROW12("............")
    }
};

// ============================================================================
// Wild Micro-Fauna: 5 Species x 2 Frames, 8x8 = 32 bytes each (4-bit PROGMEM)
// Order matches FaunaSpecies:
//   0=SPORE_MITE, 1=STATIC_WISP, 2=CRYSTAL_BEETLE, 3=SAND_SCAVENGER, 4=SHADOW_SLUG
// ============================================================================
static const uint8_t FAUNA_SPRITES_8X8[5][2][32] PROGMEM = {
    // 0: FAUNA_SPORE_MITE (fuzzy meadow spore-bug)
    {
        {
            NG_ROW8(".D....D."),
            NG_ROW8("..1111.."),
            NG_ROW8(".15AA41."),
            NG_ROW8("141AA141"),
            NG_ROW8("14444441"),
            NG_ROW8(".111111."),
            NG_ROW8(".1.11.1."),
            NG_ROW8("........")
        },
        {
            NG_ROW8("..D..D.."),
            NG_ROW8("..1111.."),
            NG_ROW8(".15AA41."),
            NG_ROW8("141AA141"),
            NG_ROW8("14444441"),
            NG_ROW8(".111111."),
            NG_ROW8("1..11..1"),
            NG_ROW8("........")
        }
    },
    // 1: FAUNA_STATIC_WISP (crackling cyan/magenta spark spirit)
    {
        {
            NG_ROW8("...E...."),
            NG_ROW8("..EBE..."),
            NG_ROW8(".EBFBE.."),
            NG_ROW8("..EBE..."),
            NG_ROW8("...E..E."),
            NG_ROW8(".E......"),
            NG_ROW8("....F..."),
            NG_ROW8("........")
        },
        {
            NG_ROW8("....F..."),
            NG_ROW8("..FBF..."),
            NG_ROW8(".FBEBF.."),
            NG_ROW8("..FBF..."),
            NG_ROW8(".E..F..."),
            NG_ROW8("......E."),
            NG_ROW8("..E....."),
            NG_ROW8("........")
        }
    },
    // 2: FAUNA_CRYSTAL_BEETLE (jewelled faceted scarab)
    {
        {
            NG_ROW8("..1..1.."),
            NG_ROW8(".11BE11."),
            NG_ROW8("1BEECE81"),
            NG_ROW8("1ECE8C61"),
            NG_ROW8(".1C8861."),
            NG_ROW8(".111111."),
            NG_ROW8("1..11..1"),
            NG_ROW8("........")
        },
        {
            NG_ROW8(".1....1."),
            NG_ROW8(".11BB11."),
            NG_ROW8("1BBECE81"),
            NG_ROW8("1ECE8C61"),
            NG_ROW8(".1C8861."),
            NG_ROW8(".111111."),
            NG_ROW8(".1.11.1."),
            NG_ROW8("........")
        }
    },
    // 3: FAUNA_SAND_SCAVENGER (swift ochre desert skitterer)
    {
        {
            NG_ROW8("........"),
            NG_ROW8("..1111.."),
            NG_ROW8(".154431."),
            NG_ROW8("14144131"),
            NG_ROW8("13333321"),
            NG_ROW8(".111111."),
            NG_ROW8("1.1..1.1"),
            NG_ROW8("........")
        },
        {
            NG_ROW8("........"),
            NG_ROW8("..1111.."),
            NG_ROW8(".154431."),
            NG_ROW8("14144131"),
            NG_ROW8("13333321"),
            NG_ROW8(".111111."),
            NG_ROW8(".11..11."),
            NG_ROW8("........")
        }
    },
    // 4: FAUNA_SHADOW_SLUG (velvet twilight slug with glowing bio-cyan eye stalks)
    {
        {
            NG_ROW8(".E..E..."),
            NG_ROW8(".1..1..."),
            NG_ROW8(".1111..."),
            NG_ROW8("1266211."),
            NG_ROW8("12699621"),
            NG_ROW8("11222221"),
            NG_ROW8(".111111."),
            NG_ROW8("........")
        },
        {
            NG_ROW8("..E..E.."),
            NG_ROW8("..1..1.."),
            NG_ROW8(".1111..."),
            NG_ROW8("1266211."),
            NG_ROW8("12699621"),
            NG_ROW8("11222221"),
            NG_ROW8(".111111."),
            NG_ROW8("........")
        }
    }
};

} // namespace ng_assets
