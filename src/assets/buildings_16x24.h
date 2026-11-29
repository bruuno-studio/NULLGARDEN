#pragma once
// NULLGARDEN - 4-Bit Indexed Pixel-Art Buildings (16x16 & 16x24 Tall, PROGMEM)
// Covers all 16 buildings (BLDG_SPORE_NEST .. BLDG_MOSAIC_TILE) + Ruin overlays.

#include <stdint.h>
#include <pgmspace.h>
#include "palettes.h"

namespace ng_assets {

// ============================================================================
// Standard 16x16 Buildings (128 bytes each, index 0 = transparent)
// ============================================================================

// 1: BLDG_SPORE_NEST - Cozy domed mushroom-cap hut with warm lantern doorway
static const uint8_t BLDG_SPR_SPORE_NEST[128] PROGMEM = {
    NG_ROW16(".....111111....."),
    NG_ROW16("...119AAAB911..."),
    NG_ROW16("..19ABAAAAAB91.."),
    NG_ROW16(".19AA9AAAA9AA91."),
    NG_ROW16("19AAAA99AA9AAA91"),
    NG_ROW16("1999999999999991"),
    NG_ROW16(".11188888888111."),
    NG_ROW16("..188777777881.."),
    NG_ROW16("..187111111781.."),
    NG_ROW16("..1871DDDD1781.."),
    NG_ROW16("..1771DBBD1771.."),
    NG_ROW16("..1771DDDD1771.."),
    NG_ROW16(".14761DDDD16741."),
    NG_ROW16(".13661111116631."),
    NG_ROW16("..111111111111.."),
    NG_ROW16("................")
};

// 3: BLDG_SYMBIONT_PEN - Timber & stone paddock with warm lanterns & feed trough
static const uint8_t BLDG_SPR_SYMBIONT_PEN[128] PROGMEM = {
    NG_ROW16(".1D1........1D1."),
    NG_ROW16(".18111111111181."),
    NG_ROW16(".17887788778871."),
    NG_ROW16(".16111111111161."),
    NG_ROW16(".17145433344171."),
    NG_ROW16(".18144311113181."),
    NG_ROW16(".1713318CC81171."),
    NG_ROW16(".1613317CC71161."),
    NG_ROW16(".17134111113171."),
    NG_ROW16(".18145433443181."),
    NG_ROW16(".171111..111171."),
    NG_ROW16(".188871..178881."),
    NG_ROW16(".177761..167771."),
    NG_ROW16(".166661..166661."),
    NG_ROW16(".111111..111111."),
    NG_ROW16("................")
};

// 4: BLDG_COMMUNAL_BASIN - Carved stone circular fountain with cyan water
static const uint8_t BLDG_SPR_COMMUNAL_BASIN[128] PROGMEM = {
    NG_ROW16("................"),
    NG_ROW16("....11111111...."),
    NG_ROW16("..118888888811.."),
    NG_ROW16(".18871111117881."),
    NG_ROW16(".1871CEEEEC1781."),
    NG_ROW16("1871CEB11BEC1781"),
    NG_ROW16("1871CE1BB1EC1781"),
    NG_ROW16("1771CE1EE1EC1771"),
    NG_ROW16("1761CCEEEECC1671"),
    NG_ROW16("1761CCCCCCCC1671"),
    NG_ROW16(".17611111111671."),
    NG_ROW16(".16777777777761."),
    NG_ROW16("..116666666611.."),
    NG_ROW16("....11111111...."),
    NG_ROW16("................"),
    NG_ROW16("................")
};

// 5: BLDG_MEMORY_CAIRN - Stacked balanced stones with glowing cyan rune bands
static const uint8_t BLDG_SPR_MEMORY_CAIRN[128] PROGMEM = {
    NG_ROW16("......1111......"),
    NG_ROW16(".....18BB81....."),
    NG_ROW16(".....18EE81....."),
    NG_ROW16("......1661......"),
    NG_ROW16("....11111111...."),
    NG_ROW16("...1887EE7881..."),
    NG_ROW16("...1777667771..."),
    NG_ROW16("....11666611...."),
    NG_ROW16("..111888888111.."),
    NG_ROW16(".18877E88E77881."),
    NG_ROW16(".17776E77E67771."),
    NG_ROW16(".14666666666641."),
    NG_ROW16("1436666666666341"),
    NG_ROW16(".11111111111111."),
    NG_ROW16("................"),
    NG_ROW16("................")
};

// 7: BLDG_QUORUM_PLAZA - Sunken stone council amphitheater with glowing center
static const uint8_t BLDG_SPR_QUORUM_PLAZA[128] PROGMEM = {
    NG_ROW16("...1111111111..."),
    NG_ROW16(".11888777788811."),
    NG_ROW16(".18711111111781."),
    NG_ROW16("1871788888871781"),
    NG_ROW16("1871871111781781"),
    NG_ROW16("177181CEED181771"),
    NG_ROW16("176181EBDE181671"),
    NG_ROW16("176181EDBE181671"),
    NG_ROW16("176181DEEC181671"),
    NG_ROW16("1771871111781771"),
    NG_ROW16("1871788888871781"),
    NG_ROW16(".18711111111781."),
    NG_ROW16(".11666666666611."),
    NG_ROW16("...1111111111..."),
    NG_ROW16("................"),
    NG_ROW16("................")
};

// 8: BLDG_ALCHEMY_BENCH - Alchemist table with bubbling glass retorts & burner
static const uint8_t BLDG_SPR_ALCHEMY_BENCH[128] PROGMEM = {
    NG_ROW16("....11....11...."),
    NG_ROW16("...1EB1..1FB1..."),
    NG_ROW16("...1EE1..1FF1..."),
    NG_ROW16("..1EBB1..1FBB1.."),
    NG_ROW16("..111111111111.."),
    NG_ROW16(".18888888888881."),
    NG_ROW16(".17777777777771."),
    NG_ROW16(".11111111111111."),
    NG_ROW16("..17611DD11671.."),
    NG_ROW16("..1761DBBD1671.."),
    NG_ROW16("..176111111671.."),
    NG_ROW16("..176187781671.."),
    NG_ROW16("..166166661661.."),
    NG_ROW16("..1111....1111.."),
    NG_ROW16("................"),
    NG_ROW16("................")
};

// 9: BLDG_LOGIC_TOTEM - Monolithic circuit-stone totem with etched logic gates
static const uint8_t BLDG_SPR_LOGIC_TOTEM[128] PROGMEM = {
    NG_ROW16("...11......11..."),
    NG_ROW16("...1D111111D1..."),
    NG_ROW16("....18888881...."),
    NG_ROW16("....18E11E81...."),
    NG_ROW16("....181EE181...."),
    NG_ROW16("...1778888771..."),
    NG_ROW16("...171D11D171..."),
    NG_ROW16("...1711DD1171..."),
    NG_ROW16("...1678888761..."),
    NG_ROW16("...167E11E761..."),
    NG_ROW16("..18666EE66681.."),
    NG_ROW16("..176666666671.."),
    NG_ROW16(".18766666666781."),
    NG_ROW16(".11111111111111."),
    NG_ROW16("................"),
    NG_ROW16("................")
};

// 11: BLDG_EDGE_OBSERVATORY - Domed brass observatory with bezel telescope
static const uint8_t BLDG_SPR_EDGE_OBSERVATORY[128] PROGMEM = {
    NG_ROW16(".....111111..11."),
    NG_ROW16("...1188BB8811E1."),
    NG_ROW16("..1888888781D81."),
    NG_ROW16(".1887777771D71.."),
    NG_ROW16(".187777761D71..."),
    NG_ROW16(".111111111111..."),
    NG_ROW16(".188888888881..."),
    NG_ROW16(".18771EE17781..."),
    NG_ROW16(".17771EB17771..."),
    NG_ROW16(".177711117771..."),
    NG_ROW16(".176666666671..."),
    NG_ROW16("187661DD166781.."),
    NG_ROW16("176661DD166671.."),
    NG_ROW16("11111111111111.."),
    NG_ROW16("................"),
    NG_ROW16("................")
};

// 14: BLDG_ALCHEMY_CRUCIBLE - Hybrid fungal-crystal cauldron pedestal
static const uint8_t BLDG_SPR_ALCHEMY_CRUCIBLE[128] PROGMEM = {
    NG_ROW16(".....E..F..E...."),
    NG_ROW16("....11111111...."),
    NG_ROW16("..11FEBBEEEF11.."),
    NG_ROW16(".1881FFFFFF1881."),
    NG_ROW16(".17611111111671."),
    NG_ROW16(".16699666699661."),
    NG_ROW16("..169A6EE6A961.."),
    NG_ROW16("..16666EE66661.."),
    NG_ROW16("...1666666661..."),
    NG_ROW16("...1178888711..."),
    NG_ROW16("..18877DD77881.."),
    NG_ROW16("..17766DD66771.."),
    NG_ROW16(".18666666666681."),
    NG_ROW16(".11111111111111."),
    NG_ROW16("................"),
    NG_ROW16("................")
};

// 16: BLDG_MOSAIC_TILE - Ornate flat inlaid quartz & gold ceremonial floor tile
static const uint8_t BLDG_SPR_MOSAIC_TILE[128] PROGMEM = {
    NG_ROW16("1111111111111111"),
    NG_ROW16("1888888D88888881"),
    NG_ROW16("186666EDE6666681"),
    NG_ROW16("186C6E888E6C6681"),
    NG_ROW16("1866E86668E66681"),
    NG_ROW16("186E86DDD68E6681"),
    NG_ROW16("18E86DBBBD68E681"),
    NG_ROW16("1DE86DBBBD68ED81"),
    NG_ROW16("18E86DBBBD68E681"),
    NG_ROW16("186E86DDD68E6681"),
    NG_ROW16("1866E86668E66681"),
    NG_ROW16("186C6E888E6C6681"),
    NG_ROW16("186666EDE6666681"),
    NG_ROW16("1888888D88888881"),
    NG_ROW16("1777777777777771"),
    NG_ROW16("1111111111111111")
};

// ============================================================================
// Tall 16x24 Buildings (192 bytes each, overhangs 8 px into tile above!)
// ============================================================================

// 2: BLDG_VERT_PLANTER - 3-tier vertical hydroponic lush tower with warm lanterns
static const uint8_t BLDG_SPR_VERT_PLANTER[192] PROGMEM = {
    NG_ROW16(".....111111....."),
    NG_ROW16("...1145544411..."),
    NG_ROW16("..1454A44B4431.."),
    NG_ROW16("..134433344321.."),
    NG_ROW16("..118888888811.."),
    NG_ROW16("..1D77777777D1.."),
    NG_ROW16("...1166666611..."),
    NG_ROW16("..114543345411.."),
    NG_ROW16(".14544344344431."),
    NG_ROW16(".13433454334A31."),
    NG_ROW16(".11888888888811."),
    NG_ROW16(".1D7776776777D1."),
    NG_ROW16("..116666666611.."),
    NG_ROW16(".11454344345411."),
    NG_ROW16("1454B4344344A431"),
    NG_ROW16("1343333333333321"),
    NG_ROW16("1188888888888811"),
    NG_ROW16("1877771DD1777781"),
    NG_ROW16("1776661DD1666771"),
    NG_ROW16("1766661DB1666671"),
    NG_ROW16(".16666111166661."),
    NG_ROW16(".14666666666641."),
    NG_ROW16("..111111111111.."),
    NG_ROW16("................")
};

// 6: BLDG_RESONANCE_SPIRE - Tall faceted crystal cathedral spire with glowing apex
static const uint8_t BLDG_SPR_RESONANCE_SPIRE[192] PROGMEM = {
    NG_ROW16(".......11......."),
    NG_ROW16("......1FE1......"),
    NG_ROW16(".....1FBBE1....."),
    NG_ROW16(".....1FEEE1....."),
    NG_ROW16("......1EC1......"),
    NG_ROW16(".......11......."),
    NG_ROW16("......1881......"),
    NG_ROW16(".....18BE81....."),
    NG_ROW16(".....18EC81....."),
    NG_ROW16("....187EE781...."),
    NG_ROW16("....187CC781...."),
    NG_ROW16("...1887EE7881..."),
    NG_ROW16("...1877EE7781..."),
    NG_ROW16("...1776CC6771..."),
    NG_ROW16("..18876EE67881.."),
    NG_ROW16("..18766EE66781.."),
    NG_ROW16("..17766CC66771.."),
    NG_ROW16(".188761EE167881."),
    NG_ROW16(".187661EB166781."),
    NG_ROW16(".176661CC166671."),
    NG_ROW16("1876661111666781"),
    NG_ROW16("1666666666666661"),
    NG_ROW16(".11111111111111."),
    NG_ROW16("................")
};

// 10: BLDG_DATA_OBELISK - Sleek tapered slate obelisk with pulsing cyan/gold glyphs
static const uint8_t BLDG_SPR_DATA_OBELISK[192] PROGMEM = {
    NG_ROW16(".......11......."),
    NG_ROW16("......1BB1......"),
    NG_ROW16(".....18DD81....."),
    NG_ROW16("....188DD861...."),
    NG_ROW16("....18766661...."),
    NG_ROW16("....187EE661...."),
    NG_ROW16("....18766661...."),
    NG_ROW16("....187ED661...."),
    NG_ROW16("...1876666661..."),
    NG_ROW16("...1876EE6661..."),
    NG_ROW16("...1876666661..."),
    NG_ROW16("...1876DD6661..."),
    NG_ROW16("...1876666661..."),
    NG_ROW16("...1876EE6661..."),
    NG_ROW16("..187766666661.."),
    NG_ROW16("..18776EE66661.."),
    NG_ROW16("..187666666661.."),
    NG_ROW16("..17766DD66661.."),
    NG_ROW16(".18876666666681."),
    NG_ROW16(".18777777777761."),
    NG_ROW16("1887666666666661"),
    NG_ROW16("1666666666666661"),
    NG_ROW16(".11111111111111."),
    NG_ROW16("................")
};

// 12: BLDG_BIO_ANTENNA - Necro-tech silicon mast entwined with bioluminescent vines
static const uint8_t BLDG_SPR_BIO_ANTENNA[192] PROGMEM = {
    NG_ROW16("..11..1EE1..11.."),
    NG_ROW16(".1FE1.1BB1.1EF1."),
    NG_ROW16("..111111111111.."),
    NG_ROW16("....188EE881...."),
    NG_ROW16(".....176671....."),
    NG_ROW16("......1871......"),
    NG_ROW16(".....14871......"),
    NG_ROW16("....145871......"),
    NG_ROW16(".....138741....."),
    NG_ROW16(".....187541....."),
    NG_ROW16(".....18731......"),
    NG_ROW16("....148E71......"),
    NG_ROW16("....158E71......"),
    NG_ROW16("....137641......"),
    NG_ROW16("...1876541......"),
    NG_ROW16("...187631......."),
    NG_ROW16("..188766781....."),
    NG_ROW16("..184576781....."),
    NG_ROW16(".187431DD1781..."),
    NG_ROW16(".177661DD1671..."),
    NG_ROW16("187666111166781."),
    NG_ROW16("166666666666661."),
    NG_ROW16(".1111111111111.."),
    NG_ROW16("................")
};

// 13: BLDG_CRYSTAL_ARCHIVE - Grand crystalline vault spire with luminous shelves
static const uint8_t BLDG_SPR_CRYSTAL_ARCHIVE[192] PROGMEM = {
    NG_ROW16("......1111......"),
    NG_ROW16("....118EE811...."),
    NG_ROW16("...188EBBE881..."),
    NG_ROW16("..18878EE87881.."),
    NG_ROW16(".11111111111111."),
    NG_ROW16(".1881ECDDCE1881."),
    NG_ROW16(".1871C1111C1781."),
    NG_ROW16(".1871CEFFEC1781."),
    NG_ROW16(".1871C1111C1781."),
    NG_ROW16(".1871CDCCDC1781."),
    NG_ROW16(".18811111111881."),
    NG_ROW16(".18888888888881."),
    NG_ROW16(".1871CEEEEC1781."),
    NG_ROW16(".1871C1111C1781."),
    NG_ROW16(".1871CDFFDC1781."),
    NG_ROW16(".1871C1111C1781."),
    NG_ROW16(".1871CEBBEC1781."),
    NG_ROW16(".187111EE111781."),
    NG_ROW16("1887661EE1667881"),
    NG_ROW16("1876661EB1666781"),
    NG_ROW16("1766661111666671"),
    NG_ROW16("1666666666666661"),
    NG_ROW16(".11111111111111."),
    NG_ROW16("................")
};

// 15: BLDG_MEMORIAL_STATUE - Heroic sculpted marble creature atop inscribed plinth
static const uint8_t BLDG_SPR_MEMORIAL_STATUE[192] PROGMEM = {
    NG_ROW16("......1DD1......"),
    NG_ROW16(".....1D..D1....."),
    NG_ROW16(".....111111....."),
    NG_ROW16("....18BBBB81...."),
    NG_ROW16("...18B8888B81..."),
    NG_ROW16("...1881881881..."),
    NG_ROW16("...1888888871..."),
    NG_ROW16("....18777771...."),
    NG_ROW16("...1888BB8771..."),
    NG_ROW16("..188788887671.."),
    NG_ROW16("..177688876661.."),
    NG_ROW16("...1167777611..."),
    NG_ROW16("....17777761...."),
    NG_ROW16("....16666661...."),
    NG_ROW16("..111111111111.."),
    NG_ROW16("..188888888881.."),
    NG_ROW16("..18771DD17781.."),
    NG_ROW16("..17761EE16771.."),
    NG_ROW16("..176611116671.."),
    NG_ROW16(".18766666666781."),
    NG_ROW16(".17666666666671."),
    NG_ROW16("1866666666666681"),
    NG_ROW16("1111111111111111"),
    NG_ROW16("................")
};

// ============================================================================
// Cracked Mossy Ruin Overlays (applied on BSTATE_RUIN / BSTATE_DAMAGED)
// ============================================================================
static const uint8_t BLDG_RUIN_OVL_16X16[128] PROGMEM = {
    NG_ROW16("................"),
    NG_ROW16("......11........"),
    NG_ROW16(".......11......."),
    NG_ROW16("...45...1......."),
    NG_ROW16("...34....11....."),
    NG_ROW16("..........1....."),
    NG_ROW16(".....11........."),
    NG_ROW16("....11......45.."),
    NG_ROW16("....1......343.."),
    NG_ROW16("...11......23..."),
    NG_ROW16("........11......"),
    NG_ROW16("..45....1......."),
    NG_ROW16(".343...11..43..."),
    NG_ROW16("..23.......32..."),
    NG_ROW16("................"),
    NG_ROW16("................")
};

static const uint8_t BLDG_RUIN_OVL_16X24[192] PROGMEM = {
    NG_ROW16("................"),
    NG_ROW16("................"),
    NG_ROW16(".......11......."),
    NG_ROW16("........1......."),
    NG_ROW16(".....45........."),
    NG_ROW16(".....34..11....."),
    NG_ROW16("..........1....."),
    NG_ROW16("......11........"),
    NG_ROW16(".....11........."),
    NG_ROW16(".....1.....45..."),
    NG_ROW16("..........343..."),
    NG_ROW16("...45..........."),
    NG_ROW16("...34...11......"),
    NG_ROW16("........1......."),
    NG_ROW16(".......11......."),
    NG_ROW16("....11......45.."),
    NG_ROW16("....1......343.."),
    NG_ROW16("...11......23..."),
    NG_ROW16("........11......"),
    NG_ROW16("..45....1......."),
    NG_ROW16(".343...11..43..."),
    NG_ROW16("..23.......32..."),
    NG_ROW16("................"),
    NG_ROW16("................")
};

inline bool isTallBuilding(uint8_t bldg_id) {
    switch (bldg_id) {
        case BLDG_VERT_PLANTER:
        case BLDG_RESONANCE_SPIRE:
        case BLDG_DATA_OBELISK:
        case BLDG_BIO_ANTENNA:
        case BLDG_CRYSTAL_ARCHIVE:
        case BLDG_MEMORIAL_STATUE:
            return true;
        default:
            return false;
    }
}

inline const uint8_t* getBuildingSprite(uint8_t bldg_id, uint8_t& out_h) {
    out_h = 16U;
    switch (bldg_id) {
        case BLDG_SPORE_NEST:      return BLDG_SPR_SPORE_NEST;
        case BLDG_VERT_PLANTER:    out_h = 24U; return BLDG_SPR_VERT_PLANTER;
        case BLDG_SYMBIONT_PEN:    return BLDG_SPR_SYMBIONT_PEN;
        case BLDG_COMMUNAL_BASIN:  return BLDG_SPR_COMMUNAL_BASIN;
        case BLDG_MEMORY_CAIRN:    return BLDG_SPR_MEMORY_CAIRN;
        case BLDG_RESONANCE_SPIRE: out_h = 24U; return BLDG_SPR_RESONANCE_SPIRE;
        case BLDG_QUORUM_PLAZA:    return BLDG_SPR_QUORUM_PLAZA;
        case BLDG_ALCHEMY_BENCH:   return BLDG_SPR_ALCHEMY_BENCH;
        case BLDG_LOGIC_TOTEM:     return BLDG_SPR_LOGIC_TOTEM;
        case BLDG_DATA_OBELISK:    out_h = 24U; return BLDG_SPR_DATA_OBELISK;
        case BLDG_EDGE_OBSERVATORY:return BLDG_SPR_EDGE_OBSERVATORY;
        case BLDG_BIO_ANTENNA:     out_h = 24U; return BLDG_SPR_BIO_ANTENNA;
        case BLDG_CRYSTAL_ARCHIVE: out_h = 24U; return BLDG_SPR_CRYSTAL_ARCHIVE;
        case BLDG_ALCHEMY_CRUCIBLE:return BLDG_SPR_ALCHEMY_CRUCIBLE;
        case BLDG_MEMORIAL_STATUE: out_h = 24U; return BLDG_SPR_MEMORIAL_STATUE;
        case BLDG_MOSAIC_TILE:     return BLDG_SPR_MOSAIC_TILE;
        default:                   return nullptr;
    }
}

} // namespace ng_assets
