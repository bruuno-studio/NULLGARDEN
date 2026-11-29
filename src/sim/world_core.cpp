// NULLGARDEN - World Core, Procedural Generation, Ecology & Command Dispatcher
// Runs on Core 0 under g_world_mutex. Strictly zero dynamic allocation.

#include <string.h>
#include <stdio.h>
#include "sim_api.h"

// Forward declaration of shared external helper defined below
void simGenerateTribeName(uint8_t biome_id, uint32_t seed_val, char out_name[16]);

// ============================================================================
// Internal PRNG & Runtime State
// ============================================================================
namespace {

uint32_t s_rng_state = 0x6D2B79F5UL;
uint16_t s_next_creature_id = 1;
uint8_t  s_tribe_dom_sub[MAX_TRIBES];

inline uint8_t clampU8(int32_t v, int32_t lo, int32_t hi) {
    if (v < lo) return static_cast<uint8_t>(lo);
    if (v > hi) return static_cast<uint8_t>(hi);
    return static_cast<uint8_t>(v);
}

inline uint16_t clampU16(int32_t v, int32_t lo, int32_t hi) {
    if (v < lo) return static_cast<uint16_t>(lo);
    if (v > hi) return static_cast<uint16_t>(hi);
    return static_cast<uint16_t>(v);
}

inline int32_t iabs32(int32_t v) {
    return (v < 0) ? -v : v;
}

inline uint8_t absDiffU8(uint8_t a, uint8_t b) {
    return (a >= b) ? static_cast<uint8_t>(a - b) : static_cast<uint8_t>(b - a);
}

inline uint8_t popcount16(uint16_t v) {
    uint8_t c = 0;
    while (v != 0) {
        c += static_cast<uint8_t>(v & 1U);
        v >>= 1;
    }
    return c;
}

uint16_t allocCreatureId() {
    for (uint16_t attempts = 0; attempts < 512; ++attempts) {
        uint16_t cand = s_next_creature_id++;
        if (cand == 0) cand = s_next_creature_id++;
        bool clash = false;
        for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
            if (g_world.creatures[i].id == cand) {
                clash = true;
                break;
            }
        }
        if (!clash) return cand;
    }
    return 1;
}

void resyncCreatureIdCounter() {
    uint16_t max_id = 0;
    for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
        if (g_world.creatures[i].id > max_id) {
            max_id = g_world.creatures[i].id;
        }
    }
    s_next_creature_id = static_cast<uint16_t>(max_id + 1U);
    if (s_next_creature_id == 0) s_next_creature_id = 1;
}

uint8_t defaultGroundForBiome(uint8_t biome) {
    switch (biome) {
        case BIOME_MEADOW:  return TERRAIN_GRASS;
        case BIOME_CIRCUIT: return TERRAIN_CIRCUIT_PAD;
        case BIOME_CRYSTAL: return TERRAIN_STONE;
        case BIOME_ARID:    return TERRAIN_SAND;
        case BIOME_FUNGAL:  return TERRAIN_MYCELIUM;
        default:            return TERRAIN_SOIL;
    }
}

uint8_t defaultResourceForBiome(uint8_t biome) {
    switch (biome) {
        case BIOME_MEADOW:  return RES_ORGANIC;
        case BIOME_CIRCUIT: return RES_CIRCUIT;
        case BIOME_CRYSTAL: return RES_CRYSTAL;
        case BIOME_ARID:    return RES_CIRCUIT;
        case BIOME_FUNGAL:  return RES_ORGANIC;
        default:            return RES_ORGANIC;
    }
}

uint8_t defaultSubSpeciesForBiome(uint8_t biome) {
    switch (biome) {
        case BIOME_MEADOW:  return SUB_MEADOW;
        case BIOME_CIRCUIT: return SUB_CIRCUIT;
        case BIOME_CRYSTAL: return SUB_CRYSTAL;
        case BIOME_ARID:    return SUB_ARID;
        case BIOME_FUNGAL:  return SUB_FUNGAL;
        default:            return SUB_MEADOW;
    }
}

uint8_t defaultFaunaForBiome(uint8_t biome) {
    switch (biome) {
        case BIOME_MEADOW:  return FAUNA_SPORE_MITE;
        case BIOME_CIRCUIT: return FAUNA_STATIC_WISP;
        case BIOME_CRYSTAL: return FAUNA_CRYSTAL_BEETLE;
        case BIOME_ARID:    return FAUNA_SAND_SCAVENGER;
        case BIOME_FUNGAL:  return FAUNA_SHADOW_SLUG;
        default:            return FAUNA_SPORE_MITE;
    }
}

bool isBridgeGateCoord(uint8_t sector, uint8_t x, uint8_t y) {
    uint8_t sx = sector % WORLD_GRID_DIM;
    uint8_t sy = sector / WORLD_GRID_DIM;
    if (sy > 0 && y == 0 && (x == 9 || x == 10)) return true;
    if (sy < 2 && y == SECTOR_H - 1 && (x == 9 || x == 10)) return true;
    if (sx > 0 && x == 0 && y == 6) return true;
    if (sx < 2 && x == SECTOR_W - 1 && y == 6) return true;
    return false;
}

bool isBridgeApproachCoord(uint8_t sector, uint8_t x, uint8_t y) {
    uint8_t sx = sector % WORLD_GRID_DIM;
    uint8_t sy = sector / WORLD_GRID_DIM;
    if (sy > 0 && y == 1 && (x == 9 || x == 10)) return true;
    if (sy < 2 && y == SECTOR_H - 2 && (x == 9 || x == 10)) return true;
    if (sx > 0 && x == 1 && y == 6) return true;
    if (sx < 2 && x == SECTOR_W - 2 && y == 6) return true;
    return false;
}

bool isWalkableTerrain(uint8_t t) {
    return (t != TERRAIN_WATER &&
            t != TERRAIN_WALL &&
            t != TERRAIN_BRIDGE_LOCK &&
            t != TERRAIN_VOID);
}

bool isBuildableTile(uint8_t sector, uint8_t x, uint8_t y, bool edge_only) {
    if (x >= SECTOR_W || y >= SECTOR_H) return false;
    if (isBridgeGateCoord(sector, x, y) || isBridgeApproachCoord(sector, x, y)) return false;
    if (edge_only && !isEdgeTile(x, y)) return false;
    if (!edge_only && isEdgeTile(x, y)) return false;
    const Tile& tl = g_world.tiles[sector][tileIndex(x, y)];
    uint8_t t = tl.terrain();
    if (!isWalkableTerrain(t) || t == TERRAIN_BRIDGE_OPEN) return false;
    if (tl.bldgId() != BLDG_NONE) return false;
    return true;
}

void syncAllBridgeTiles() {
    for (uint8_t idx = 0; idx < NUM_BRIDGES; ++idx) {
        uint8_t a = 0;
        uint8_t b = 0;
        bridgeEndpoints(idx, a, b);
        uint8_t terrain = ((g_world.header.bridge_mask & (1U << idx)) != 0)
                              ? TERRAIN_BRIDGE_OPEN
                              : TERRAIN_BRIDGE_LOCK;
        if (idx < 6) {
            Tile& ta = g_world.tiles[a][tileIndex(SECTOR_W - 1, 6)];
            Tile& tb = g_world.tiles[b][tileIndex(0, 6)];
            ta.setTerrain(terrain);
            ta.setResType(RES_NONE);
            ta.setResAmt(0);
            ta.setBldgId(BLDG_NONE);
            tb.setTerrain(terrain);
            tb.setResType(RES_NONE);
            tb.setResAmt(0);
            tb.setBldgId(BLDG_NONE);
        } else {
            for (uint8_t gx = 9; gx <= 10; ++gx) {
                Tile& ta = g_world.tiles[a][tileIndex(gx, SECTOR_H - 1)];
                Tile& tb = g_world.tiles[b][tileIndex(gx, 0)];
                ta.setTerrain(terrain);
                ta.setResType(RES_NONE);
                ta.setResAmt(0);
                ta.setBldgId(BLDG_NONE);
                tb.setTerrain(terrain);
                tb.setResType(RES_NONE);
                tb.setResAmt(0);
                tb.setBldgId(BLDG_NONE);
            }
        }
    }
}

bool findNeighborThroughBridgeTile(uint8_t sector, uint8_t x, uint8_t y,
                                   uint8_t& out_sector, uint8_t& out_x, uint8_t& out_y) {
    uint8_t sx = sector % WORLD_GRID_DIM;
    uint8_t sy = sector / WORLD_GRID_DIM;
    if (sy > 0 && y == 0 && (x == 9 || x == 10)) {
        uint8_t ns = static_cast<uint8_t>(sector - WORLD_GRID_DIM);
        if (isBridgeOpen(g_world.header.bridge_mask, sector, ns)) {
            out_sector = ns;
            out_x = x;
            out_y = SECTOR_H - 2;
            return true;
        }
    } else if (sy < 2 && y == SECTOR_H - 1 && (x == 9 || x == 10)) {
        uint8_t ns = static_cast<uint8_t>(sector + WORLD_GRID_DIM);
        if (isBridgeOpen(g_world.header.bridge_mask, sector, ns)) {
            out_sector = ns;
            out_x = x;
            out_y = 1;
            return true;
        }
    } else if (sx > 0 && x == 0 && y == 6) {
        uint8_t ns = static_cast<uint8_t>(sector - 1);
        if (isBridgeOpen(g_world.header.bridge_mask, sector, ns)) {
            out_sector = ns;
            out_x = SECTOR_W - 2;
            out_y = 6;
            return true;
        }
    } else if (sx < 2 && x == SECTOR_W - 1 && y == 6) {
        uint8_t ns = static_cast<uint8_t>(sector + 1);
        if (isBridgeOpen(g_world.header.bridge_mask, sector, ns)) {
            out_sector = ns;
            out_x = 1;
            out_y = 6;
            return true;
        }
    }
    return false;
}

const Cult* getCreatureActiveCult(const Creature& c) {
    if (c.cult_id < MAX_CULTS && g_world.cults[c.cult_id].active == 1) {
        return &g_world.cults[c.cult_id];
    }
    if (c.tribe_id < MAX_TRIBES && g_world.tribes[c.tribe_id].active) {
        uint8_t cid = g_world.tribes[c.tribe_id].primary_cult_id;
        if (cid < MAX_CULTS && g_world.cults[cid].active == 1) {
            return &g_world.cults[cid];
        }
    }
    return nullptr;
}

bool creatureHasTaboo(const Creature& c, TabooType taboo) {
    const Cult* cult = getCreatureActiveCult(c);
    return (cult != nullptr && cult->taboo == static_cast<uint8_t>(taboo));
}

bool tribeHasTaboo(const Tribe& tr, TabooType taboo) {
    if (tr.primary_cult_id < MAX_CULTS && g_world.cults[tr.primary_cult_id].active == 1) {
        return g_world.cults[tr.primary_cult_id].taboo == static_cast<uint8_t>(taboo);
    }
    return false;
}

uint8_t findSectorOwnerTribe(uint8_t sector) {
    for (uint8_t t = 0; t < MAX_TRIBES; ++t) {
        if (g_world.tribes[t].active && g_world.tribes[t].home_sector == sector) {
            return t;
        }
    }
    return 0xFF;
}

void findTribeAnchor(uint8_t tribe_id, uint8_t sector, uint8_t& out_x, uint8_t& out_y) {
    out_x = 10;
    out_y = 6;
    for (uint8_t y = 1; y < SECTOR_H - 1; ++y) {
        for (uint8_t x = 1; x < SECTOR_W - 1; ++x) {
            const Tile& tl = g_world.tiles[sector][tileIndex(x, y)];
            if (tl.ownerTribe() == tribe_id && tl.bldgState() != BSTATE_RUIN) {
                uint8_t b = tl.bldgId();
                if (b == BLDG_SPORE_NEST || b == BLDG_COMMUNAL_BASIN ||
                    b == BLDG_MEMORY_CAIRN || b == BLDG_ALCHEMY_BENCH ||
                    b == BLDG_QUORUM_PLAZA) {
                    out_x = x;
                    out_y = y;
                    return;
                }
            }
        }
    }
}

void generateSectorTerrain(uint8_t sector, uint8_t biome) {
    // Base biome floor with gentle procedural patching
    for (uint8_t y = 0; y < SECTOR_H; ++y) {
        for (uint8_t x = 0; x < SECTOR_W; ++x) {
            Tile& tl = g_world.tiles[sector][tileIndex(x, y)];
            uint32_t r = simRngNext();
            uint8_t terr = defaultGroundForBiome(biome);
            uint8_t p = static_cast<uint8_t>(r % 100U);

            switch (biome) {
                case BIOME_MEADOW:
                    terr = (p < 78) ? TERRAIN_GRASS : ((p < 95) ? TERRAIN_SOIL : TERRAIN_STONE);
                    break;
                case BIOME_CIRCUIT:
                    // Grounded basalt quarry with sparse buried ancient monolith slabs
                    terr = (p < 22) ? TERRAIN_CIRCUIT_PAD : ((p < 68) ? TERRAIN_STONE : TERRAIN_SOIL);
                    break;
                case BIOME_CRYSTAL:
                    terr = (p < 62) ? TERRAIN_STONE : ((p < 86) ? TERRAIN_SOIL : TERRAIN_GRASS);
                    break;
                case BIOME_ARID:
                    terr = (p < 72) ? TERRAIN_SAND : ((p < 93) ? TERRAIN_STONE : TERRAIN_SOIL);
                    break;
                case BIOME_FUNGAL:
                    terr = (p < 56) ? TERRAIN_MYCELIUM : ((p < 84) ? TERRAIN_SOIL : TERRAIN_GRASS);
                    break;
                default:
                    terr = TERRAIN_SOIL;
                    break;
            }

            tl.terrain_res = 0;
            tl.bldg_meta = 0;
            tl.touch_charge = 0;
            tl.variant_owner = 0;
            tl.setTerrain(terr);
            tl.setVariant(static_cast<uint8_t>((r >> 8) & 0x0F));
            tl.setOwnerTribe(15);
        }
    }

    // Carve a scenic lake/pond for shoreline autotiling away from center spawn & bridges
    uint8_t pond_x = (simRngRange(2) == 0) ? static_cast<uint8_t>(3 + simRngRange(4))
                                           : static_cast<uint8_t>(13 + simRngRange(4));
    uint8_t pond_y = (simRngRange(2) == 0) ? static_cast<uint8_t>(2 + simRngRange(3))
                                           : static_cast<uint8_t>(8 + simRngRange(3));
    int8_t rx = (biome == BIOME_ARID) ? 1 : 2;
    int8_t ry = (biome == BIOME_ARID) ? 1 : 2;

    for (int8_t dy = -ry; dy <= ry; ++dy) {
        for (int8_t dx = -rx; dx <= rx; ++dx) {
            int16_t nx = static_cast<int16_t>(pond_x) + dx;
            int16_t ny = static_cast<int16_t>(pond_y) + dy;
            if (nx < 2 || nx >= SECTOR_W - 2 || ny < 2 || ny >= SECTOR_H - 2) continue;
            if (nx >= 8 && nx <= 12 && ny >= 4 && ny <= 8) continue;
            uint8_t ux = static_cast<uint8_t>(nx);
            uint8_t uy = static_cast<uint8_t>(ny);
            if (isBridgeApproachCoord(sector, ux, uy)) continue;
            int16_t dist2 = dx * dx + dy * dy;
            if (dist2 <= (rx * rx + 1) && (dist2 <= 2 || simRngRange(100) < 55)) {
                Tile& tl = g_world.tiles[sector][tileIndex(ux, uy)];
                tl.setTerrain(TERRAIN_WATER);
            }
        }
    }

    // In Arid oasis, fringe water with sparse grass/organic life
    if (biome == BIOME_ARID) {
        for (uint8_t y = 1; y < SECTOR_H - 1; ++y) {
            for (uint8_t x = 1; x < SECTOR_W - 1; ++x) {
                Tile& tl = g_world.tiles[sector][tileIndex(x, y)];
                if (tl.terrain() == TERRAIN_WATER) continue;
                bool near_water =
                    (g_world.tiles[sector][tileIndex(static_cast<uint8_t>(x - 1), y)].terrain() == TERRAIN_WATER) ||
                    (g_world.tiles[sector][tileIndex(static_cast<uint8_t>(x + 1), y)].terrain() == TERRAIN_WATER) ||
                    (g_world.tiles[sector][tileIndex(x, static_cast<uint8_t>(y - 1))].terrain() == TERRAIN_WATER) ||
                    (g_world.tiles[sector][tileIndex(x, static_cast<uint8_t>(y + 1))].terrain() == TERRAIN_WATER);
                if (near_water && simRngRange(100) < 60) {
                    tl.setTerrain(TERRAIN_GRASS);
                    tl.setResType(RES_ORGANIC);
                    tl.setResAmt(2);
                }
            }
        }
    }

    // Seed natural resource veins tailored to biome
    uint8_t primary_res = defaultResourceForBiome(biome);
    uint8_t secondary_res = (biome == BIOME_MEADOW)  ? RES_CRYSTAL
                          : (biome == BIOME_CRYSTAL) ? RES_ORGANIC
                          : (biome == BIOME_CIRCUIT) ? RES_CRYSTAL
                          : (biome == BIOME_FUNGAL)  ? RES_CRYSTAL
                                                     : RES_CRYSTAL;
    uint8_t vein_count = (biome == BIOME_ARID) ? 7 : 12;
    for (uint8_t i = 0; i < vein_count; ++i) {
        uint8_t vx = static_cast<uint8_t>(1 + simRngRange(SECTOR_W - 2));
        uint8_t vy = static_cast<uint8_t>(1 + simRngRange(SECTOR_H - 2));
        // Keep central sunlit village clearing open and legible
        if (vx >= 7 && vx <= 12 && vy >= 4 && vy <= 8) continue;
        if (isBridgeGateCoord(sector, vx, vy) || isBridgeApproachCoord(sector, vx, vy)) continue;
        Tile& tl = g_world.tiles[sector][tileIndex(vx, vy)];
        if (tl.terrain() == TERRAIN_WATER) continue;
        uint8_t rtype = (simRngRange(100) < 76) ? primary_res : secondary_res;
        tl.setResType(rtype);
        tl.setResAmt(static_cast<uint8_t>(2 + simRngRange(2)));
    }

    // Place ancient mossy starter ruins in Circuit/Crystal perimeter sectors (and SE Fungal)
    // so Necro-Architecture hybrid lines are discoverable right away!
    uint8_t ruin_count = 0;
    uint8_t ruin_pool[3] = {BLDG_LOGIC_TOTEM, BLDG_MEMORY_CAIRN, BLDG_DATA_OBELISK};
    if (sector == 0 || sector == 7) {
        // Circuit perimeter sectors: ancient Circuit & Organic/Crystal ruins
        ruin_count = 3;
        ruin_pool[0] = BLDG_LOGIC_TOTEM;
        ruin_pool[1] = BLDG_SPORE_NEST;
        ruin_pool[2] = BLDG_DATA_OBELISK;
    } else if (sector == 1 || sector == 2) {
        // Crystal perimeter sectors: ancient Circuit & Crystal ruins
        ruin_count = 3;
        ruin_pool[0] = BLDG_MEMORY_CAIRN;
        ruin_pool[1] = BLDG_ALCHEMY_BENCH;
        ruin_pool[2] = BLDG_RESONANCE_SPIRE;
    } else if (sector == 3 || sector == 8) {
        // Fungal sectors: 1..2 ancient Crystal ruins for Alchemy Crucible line
        ruin_count = (sector == 8) ? 2 : 1;
        ruin_pool[0] = BLDG_MEMORY_CAIRN;
        ruin_pool[1] = BLDG_RESONANCE_SPIRE;
        ruin_pool[2] = BLDG_LOGIC_TOTEM;
    } else if (sector == 6) {
        // SW Arid perimeter: 1 ancient weathered Circuit ruin
        ruin_count = 1;
        ruin_pool[0] = BLDG_LOGIC_TOTEM;
    }

    for (uint8_t r = 0; r < ruin_count; ++r) {
        for (uint8_t tries = 0; tries < 24; ++tries) {
            uint8_t rxp = static_cast<uint8_t>(2 + simRngRange(SECTOR_W - 4));
            uint8_t ryp = static_cast<uint8_t>(2 + simRngRange(SECTOR_H - 4));
            if (rxp >= 8 && rxp <= 12 && ryp >= 4 && ryp <= 8) continue;
            if (!isBuildableTile(sector, rxp, ryp, false)) continue;
            Tile& tl = g_world.tiles[sector][tileIndex(rxp, ryp)];
            tl.setTerrain(TERRAIN_RUIN_FLOOR);
            tl.setResType(RES_NONE);
            tl.setResAmt(0);
            tl.setBldgId(ruin_pool[r % 3]);
            tl.setBldgState(BSTATE_RUIN);
            tl.setOwnerTribe(15); // Ancient vanished builders
            break;
        }
    }
}

void initGenomeForBiome(uint8_t biome, uint8_t genes[6]) {
    // [0]=metabolism, [1]=speed, [2]=curiosity, [3]=light_affinity, [4]=resilience, [5]=mutation_bias
    uint8_t base[6] = {128, 128, 128, 140, 128, 96};
    switch (biome) {
        case BIOME_MEADOW:
            base[0] = 118; base[1] = 136; base[2] = 132; base[3] = 185; base[4] = 130; base[5] = 90;
            break;
        case BIOME_CIRCUIT:
            base[0] = 122; base[1] = 148; base[2] = 188; base[3] = 135; base[4] = 126; base[5] = 120;
            break;
        case BIOME_CRYSTAL:
            base[0] = 112; base[1] = 120; base[2] = 165; base[3] = 155; base[4] = 178; base[5] = 85;
            break;
        case BIOME_ARID:
            base[0] = 82;  base[1] = 146; base[2] = 124; base[3] = 195; base[4] = 192; base[5] = 105;
            break;
        case BIOME_FUNGAL:
            base[0] = 108; base[1] = 126; base[2] = 145; base[3] = 62;  base[4] = 138; base[5] = 158;
            break;
        default:
            break;
    }
    for (uint8_t g = 0; g < 6; ++g) {
        int32_t jitter = static_cast<int32_t>(simRngRange(29)) - 14;
        genes[g] = clampU8(static_cast<int32_t>(base[g]) + jitter, 20, 240);
    }
}

void spawnInitialCreature(uint8_t tribe_id, uint8_t sector, uint8_t role, uint8_t cx, uint8_t cy) {
    int16_t slot = simFindFreeCreatureSlot();
    if (slot < 0) return;

    uint8_t biome = g_world.sector_biomes[sector];
    Creature& c = g_world.creatures[slot];
    memset(&c, 0, sizeof(c));
    c.id = allocCreatureId();
    c.sector = sector;
    c.tribe_id = tribe_id;
    c.origin_tribe = tribe_id;

    // Find walkable tile near (cx, cy)
    uint8_t sx = cx;
    uint8_t sy = cy;
    for (uint8_t tries = 0; tries < 20; ++tries) {
        uint8_t cand_x = clampU8(static_cast<int32_t>(cx) + static_cast<int32_t>(simRngRange(7)) - 3, 2, SECTOR_W - 3);
        uint8_t cand_y = clampU8(static_cast<int32_t>(cy) + static_cast<int32_t>(simRngRange(5)) - 2, 2, SECTOR_H - 3);
        if (isWalkableTerrain(g_world.tiles[sector][tileIndex(cand_x, cand_y)].terrain())) {
            sx = cand_x;
            sy = cand_y;
            break;
        }
    }

    c.x = sx;
    c.y = sy;
    c.tx = sx;
    c.ty = sy;
    c.energy = static_cast<uint8_t>(165 + simRngRange(55));
    c.age = static_cast<uint16_t>(120 + simRngRange(500));
    c.role = role;
    c.state = CSTATE_IDLE;
    initGenomeForBiome(biome, c.genes);
    c.cult_id = 0xFF;
    c.subspecies = defaultSubSpeciesForBiome(biome);
    c.morale = static_cast<uint8_t>(155 + simRngRange(45));
    c.anim_offset = static_cast<uint8_t>(simRngRange(8));
    if (simRngRange(2) == 0) c.flags |= CFLAG_FACING_LEFT;

    g_world.tribes[tribe_id].population++;
}

void seedInitialTribe(uint8_t id, uint8_t sector, uint8_t pop, uint8_t gov,
                      uint8_t urban, uint8_t stance, uint8_t bldg1, uint8_t bldg2) {
    Tribe& tr = g_world.tribes[id];
    memset(&tr, 0, sizeof(tr));
    tr.active = 1;
    tr.id = id;
    tr.home_sector = sector;
    tr.era = 0;
    tr.governance = gov;
    tr.urban_style = urban;
    tr.fashion_meme = FASHION_NONE;
    tr.fauna_stance = stance;
    tr.primary_cult_id = 0xFF;
    tr.trade_partner = 0xFF;
    tr.overlord_tribe = 0xFF;
    tr.last_signal_seen = 0xFF;
    tr.color_idx = id;
    tr.observer_trust = (id == 0) ? 55 : 42;
    tr.observer_fear = 10;
    tr.observer_dependency = (id == 0) ? 15 : 8;
    tr.awareness = (id == 0) ? 10 : static_cast<uint8_t>(10 + simRngRange(6));
    tr.observer_archetype = OBS_CARETAKER;
    tr.morale_avg = 175;
    tr.name_seed = simRngNext();

    for (uint8_t j = 0; j < MAX_TRIBES; ++j) {
        tr.diplomacy[j] = (j == id) ? 100 : 0;
    }

    uint8_t biome = g_world.sector_biomes[sector];
    simGenerateTribeName(biome, tr.name_seed, tr.name);
    s_tribe_dom_sub[id] = defaultSubSpeciesForBiome(biome);

    if (biome == BIOME_MEADOW) {
        tr.stockpiles[0] = 32; tr.stockpiles[1] = 10; tr.stockpiles[2] = 6;
    } else if (biome == BIOME_CIRCUIT) {
        tr.stockpiles[0] = 18; tr.stockpiles[1] = 14; tr.stockpiles[2] = 28;
    } else if (biome == BIOME_CRYSTAL) {
        tr.stockpiles[0] = 18; tr.stockpiles[1] = 28; tr.stockpiles[2] = 12;
    } else if (biome == BIOME_FUNGAL) {
        tr.stockpiles[0] = 28; tr.stockpiles[1] = 12; tr.stockpiles[2] = 8;
    } else {
        tr.stockpiles[0] = 18; tr.stockpiles[1] = 14; tr.stockpiles[2] = 16;
    }

    // Place starter buildings cleanly near center of sector
    if (bldg1 != BLDG_NONE && isBuildableTile(sector, 10, 6, false)) {
        Tile& t1 = g_world.tiles[sector][tileIndex(10, 6)];
        t1.setBldgId(bldg1);
        t1.setBldgState(BSTATE_NORMAL);
        t1.setOwnerTribe(id);
        t1.setResType(RES_NONE);
        t1.setResAmt(0);
    }
    if (bldg2 != BLDG_NONE && isBuildableTile(sector, 8, 6, false)) {
        Tile& t2 = g_world.tiles[sector][tileIndex(8, 6)];
        t2.setBldgId(bldg2);
        t2.setBldgState(BSTATE_NORMAL);
        t2.setOwnerTribe(id);
        t2.setResType(RES_NONE);
        t2.setResAmt(0);
    }

    static constexpr uint8_t kRoles[10] = {
        ROLE_FORAGER, ROLE_BUILDER, ROLE_FORAGER, ROLE_TINKERER, ROLE_SENTINEL,
        ROLE_MYSTIC,  ROLE_FORAGER, ROLE_BUILDER, ROLE_TINKERER, ROLE_ELDER
    };
    for (uint8_t i = 0; i < pop; ++i) {
        spawnInitialCreature(id, sector, kRoles[i % 10], 10, 6);
    }

    // Assign initial Alpha if Pulse-Hegemony
    if (gov == GOV_PULSE_HEGEMONY) {
        uint16_t best_id = 0;
        uint16_t best_score = 0;
        int16_t best_idx = -1;
        for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
            const Creature& c = g_world.creatures[i];
            if (c.id != 0 && c.tribe_id == id) {
                uint16_t sc = static_cast<uint16_t>(c.energy) + c.genes[4];
                if (sc > best_score) {
                    best_score = sc;
                    best_id = c.id;
                    best_idx = i;
                }
            }
        }
        if (best_idx >= 0) {
            g_world.creatures[best_idx].flags |= CFLAG_ALPHA;
            g_world.creatures[best_idx].role = ROLE_ALPHA;
            tr.alpha_id = best_id;
        }
    }
}

void spawnAllInitialFauna() {
    uint8_t idx = 0;
    for (uint8_t s = 0; s < WORLD_SECTORS; ++s) {
        uint8_t species = defaultFaunaForBiome(g_world.sector_biomes[s]);
        for (uint8_t k = 0; k < 4 && idx < MAX_FAUNA; ++k) {
            MicroFauna& f = g_world.fauna[idx++];
            memset(&f, 0, sizeof(f));
            f.active = 1;
            f.sector = s;
            f.species = species;
            uint8_t fx = 4;
            uint8_t fy = 4;
            for (uint8_t tries = 0; tries < 20; ++tries) {
                uint8_t cx = static_cast<uint8_t>(2 + simRngRange(SECTOR_W - 4));
                uint8_t cy = static_cast<uint8_t>(2 + simRngRange(SECTOR_H - 4));
                if (isWalkableTerrain(g_world.tiles[s][tileIndex(cx, cy)].terrain())) {
                    fx = cx;
                    fy = cy;
                    break;
                }
            }
            f.x = fx;
            f.y = fy;
            f.tx = fx;
            f.ty = fy;
            f.state = 0; // Roam
            f.tamed_tribe_id = 0xFF;
            f.energy = static_cast<uint8_t>(160 + simRngRange(60));
            f.anim_phase = static_cast<uint8_t>(simRngRange(16));
            f.cooldown = static_cast<uint8_t>(2 + simRngRange(6));
        }
    }
}

void tryStudyNearbyRuin(Creature& c, Tribe& tr) {
    if (c.genes[2] < 110 && c.role != ROLE_TINKERER && c.role != ROLE_MYSTIC && c.role != ROLE_ELDER) {
        return;
    }
    uint8_t sec = c.sector;
    for (int8_t dy = -1; dy <= 1; ++dy) {
        for (int8_t dx = -1; dx <= 1; ++dx) {
            int16_t nx = static_cast<int16_t>(c.x) + dx;
            int16_t ny = static_cast<int16_t>(c.y) + dy;
            if (nx < 0 || nx >= SECTOR_W || ny < 0 || ny >= SECTOR_H) continue;
            const Tile& tl = g_world.tiles[sec][tileIndex(static_cast<uint8_t>(nx), static_cast<uint8_t>(ny))];
            if (tl.bldgId() == BLDG_NONE || tl.bldgState() != BSTATE_RUIN) continue;
            if (tl.ownerTribe() == tr.id) continue;

            // Studying an alien/ancient ruin can unlock hybrid Necro-Architecture!
            uint8_t b = tl.bldgId();
            uint8_t biome = g_world.sector_biomes[tr.home_sector];
            uint8_t unlock_bit = 0;

            bool ruin_circuit = (b == BLDG_ALCHEMY_BENCH || b == BLDG_LOGIC_TOTEM ||
                                 b == BLDG_DATA_OBELISK || b == BLDG_EDGE_OBSERVATORY);
            bool ruin_crystal = (b == BLDG_MEMORY_CAIRN || b == BLDG_RESONANCE_SPIRE ||
                                 b == BLDG_QUORUM_PLAZA);
            bool ruin_organic = (b == BLDG_SPORE_NEST || b == BLDG_VERT_PLANTER ||
                                 b == BLDG_SYMBIONT_PEN || b == BLDG_COMMUNAL_BASIN);

            if (ruin_circuit) {
                if (biome == BIOME_MEADOW || biome == BIOME_FUNGAL ||
                    c.subspecies == SUB_MEADOW || c.subspecies == SUB_FUNGAL) {
                    unlock_bit = NECRO_BIO_ANTENNA;
                } else {
                    unlock_bit = NECRO_CRYSTAL_ARCHIVE;
                }
            } else if (ruin_crystal) {
                if (biome == BIOME_FUNGAL || biome == BIOME_MEADOW || c.subspecies == SUB_FUNGAL) {
                    unlock_bit = NECRO_ALCHEMY_CRUCIBLE;
                } else {
                    unlock_bit = NECRO_CRYSTAL_ARCHIVE;
                }
            } else if (ruin_organic) {
                if (biome == BIOME_CIRCUIT || biome == BIOME_ARID || c.subspecies == SUB_CIRCUIT) {
                    unlock_bit = NECRO_BIO_ANTENNA;
                } else {
                    unlock_bit = NECRO_ALCHEMY_CRUCIBLE;
                }
            } else {
                unlock_bit = NECRO_CRYSTAL_ARCHIVE;
            }

            if (unlock_bit != 0 && (tr.necro_mask & unlock_bit) == 0) {
                uint32_t chance = 10U + (static_cast<uint32_t>(c.genes[2]) >> 4);
                if (simRngRange(100) < chance) {
                    tr.necro_mask |= unlock_bit;
                    tr.awareness = clampU8(static_cast<int32_t>(tr.awareness) + 6, 0, 100);
                    c.signal_id = 3;
                    c.signal_timer = 14;
                    simLogChronicle(sec, CHRON_SCIENCE, EV_NECRO_UNLOCKED,
                                    tr.id, unlock_bit, b, 0);
                    simRecordApophenia(tr.id, TRIG_RUIN_PROXIMITY, 16);
                }
            } else if (simRngRange(100) < 8) {
                simTryReviveDeadCult(tr.id, sec, static_cast<uint8_t>(nx), static_cast<uint8_t>(ny));
            }
            return;
        }
    }
}

uint8_t pickBuildingToConstruct(const Tribe& tr, uint8_t sector, bool& out_edge_only) {
    out_edge_only = false;
    uint8_t counts[BLDG_COUNT];
    memset(counts, 0, sizeof(counts));
    uint8_t total_bldgs = 0;

    for (uint16_t i = 0; i < SECTOR_TILES; ++i) {
        const Tile& tl = g_world.tiles[sector][i];
        if (tl.ownerTribe() == tr.id && tl.bldgId() < BLDG_COUNT &&
            tl.bldgId() != BLDG_NONE && tl.bldgState() != BSTATE_RUIN) {
            counts[tl.bldgId()]++;
            total_bldgs++;
        }
    }
    if (total_bldgs >= 9) return BLDG_NONE;
    if (tr.governance == GOV_NOMADIC_PACKS && total_bldgs >= 2) return BLDG_NONE;

    uint8_t biome = g_world.sector_biomes[sector];
    uint16_t org = tr.stockpiles[0];
    uint16_t cry = tr.stockpiles[1];
    uint16_t cir = tr.stockpiles[2];

    // Priority 1: Necro-Architecture if unlocked and not yet built
    if ((tr.necro_mask & NECRO_BIO_ANTENNA) && counts[BLDG_BIO_ANTENNA] == 0 && org >= 16 && cir >= 12) {
        return BLDG_BIO_ANTENNA;
    }
    if ((tr.necro_mask & NECRO_CRYSTAL_ARCHIVE) && counts[BLDG_CRYSTAL_ARCHIVE] == 0 && cry >= 16 && cir >= 12) {
        return BLDG_CRYSTAL_ARCHIVE;
    }
    if ((tr.necro_mask & NECRO_ALCHEMY_CRUCIBLE) && counts[BLDG_ALCHEMY_CRUCIBLE] == 0 && org >= 14 && cry >= 14) {
        return BLDG_ALCHEMY_CRUCIBLE;
    }

    // Priority 2: Edge Observatory strictly on edge tiles for aware/circuit tribes
    if (tr.awareness >= 26 && counts[BLDG_EDGE_OBSERVATORY] < 2 && cir >= 16 && cry >= 10) {
        out_edge_only = true;
        return BLDG_EDGE_OBSERVATORY;
    }

    // Priority 3: Governance / Stance / Alchemy key buildings
    if (tr.governance == GOV_ALGORITHMIC_QUORUM && counts[BLDG_QUORUM_PLAZA] == 0 && cry >= 12 && org >= 8) {
        return BLDG_QUORUM_PLAZA;
    }
    if (tr.fauna_stance == STANCE_DOMESTICATE && counts[BLDG_SYMBIONT_PEN] == 0 && org >= 12 && (cir >= 6 || cry >= 6)) {
        return BLDG_SYMBIONT_PEN;
    }
    if (counts[BLDG_ALCHEMY_BENCH] == 0 && cir >= 12 && org >= 8) {
        return BLDG_ALCHEMY_BENCH;
    }

    // Priority 4: Housing when nearing cap
    uint8_t cap = static_cast<uint8_t>(10 + counts[BLDG_SPORE_NEST] * 4);
    if (tr.population + 2 >= cap && counts[BLDG_SPORE_NEST] < 4 && org >= 12) {
        return BLDG_SPORE_NEST;
    }

    // Priority 5: Biome-flavored architectural branches
    if (biome == BIOME_MEADOW || biome == BIOME_FUNGAL) {
        if (counts[BLDG_VERT_PLANTER] < 2 && org >= 16 && cry >= 4) return BLDG_VERT_PLANTER;
        if (counts[BLDG_COMMUNAL_BASIN] < 2 && org >= 14 && cry >= 6) return BLDG_COMMUNAL_BASIN;
        if (counts[BLDG_MEMORY_CAIRN] == 0 && cry >= 14 && org >= 4) return BLDG_MEMORY_CAIRN;
        if (counts[BLDG_SPORE_NEST] < 4 && org >= 12) return BLDG_SPORE_NEST;
    } else if (biome == BIOME_CRYSTAL) {
        if (counts[BLDG_MEMORY_CAIRN] < 2 && cry >= 14 && org >= 4) return BLDG_MEMORY_CAIRN;
        if (counts[BLDG_RESONANCE_SPIRE] < 2 && cry >= 18 && cir >= 8) return BLDG_RESONANCE_SPIRE;
        if (counts[BLDG_QUORUM_PLAZA] == 0 && cry >= 14 && org >= 8) return BLDG_QUORUM_PLAZA;
        if (counts[BLDG_COMMUNAL_BASIN] == 0 && org >= 14 && cry >= 6) return BLDG_COMMUNAL_BASIN;
    } else if (biome == BIOME_CIRCUIT) {
        if (counts[BLDG_LOGIC_TOTEM] < 2 && cir >= 14 && cry >= 6) return BLDG_LOGIC_TOTEM;
        if (counts[BLDG_DATA_OBELISK] < 2 && cir >= 20 && cry >= 10) return BLDG_DATA_OBELISK;
        if (counts[BLDG_ALCHEMY_BENCH] < 2 && cir >= 14 && org >= 8) return BLDG_ALCHEMY_BENCH;
        if (counts[BLDG_RESONANCE_SPIRE] == 0 && cry >= 18 && cir >= 8) return BLDG_RESONANCE_SPIRE;
    } else {
        // Arid: frugal, resilient mix
        if (counts[BLDG_COMMUNAL_BASIN] == 0 && org >= 12 && cry >= 6) return BLDG_COMMUNAL_BASIN;
        if (counts[BLDG_LOGIC_TOTEM] < 2 && cir >= 14 && cry >= 6) return BLDG_LOGIC_TOTEM;
        if (counts[BLDG_MEMORY_CAIRN] < 2 && cry >= 14 && org >= 4) return BLDG_MEMORY_CAIRN;
        if (counts[BLDG_VERT_PLANTER] < 2 && org >= 16 && cry >= 4) return BLDG_VERT_PLANTER;
    }

    return BLDG_NONE;
}

void payBuildingCost(Tribe& tr, uint8_t bldg) {
    uint16_t cost_org = 0, cost_cry = 0, cost_cir = 0;
    switch (bldg) {
        case BLDG_SPORE_NEST:       cost_org = 12; break;
        case BLDG_VERT_PLANTER:     cost_org = 16; cost_cry = 4;  break;
        case BLDG_SYMBIONT_PEN:     cost_org = 12; cost_cir = 6;  break;
        case BLDG_COMMUNAL_BASIN:   cost_org = 14; cost_cry = 6;  break;
        case BLDG_MEMORY_CAIRN:     cost_org = 4;  cost_cry = 14; break;
        case BLDG_RESONANCE_SPIRE:  cost_cry = 18; cost_cir = 8;  break;
        case BLDG_QUORUM_PLAZA:     cost_org = 8;  cost_cry = 12; break;
        case BLDG_ALCHEMY_BENCH:    cost_org = 8;  cost_cir = 12; break;
        case BLDG_LOGIC_TOTEM:      cost_cry = 6;  cost_cir = 14; break;
        case BLDG_DATA_OBELISK:     cost_cry = 10; cost_cir = 20; break;
        case BLDG_EDGE_OBSERVATORY: cost_cry = 10; cost_cir = 16; break;
        case BLDG_BIO_ANTENNA:      cost_org = 16; cost_cir = 12; break;
        case BLDG_CRYSTAL_ARCHIVE:  cost_cry = 16; cost_cir = 12; break;
        case BLDG_ALCHEMY_CRUCIBLE: cost_org = 14; cost_cry = 14; break;
        default:                    cost_org = 10; break;
    }
    tr.stockpiles[0] = (tr.stockpiles[0] > cost_org) ? static_cast<uint16_t>(tr.stockpiles[0] - cost_org) : 0;
    tr.stockpiles[1] = (tr.stockpiles[1] > cost_cry) ? static_cast<uint16_t>(tr.stockpiles[1] - cost_cry) : 0;
    tr.stockpiles[2] = (tr.stockpiles[2] > cost_cir) ? static_cast<uint16_t>(tr.stockpiles[2] - cost_cir) : 0;
}

bool findBuildSite(const Tribe& tr, uint8_t sector, bool edge_only, uint8_t& out_x, uint8_t& out_y) {
    const Cult* cult = (tr.primary_cult_id < MAX_CULTS && g_world.cults[tr.primary_cult_id].active == 1)
                           ? &g_world.cults[tr.primary_cult_id]
                           : nullptr;
    bool gematria_taboo = (cult != nullptr && cult->taboo == TABOO_GEMATRIA_BUILD);
    bool touch_quarantine = (cult != nullptr && cult->taboo == TABOO_TOUCH_QUARANTINE);

    int32_t best_score = -10000;
    bool found = false;

    for (uint8_t tries = 0; tries < 28; ++tries) {
        uint8_t x = 0;
        uint8_t y = 0;
        if (edge_only) {
            uint8_t side = static_cast<uint8_t>(simRngRange(4));
            if (side == 0) { x = static_cast<uint8_t>(1 + simRngRange(SECTOR_W - 2)); y = 0; }
            else if (side == 1) { x = static_cast<uint8_t>(1 + simRngRange(SECTOR_W - 2)); y = SECTOR_H - 1; }
            else if (side == 2) { x = 0; y = static_cast<uint8_t>(1 + simRngRange(SECTOR_H - 2)); }
            else { x = SECTOR_W - 1; y = static_cast<uint8_t>(1 + simRngRange(SECTOR_H - 2)); }
        } else {
            x = static_cast<uint8_t>(1 + simRngRange(SECTOR_W - 2));
            y = static_cast<uint8_t>(1 + simRngRange(SECTOR_H - 2));
        }

        if (!isBuildableTile(sector, x, y, edge_only)) continue;
        const Tile& tl = g_world.tiles[sector][tileIndex(x, y)];
        if (touch_quarantine && (tl.touch_charge > 40 || tl.terrain() == TERRAIN_SCAR)) continue;
        if (tl.terrain() == TERRAIN_BLIGHT) continue;

        // Enforce breathable natural yards between buildings (avoid wall-like clumping)
        bool touches_bldg = false;
        for (int8_t oy = -1; oy <= 1 && !touches_bldg; ++oy) {
            for (int8_t ox = -1; ox <= 1; ++ox) {
                if (ox == 0 && oy == 0) continue;
                int16_t nx = static_cast<int16_t>(x) + ox;
                int16_t ny = static_cast<int16_t>(y) + oy;
                if (nx >= 0 && nx < SECTOR_W && ny >= 0 && ny < SECTOR_H) {
                    uint8_t nb = g_world.tiles[sector][tileIndex(static_cast<uint8_t>(nx), static_cast<uint8_t>(ny))].bldgId();
                    if (nb != BLDG_NONE && nb != BLDG_MOSAIC_TILE) {
                        touches_bldg = true;
                        break;
                    }
                }
            }
        }
        if (touches_bldg) continue;

        int32_t dist = static_cast<int32_t>(absDiffU8(x, 10)) + static_cast<int32_t>(absDiffU8(y, 6));
        int32_t score = 50;

        if (!edge_only) {
            switch (tr.urban_style) {
                case URBAN_ORGANIC_SPIRAL:
                    // Hamlet Cluster: cozy homes ringed around central hearth with lawns
                    score -= iabs32(dist - 4) * 6;
                    break;
                case URBAN_ORTHOGONAL_GRID:
                    // Courtyard Town: crisp even-block street grid with open plazas
                    if ((x & 1U) == 0 && (y & 1U) == 0) score += 34;
                    score -= dist * 2;
                    break;
                case URBAN_RING_FORTRESS:
                    // Keep & Bastion: spaced outer watchposts ringing central hall
                    score -= iabs32(dist - 5) * 8;
                    break;
                case URBAN_HERMIT_NODES:
                    // Scenic Homesteads: prefer riverside & quiet hills
                    score += dist * 3;
                    if (y >= 2 && y < SECTOR_H - 2 &&
                        (g_world.tiles[sector][tileIndex(x, static_cast<uint8_t>(y - 1))].terrain() == TERRAIN_WATER ||
                         g_world.tiles[sector][tileIndex(x, static_cast<uint8_t>(y + 1))].terrain() == TERRAIN_WATER)) {
                        score += 24;
                    }
                    break;
                default:
                    break;
            }
        }

        if (gematria_taboo && cult != nullptr) {
            if (simIsSacredCoord(*cult, x, y)) score += 60;
            else score -= 45;
        }
        if (tl.resType() == RES_NONE) score += 8;

        if (score > best_score) {
            best_score = score;
            out_x = x;
            out_y = y;
            found = true;
        }
    }
    return found;
}

void stepCreatureToward(Creature& c, uint8_t tx, uint8_t ty) {
    if (c.x == tx && c.y == ty) return;

    int8_t dx = (tx > c.x) ? 1 : ((tx < c.x) ? -1 : 0);
    int8_t dy = (ty > c.y) ? 1 : ((ty < c.y) ? -1 : 0);

    bool ortho_only = creatureHasTaboo(c, TABOO_DIAGONAL_BAN);
    if (ortho_only && dx != 0 && dy != 0) {
        if (absDiffU8(tx, c.x) >= absDiffU8(ty, c.y)) dy = 0;
        else dx = 0;
    }

    bool quarantine = creatureHasTaboo(c, TABOO_TOUCH_QUARANTINE);
    uint8_t sec = c.sector;

    // Try direct step, then orthogonal fallbacks
    int8_t cand_dx[3] = {dx, dx, 0};
    int8_t cand_dy[3] = {dy, 0, dy};

    for (uint8_t attempt = 0; attempt < 3; ++attempt) {
        if (cand_dx[attempt] == 0 && cand_dy[attempt] == 0) continue;
        int16_t nx = static_cast<int16_t>(c.x) + cand_dx[attempt];
        int16_t ny = static_cast<int16_t>(c.y) + cand_dy[attempt];
        if (nx < 0 || nx >= SECTOR_W || ny < 0 || ny >= SECTOR_H) continue;

        uint8_t ux = static_cast<uint8_t>(nx);
        uint8_t uy = static_cast<uint8_t>(ny);
        Tile& dst = g_world.tiles[sec][tileIndex(ux, uy)];
        uint8_t terr = dst.terrain();

        if (!isWalkableTerrain(terr)) continue;
        if (quarantine && (dst.touch_charge > 45 || terr == TERRAIN_SCAR)) continue;

        // Update facing bit
        if (cand_dx[attempt] < 0) c.flags |= CFLAG_FACING_LEFT;
        else if (cand_dx[attempt] > 0) c.flags &= static_cast<uint8_t>(~CFLAG_FACING_LEFT);

        // Bridge crossing check
        if (terr == TERRAIN_BRIDGE_OPEN) {
            uint8_t next_sec = sec, next_x = ux, next_y = uy;
            if (findNeighborThroughBridgeTile(sec, ux, uy, next_sec, next_x, next_y)) {
                c.sector = next_sec;
                c.x = next_x;
                c.y = next_y;
                c.tx = next_x;
                c.ty = next_y;
                return;
            }
        }

        c.x = ux;
        c.y = uy;

        // Frequent footsteps in settlements gently wear autotiled paths
        if ((terr == TERRAIN_GRASS || terr == TERRAIN_SOIL) &&
            dst.resType() == RES_NONE && dst.bldgId() == BLDG_NONE &&
            absDiffU8(ux, 10) <= 5 && absDiffU8(uy, 6) <= 3 &&
            simRngRange(400) == 0) {
            dst.setTerrain(TERRAIN_PATH);
        }
        return;
    }

    // Blocked: pick a minor sidestep so creatures don't stall on pond corners
    int8_t sidex = static_cast<int8_t>(simRngRange(3)) - 1;
    int8_t sidey = (ortho_only && sidex != 0) ? 0 : (static_cast<int8_t>(simRngRange(3)) - 1);
    int16_t nx = static_cast<int16_t>(c.x) + sidex;
    int16_t ny = static_cast<int16_t>(c.y) + sidey;
    if (nx >= 0 && nx < SECTOR_W && ny >= 0 && ny < SECTOR_H) {
        uint8_t terr = g_world.tiles[sec][tileIndex(static_cast<uint8_t>(nx), static_cast<uint8_t>(ny))].terrain();
        if (isWalkableTerrain(terr) && terr != TERRAIN_BRIDGE_OPEN) {
            c.x = static_cast<uint8_t>(nx);
            c.y = static_cast<uint8_t>(ny);
        }
    }
}

void tryReproduce(Creature& parent, Tribe& tr) {
    if (parent.energy < 208 || tr.stockpiles[0] < 10) return;

    // Count nests in home sector for soft pop cap
    uint8_t nests = 0;
    for (uint16_t i = 0; i < SECTOR_TILES; ++i) {
        const Tile& tl = g_world.tiles[tr.home_sector][i];
        if (tl.ownerTribe() == tr.id && tl.bldgId() == BLDG_SPORE_NEST && tl.bldgState() != BSTATE_RUIN) {
            nests++;
        }
    }
    uint8_t cap = clampU8(10 + static_cast<int32_t>(nests) * 4, 10, 26);
    if (tr.population >= cap) return;

    int16_t slot = simFindFreeCreatureSlot();
    if (slot < 0) return;

    Creature& child = g_world.creatures[slot];
    memset(&child, 0, sizeof(child));
    child.id = allocCreatureId();
    child.sector = parent.sector;
    child.tribe_id = parent.tribe_id;
    child.origin_tribe = parent.tribe_id;
    child.x = parent.x;
    child.y = parent.y;
    child.tx = parent.x;
    child.ty = parent.y;
    child.energy = 155;
    child.age = 0;
    child.cult_id = parent.cult_id;
    child.cult_devotion = static_cast<uint8_t>(parent.cult_devotion / 2);
    child.fashion_meme = (simRngRange(100) < 65) ? tr.fashion_meme : parent.fashion_meme;
    child.morale = tr.morale_avg;
    child.anim_offset = static_cast<uint8_t>(simRngRange(8));

    // Assign balanced role
    uint32_t rr = simRngRange(100);
    if (rr < 36) child.role = ROLE_FORAGER;
    else if (rr < 58) child.role = ROLE_BUILDER;
    else if (rr < 74) child.role = ROLE_TINKERER;
    else if (rr < 88) child.role = ROLE_SENTINEL;
    else child.role = ROLE_MYSTIC;

    // Genome inheritance with mutation + biome/LDR selective pressure (Pillar 5)
    uint8_t biome = g_world.sector_biomes[parent.sector];
    uint8_t weather = g_world.sector_weather[parent.sector];
    int32_t mut_span = 6 + static_cast<int32_t>(parent.genes[5]) / 20;

    for (uint8_t g = 0; g < 6; ++g) {
        int32_t delta = static_cast<int32_t>(simRngRange(static_cast<uint32_t>(mut_span * 2 + 1))) - mut_span;
        int32_t bias = 0;

        if (biome == BIOME_FUNGAL) {
            if (g == 3) bias = (g_world.header.ambient_light < 120 || g_world.header.eclipse_active) ? -12 : -5;
            if (g == 5) bias = 8;
        } else if (biome == BIOME_ARID) {
            if (g == 0) bias = (weather == WEATHER_DROUGHT) ? -12 : -6;
            if (g == 4) bias = 10;
        } else if (biome == BIOME_CIRCUIT) {
            if (g == 2) bias = 10;
            if (g == 1) bias = 6;
        } else if (biome == BIOME_CRYSTAL) {
            if (g == 4) bias = 8;
            if (g == 2) bias = 6;
        } else if (biome == BIOME_MEADOW) {
            if (g == 3) bias = 6;
        }

        child.genes[g] = clampU8(static_cast<int32_t>(parent.genes[g]) + delta + bias, 15, 245);
    }

    // Speciation drift check
    child.subspecies = parent.subspecies;
    if (biome == BIOME_FUNGAL && child.genes[3] < 105) {
        child.subspecies = SUB_FUNGAL;
    } else if (biome == BIOME_ARID && child.genes[4] > 165 && child.genes[0] < 115) {
        child.subspecies = SUB_ARID;
    } else if (biome == BIOME_CIRCUIT && child.genes[2] > 165) {
        child.subspecies = SUB_CIRCUIT;
    } else if (biome == BIOME_CRYSTAL && child.genes[4] > 155 && child.genes[2] > 140) {
        child.subspecies = SUB_CRYSTAL;
    } else if (biome == BIOME_MEADOW && child.genes[3] > 150 && child.genes[4] < 165) {
        child.subspecies = SUB_MEADOW;
    }

    if (parent.flags & CFLAG_MUTATED) {
        if (simRngRange(100) < 40) child.flags |= CFLAG_MUTATED;
    }

    parent.energy = static_cast<uint8_t>(parent.energy - 70);
    tr.stockpiles[0] = static_cast<uint16_t>(tr.stockpiles[0] - 8);
    tr.population++;
    tr.births_total++;
}

void tickSectorEnvironmentAndBuildings(uint8_t sector) {
    uint8_t biome = g_world.sector_biomes[sector];
    uint8_t& wx = g_world.sector_weather[sector];

    if (g_world.weather_timer[sector] == 0) {
        uint32_t r = simRngRange(100);
        if (g_world.header.eclipse_active && r < 55) {
            wx = (biome == BIOME_FUNGAL) ? WEATHER_BLOOM : WEATHER_ECLIPSE;
        } else if (biome == BIOME_ARID) {
            wx = (r < 42) ? WEATHER_DROUGHT : ((r < 85) ? WEATHER_CLEAR : WEATHER_SURGE);
        } else if (biome == BIOME_CIRCUIT) {
            wx = (r < 34) ? WEATHER_SURGE : ((r < 85) ? WEATHER_CLEAR : WEATHER_DROUGHT);
        } else if (biome == BIOME_MEADOW || biome == BIOME_FUNGAL) {
            wx = (r < 36) ? WEATHER_BLOOM : ((r < 86) ? WEATHER_CLEAR : WEATHER_DROUGHT);
        } else {
            wx = (r < 24) ? WEATHER_SURGE : ((r < 44) ? WEATHER_BLOOM : WEATHER_CLEAR);
        }
        g_world.weather_timer[sector] = static_cast<uint8_t>(110 + simRngRange(140));
    } else {
        g_world.weather_timer[sector]--;
    }

    uint8_t res_regen_chance = (wx == WEATHER_BLOOM) ? 14 : ((wx == WEATHER_DROUGHT) ? 1 : 5);
    if (biome == BIOME_FUNGAL && (g_world.header.eclipse_active || g_world.header.ambient_light < 100)) {
        res_regen_chance = 18; // Fungal spores flourish in darkness
    }

    uint8_t primary_res = defaultResourceForBiome(biome);
    const uint8_t max_res_nodes = (biome == BIOME_ARID) ? 9 : 14;
    uint16_t cur_res_nodes = 0;
    for (uint16_t i = 0; i < SECTOR_TILES; ++i) {
        if (g_world.tiles[sector][i].resType() != RES_NONE && g_world.tiles[sector][i].resAmt() > 0) {
            cur_res_nodes++;
        }
    }

    // Gently thin out overcrowded legacy saves (> 22 resource tiles) back to scenic grove density
    if (cur_res_nodes > 22 && ((g_world.header.total_cycles + sector) & 3U) == 0U) {
        for (uint8_t trim = 0; trim < 6 && cur_res_nodes > max_res_nodes; ++trim) {
            uint16_t idx = static_cast<uint16_t>(simRngRange(SECTOR_TILES));
            Tile& tl = g_world.tiles[sector][idx];
            if (tl.resType() != RES_NONE && tl.bldgId() == BLDG_NONE) {
                tl.setResType(RES_NONE);
                tl.setResAmt(0);
                cur_res_nodes--;
            }
        }
    }

    const bool do_regen_pass = (((g_world.header.total_cycles + sector * 7UL) % 40UL) == 0UL);
    uint8_t spawned_this_pass = 0;

    for (uint16_t i = 0; i < SECTOR_TILES; ++i) {
        Tile& tl = g_world.tiles[sector][i];

        // Touch charge gentle decay below scar threshold
        if (tl.touch_charge > 0 && tl.touch_charge < 200) {
            tl.touch_charge = (tl.touch_charge > 2) ? static_cast<uint8_t>(tl.touch_charge - 2) : 0;
        }

        // Blight slowly recovers over long cycles
        if (tl.terrain() == TERRAIN_BLIGHT && simRngRange(100) < 3) {
            tl.setTerrain(TERRAIN_SOIL);
        }

        // Balanced natural resource regeneration (capped to scenic grove density)
        if (do_regen_pass && tl.bldgId() == BLDG_NONE && isWalkableTerrain(tl.terrain()) &&
            tl.terrain() != TERRAIN_BRIDGE_OPEN && tl.terrain() != TERRAIN_BLIGHT &&
            tl.terrain() != TERRAIN_SCAR && tl.terrain() != TERRAIN_PATH) {
            uint8_t tx = static_cast<uint8_t>(i % SECTOR_W);
            uint8_t ty = static_cast<uint8_t>(i / SECTOR_W);
            if (tl.resType() != RES_NONE && tl.resAmt() < 3) {
                if (simRngRange(100) < (res_regen_chance * 3)) {
                    tl.setResAmt(static_cast<uint8_t>(tl.resAmt() + 1));
                }
            } else if (tl.resType() == RES_NONE && cur_res_nodes < max_res_nodes &&
                       spawned_this_pass < 2 &&
                       !(tx >= 7 && tx <= 12 && ty >= 4 && ty <= 8) &&
                       !isBridgeGateCoord(sector, tx, ty) &&
                       simRngRange(100) < res_regen_chance) {
                uint8_t rtype = primary_res;
                if (wx == WEATHER_SURGE && simRngRange(100) < 40) rtype = RES_CIRCUIT;
                tl.setResType(rtype);
                tl.setResAmt(1);
                cur_res_nodes++;
                spawned_this_pass++;
            }
        }

        // Building passive effects
        uint8_t b = tl.bldgId();
        if (b != BLDG_NONE && tl.bldgState() != BSTATE_RUIN) {
            uint8_t owner = tl.ownerTribe();
            if (owner < MAX_TRIBES && g_world.tribes[owner].active) {
                Tribe& tr = g_world.tribes[owner];
                uint8_t boost = (tl.bldgState() == BSTATE_EMPOWERED) ? 2 : 1;
                switch (b) {
                    case BLDG_VERT_PLANTER:
                        if (simRngRange(100) < 35) {
                            tr.stockpiles[0] = clampU16(tr.stockpiles[0] + boost, 0, 999);
                        }
                        break;
                    case BLDG_RESONANCE_SPIRE:
                        if (simRngRange(100) < 12) {
                            tr.awareness = clampU8(tr.awareness + 1, 0, 100);
                        }
                        break;
                    case BLDG_DATA_OBELISK:
                    case BLDG_EDGE_OBSERVATORY:
                        if (simRngRange(100) < 18) {
                            tr.awareness = clampU8(tr.awareness + 1, 0, 100);
                        }
                        break;
                    case BLDG_BIO_ANTENNA: {
                        // Necro-Tech: heals nearby creatures + boosts awareness
                        uint8_t bx = static_cast<uint8_t>(i % SECTOR_W);
                        uint8_t by = static_cast<uint8_t>(i / SECTOR_W);
                        for (uint8_t ci = 0; ci < MAX_CREATURES; ++ci) {
                            Creature& c = g_world.creatures[ci];
                            if (c.id != 0 && c.sector == sector && c.tribe_id == owner &&
                                absDiffU8(c.x, bx) <= 3 && absDiffU8(c.y, by) <= 3) {
                                c.energy = clampU8(static_cast<int32_t>(c.energy) + 8 * boost, 0, 255);
                            }
                        }
                        if (simRngRange(100) < 20) {
                            tr.awareness = clampU8(tr.awareness + 1, 0, 100);
                        }
                        break;
                    }
                    case BLDG_CRYSTAL_ARCHIVE:
                        // Necro-Tech: protects alchemy memory & resonates across unbridged sectors
                        if (simRngRange(100) < 15) {
                            tr.awareness = clampU8(tr.awareness + 1, 0, 100);
                            if (tr.lost_alchemy_mask != 0) {
                                // Gradually reconstruct lost formulas from crystal archive
                                for (uint8_t bit = 0; bit < NUM_ALCHEMY_FORMULAS; ++bit) {
                                    if (tr.lost_alchemy_mask & (1U << bit)) {
                                        tr.lost_alchemy_mask &= static_cast<uint16_t>(~(1U << bit));
                                        tr.alchemy_mask |= static_cast<uint16_t>(1U << bit);
                                        break;
                                    }
                                }
                            }
                        }
                        break;
                    case BLDG_ALCHEMY_CRUCIBLE:
                        // Necro-Tech: passively synthesizes rare compounds & resources
                        if (simRngRange(100) < 30) {
                            uint8_t pick = static_cast<uint8_t>(simRngRange(3));
                            tr.stockpiles[pick] = clampU16(tr.stockpiles[pick] + boost, 0, 999);
                        }
                        break;
                    case BLDG_COMMUNAL_BASIN: {
                        uint8_t bx = static_cast<uint8_t>(i % SECTOR_W);
                        uint8_t by = static_cast<uint8_t>(i / SECTOR_W);
                        for (uint8_t ci = 0; ci < MAX_CREATURES; ++ci) {
                            Creature& c = g_world.creatures[ci];
                            if (c.id != 0 && c.sector == sector && c.tribe_id == owner &&
                                absDiffU8(c.x, bx) <= 2 && absDiffU8(c.y, by) <= 2) {
                                c.energy = clampU8(static_cast<int32_t>(c.energy) + 5, 0, 255);
                                c.morale = clampU8(static_cast<int32_t>(c.morale) + 4, 0, 255);
                            }
                        }
                        break;
                    }
                    default:
                        break;
                }
            }
        }
    }
}

void tickSingleCreature(Creature& c, bool full_detail) {
    if (c.tribe_id >= MAX_TRIBES || !g_world.tribes[c.tribe_id].active) {
        // Reassign lost creature to origin tribe if active, else expire cleanly
        if (c.origin_tribe < MAX_TRIBES && g_world.tribes[c.origin_tribe].active) {
            c.tribe_id = c.origin_tribe;
        } else {
            c.id = 0;
            return;
        }
    }

    Tribe& tr = g_world.tribes[c.tribe_id];
    uint8_t sec = c.sector;
    uint8_t biome = g_world.sector_biomes[sec];
    uint8_t wx = g_world.sector_weather[sec];

    if (c.age < 65535) c.age++;
    if (c.signal_timer > 0) c.signal_timer--;
    if (c.action_timer > 0) c.action_timer--;

    // Visual polish flags
    if (c.fashion_meme == FASHION_DOUBLE_HOP) c.flags |= CFLAG_DOUBLE_HOP;
    else c.flags &= static_cast<uint8_t>(~CFLAG_DOUBLE_HOP);

    if (full_detail && simRngRange(90) == 0) c.flags |= CFLAG_BLINKING;
    else c.flags &= static_cast<uint8_t>(~CFLAG_BLINKING);

    // Promote mature creatures to Elder
    if (c.age == 2200 && c.role != ROLE_ALPHA && c.role != ROLE_ENVOY && c.role != ROLE_INFILTRATOR) {
        c.role = ROLE_ELDER;
    }

    // Metabolism & Biome/LDR selective energy balance (every 8 cycles)
    if (((g_world.header.total_cycles + c.id) & 7U) == 0) {
        int32_t drain = 1 + (static_cast<int32_t>(c.genes[0]) >> 7); // 1..2
        if (wx == WEATHER_DROUGHT && c.subspecies != SUB_ARID) drain += 1;
        if (wx == WEATHER_BLOOM) drain = (drain > 1) ? (drain - 1) : 0;

        // Fungal / dark-adapted LDR interaction
        if (c.subspecies == SUB_FUNGAL || c.genes[3] < 95) {
            if (g_world.header.eclipse_active || g_world.header.ambient_light < 105) {
                drain = 0;
                c.energy = clampU8(static_cast<int32_t>(c.energy) + 3, 0, 255);
            } else if (g_world.header.ambient_light > 210) {
                drain += 1;
            }
        } else if (c.subspecies == SUB_MEADOW && biome == BIOME_MEADOW && g_world.header.ambient_light > 140) {
            drain = (drain > 1) ? (drain - 1) : 0;
        } else if (c.subspecies == SUB_CIRCUIT && wx == WEATHER_SURGE) {
            drain = 0;
            c.energy = clampU8(static_cast<int32_t>(c.energy) + 2, 0, 255);
        }

        if (c.energy > drain) c.energy = static_cast<uint8_t>(c.energy - drain);
        else c.energy = 0;
    }

    // Eat from tribal stockpile if hungry (respects TABOO_SOLAR_FAST unless starving)
    bool solar_fast = creatureHasTaboo(c, TABOO_SOLAR_FAST) &&
                      g_world.header.ambient_light > 175 &&
                      !g_world.header.eclipse_active;
    if (c.energy < 75 && tr.stockpiles[0] > 0 && (!solar_fast || c.energy < 30)) {
        tr.stockpiles[0]--;
        c.energy = clampU8(static_cast<int32_t>(c.energy) + 48, 0, 255);
        c.morale = clampU8(static_cast<int32_t>(c.morale) + 4, 0, 255);
    }

    // Check death by starvation or old age
    uint16_t max_age = static_cast<uint16_t>(4800U + static_cast<uint16_t>(c.genes[4]) * 14U);
    if (c.energy == 0 || c.age >= max_age) {
        if (tr.population > 0) tr.population--;
        tr.deaths_total++;
        gfxSpawnVisualFx(sec, c.x, c.y, VFX_DEATH);

        // Elder death can cause Alchemy formula loss if tribe has no Crystal Archive
        if (c.role == ROLE_ELDER && tr.alchemy_mask != 0 &&
            (tr.necro_mask & NECRO_CRYSTAL_ARCHIVE) == 0 && simRngRange(100) < 28) {
            for (uint8_t bit = 0; bit < NUM_ALCHEMY_FORMULAS; ++bit) {
                if (tr.alchemy_mask & (1U << bit)) {
                    tr.alchemy_mask &= static_cast<uint16_t>(~(1U << bit));
                    tr.lost_alchemy_mask |= static_cast<uint16_t>(1U << bit);
                    simLogChronicle(sec, CHRON_SCIENCE, EV_ALCHEMY_LOST, tr.id, bit, 0, 0);
                    break;
                }
            }
        }

        // If Alpha died, leave tr.alpha_id non-zero so politics_economy detects the succession crisis!
        c.id = 0;
        return;
    }

    // Plague contagion & sickness progression
    if (c.state == CSTATE_PLAGUE) {
        if (((g_world.header.total_cycles + c.id) & 3U) == 0U) {
            c.energy = (c.energy > 5) ? static_cast<uint8_t>(c.energy - 5) : 0;
            c.morale = (c.morale > 4) ? static_cast<uint8_t>(c.morale - 4) : 10;
            // Contagion to adjacent healthy citizens
            if (simRngRange(100) < 16) {
                for (uint8_t oi = 0; oi < MAX_CREATURES; ++oi) {
                    Creature& o = g_world.creatures[oi];
                    if (o.id != 0 && o.id != c.id && o.sector == sec &&
                        o.state != CSTATE_PLAGUE &&
                        absDiffU8(o.x, c.x) <= 1 && absDiffU8(o.y, c.y) <= 1) {
                        o.state = CSTATE_PLAGUE;
                        o.action_timer = 90;
                        gfxSpawnVisualFx(sec, o.x, o.y, VFX_PLAGUE);
                        break;
                    }
                }
            }
            // Bio-Antenna / Communal Basin heals nearby plague
            const Tile& here = g_world.tiles[sec][tileIndex(c.x, c.y)];
            if (here.bldgId() == BLDG_BIO_ANTENNA || c.action_timer == 0) {
                if (simRngRange(100) < 40) {
                    c.state = CSTATE_IDLE;
                }
            }
        }
    }

    // Reproduction check
    if (c.energy > 210 && c.age > 140 && c.state != CSTATE_PLAGUE && c.state != CSTATE_SLEEP && simRngRange(40) == 0) {
        tryReproduce(c, tr);
    }

    // Calm, natural movement cadence scaled by speed gene (~0.8s..1.3s per tile at 1x)
    if (c.anim_offset > 0) {
        c.anim_offset--;
        return;
    }
    uint8_t move_delay = (c.genes[1] > 180) ? 7 : ((c.genes[1] > 105) ? 9 : 12);
    if (c.state == CSTATE_PLAGUE) move_delay = 14;
    if (!full_detail) move_delay = static_cast<uint8_t>(move_delay + 2);
    c.anim_offset = move_delay;

    // Day/Night Living Routine: sleep inside shelters at night, wake at dawn!
    const bool is_night = (g_world.header.day_phase >= 204U) || (g_world.header.eclipse_active != 0U);
    if (c.state == CSTATE_SLEEP) {
        // Recover warmly while resting inside hut
        c.energy = clampU8(static_cast<int32_t>(c.energy) + 4, 0, 255);
        c.morale = clampU8(static_cast<int32_t>(c.morale) + 2, 0, 255);
        if (!is_night && (g_world.header.day_phase >= 32U || simRngRange(100) < 25)) {
            // Wake up at dawn!
            c.state = CSTATE_IDLE;
        }
        return;
    }

    // At night, tired non-guards return inside a tribal hut/shelter to sleep
    if (is_night && c.role != ROLE_SENTINEL && c.role != ROLE_INFILTRATOR &&
        c.state != CSTATE_RAID && c.state != CSTATE_FIGHT && c.state != CSTATE_RITUAL &&
        c.state != CSTATE_PLAGUE && c.state != CSTATE_FLEE &&
        (c.subspecies != SUB_FUNGAL || c.energy < 150)) {
        // Find nearest intact shelter in this sector
        uint8_t sx = 0xFF, sy = 0xFF, best_d = 255;
        for (uint8_t yy = 1; yy < SECTOR_H - 1; ++yy) {
            for (uint8_t xx = 1; xx < SECTOR_W - 1; ++xx) {
                const Tile& st = g_world.tiles[sec][tileIndex(xx, yy)];
                uint8_t bid = st.bldgId();
                if (st.ownerTribe() == c.tribe_id && st.bldgState() != BSTATE_RUIN &&
                    (bid == BLDG_SPORE_NEST || bid == BLDG_COMMUNAL_BASIN || bid == BLDG_VERT_PLANTER)) {
                    uint8_t d = static_cast<uint8_t>(absDiffU8(xx, c.x) + absDiffU8(yy, c.y));
                    if (d < best_d) { best_d = d; sx = xx; sy = yy; }
                }
            }
        }
        if (sx != 0xFF) {
            if (c.x == sx && c.y == sy) {
                c.state = CSTATE_SLEEP;
                c.tx = sx;
                c.ty = sy;
                return;
            }
            c.tx = sx;
            c.ty = sy;
            stepCreatureToward(c, c.tx, c.ty);
            if (c.x == sx && c.y == sy) c.state = CSTATE_SLEEP;
            return;
        }
    }

    // Stasis freezes movement completely
    if (c.state == CSTATE_STASIS) {
        if (c.action_timer == 0) c.state = CSTATE_IDLE;
        return;
    }

    // Respect active states driven by Politics, Warfare, Occult, or Science modules
    if (c.state == CSTATE_VOTE_YES || c.state == CSTATE_VOTE_NO ||
        c.state == CSTATE_RITUAL || c.state == CSTATE_VIGIL ||
        c.state == CSTATE_EXPERIMENT || c.state == CSTATE_GHOST_HUNT ||
        c.state == CSTATE_SMUGGLE || c.state == CSTATE_MIMIC ||
        c.state == CSTATE_TRIBUTE || c.state == CSTATE_FLEE ||
        c.state == CSTATE_FIGHT || c.state == CSTATE_RAID ||
        c.state == CSTATE_PLAGUE) {
        stepCreatureToward(c, c.tx, c.ty);
        if (c.action_timer == 0 &&
            c.state != CSTATE_MIMIC &&
            c.state != CSTATE_TRIBUTE &&
            c.state != CSTATE_RAID &&
            c.state != CSTATE_PLAGUE &&
            c.state != CSTATE_VOTE_YES &&
            c.state != CSTATE_VOTE_NO) {
            c.state = CSTATE_IDLE;
        }
        return;
    }

    // Study nearby alien/ancient ruins for Necro-Architecture
    if (simRngRange(100) < (full_detail ? 22 : 10)) {
        tryStudyNearbyRuin(c, tr);
    }

    // If carrying harvested resource, return to tribe home anchor
    if (c.carry_type >= RES_ORGANIC && c.carry_type <= RES_CIRCUIT && c.carry_amt > 0) {
        uint8_t hx = 10, hy = 6;
        findTribeAnchor(tr.id, sec, hx, hy);
        c.tx = hx;
        c.ty = hy;
        c.state = CSTATE_MOVE;
        stepCreatureToward(c, c.tx, c.ty);
        if (absDiffU8(c.x, hx) <= 1 && absDiffU8(c.y, hy) <= 1) {
            uint8_t idx = static_cast<uint8_t>(c.carry_type - 1);
            tr.stockpiles[idx] = clampU16(tr.stockpiles[idx] + c.carry_amt, 0, 999);
            c.carry_type = 0;
            c.carry_amt = 0;
            c.energy = clampU8(static_cast<int32_t>(c.energy) + 12, 0, 255);
            c.state = CSTATE_IDLE;
        }
        return;
    }

    // Building behavior
    if (c.state == CSTATE_BUILD) {
        if (c.x == c.tx && c.y == c.ty) {
            bool edge_only = false;
            uint8_t bldg = pickBuildingToConstruct(tr, sec, edge_only);
            if (bldg != BLDG_NONE && isBuildableTile(sec, c.x, c.y, edge_only)) {
                Tile& tl = g_world.tiles[sec][tileIndex(c.x, c.y)];
                tl.setBldgId(bldg);
                tl.setBldgState(BSTATE_NORMAL);
                tl.setOwnerTribe(tr.id);
                tl.setResType(RES_NONE);
                tl.setResAmt(0);
                payBuildingCost(tr, bldg);
                c.morale = clampU8(static_cast<int32_t>(c.morale) + 10, 0, 255);
            }
            c.state = CSTATE_IDLE;
        } else {
            stepCreatureToward(c, c.tx, c.ty);
        }
        return;
    }

    // Foraging behavior
    if (c.state == CSTATE_FORAGE) {
        if (c.x == c.tx && c.y == c.ty) {
            Tile& tl = g_world.tiles[sec][tileIndex(c.x, c.y)];
            if (tl.resType() != RES_NONE && tl.resAmt() > 0) {
                uint8_t rtype = tl.resType();
                tl.setResAmt(static_cast<uint8_t>(tl.resAmt() - 1));
                if (tl.resAmt() == 0) tl.setResType(RES_NONE);
                c.carry_type = rtype;
                c.carry_amt = static_cast<uint8_t>(2 + ((tr.era > 0) ? 1 : 0));
                c.energy = clampU8(static_cast<int32_t>(c.energy) + 18, 0, 255);
            }
            c.state = CSTATE_IDLE;
        } else {
            stepCreatureToward(c, c.tx, c.ty);
        }
        return;
    }

    // Decide next action from IDLE / MOVE
    if (c.x != c.tx || c.y != c.ty) {
        stepCreatureToward(c, c.tx, c.ty);
        if (c.x == c.tx && c.y == c.ty) c.state = CSTATE_IDLE;
        return;
    }

    // 1) Builder starts construction if tribe needs and can afford a building
    if ((c.role == ROLE_BUILDER || (simRngRange(100) < 12 && tr.population >= 4)) &&
        sec == tr.home_sector) {
        bool edge_only = false;
        uint8_t bldg = pickBuildingToConstruct(tr, sec, edge_only);
        uint8_t bx = 0, by = 0;
        if (bldg != BLDG_NONE && findBuildSite(tr, sec, edge_only, bx, by)) {
            c.tx = bx;
            c.ty = by;
            c.state = CSTATE_BUILD;
            return;
        }
    }

    // 2) Foraging (respects TABOO_SOLAR_FAST and TABOO_ANTI_ACCUMULATE)
    uint16_t total_stk = static_cast<uint16_t>(tr.stockpiles[0] + tr.stockpiles[1] + tr.stockpiles[2]);
    bool anti_accum = creatureHasTaboo(c, TABOO_ANTI_ACCUMULATE) && total_stk > 160;
    if ((!solar_fast || c.energy < 50) && !anti_accum &&
        (c.role == ROLE_FORAGER || c.energy < 140 || simRngRange(100) < 42)) {
        uint8_t best_x = c.x, best_y = c.y;
        uint8_t best_dist = 255;
        bool quarantine = creatureHasTaboo(c, TABOO_TOUCH_QUARANTINE);
        uint8_t samples = full_detail ? 18 : 8;
        for (uint8_t s = 0; s < samples; ++s) {
            uint8_t rx = static_cast<uint8_t>(1 + simRngRange(SECTOR_W - 2));
            uint8_t ry = static_cast<uint8_t>(1 + simRngRange(SECTOR_H - 2));
            const Tile& tl = g_world.tiles[sec][tileIndex(rx, ry)];
            if (tl.resType() != RES_NONE && tl.resAmt() > 0 && isWalkableTerrain(tl.terrain())) {
                if (quarantine && (tl.touch_charge > 45 || tl.terrain() == TERRAIN_SCAR)) continue;
                uint8_t d = static_cast<uint8_t>(absDiffU8(rx, c.x) + absDiffU8(ry, c.y));
                if (d < best_dist) {
                    best_dist = d;
                    best_x = rx;
                    best_y = ry;
                }
            }
        }
        if (best_dist < 255) {
            c.tx = best_x;
            c.ty = best_y;
            c.state = CSTATE_FORAGE;
            return;
        }
    }

    // 3) Curious / Kinetic Vow wandering (with natural cozy idle pauses)
    bool kinetic = creatureHasTaboo(c, TABOO_KINETIC_VOW);
    if (kinetic || simRngRange(100) < 28) {
        uint8_t wxp = clampU8(static_cast<int32_t>(c.x) + static_cast<int32_t>(simRngRange(7)) - 3, 1, SECTOR_W - 2);
        uint8_t wyp = clampU8(static_cast<int32_t>(c.y) + static_cast<int32_t>(simRngRange(5)) - 2, 1, SECTOR_H - 2);
        if (isWalkableTerrain(g_world.tiles[sec][tileIndex(wxp, wyp)].terrain())) {
            c.tx = wxp;
            c.ty = wyp;
            c.state = CSTATE_MOVE;
        }
    }
}

void tickMicroFauna() {
    for (uint8_t i = 0; i < MAX_FAUNA; ++i) {
        MicroFauna& f = g_world.fauna[i];
        if (!f.active) continue;

        f.anim_phase++;
        if (f.cooldown > 0) {
            f.cooldown--;
            continue;
        }
        f.cooldown = static_cast<uint8_t>(9 + simRngRange(8));

        uint8_t sec = f.sector;
        uint8_t owner = findSectorOwnerTribe(sec);

        // Locate a Symbiont Pen if tribe domesticates fauna
        bool has_pen = false;
        uint8_t pen_x = 10, pen_y = 6;
        if (owner < MAX_TRIBES && g_world.tribes[owner].active &&
            g_world.tribes[owner].fauna_stance == STANCE_DOMESTICATE) {
            for (uint16_t ti = 0; ti < SECTOR_TILES; ++ti) {
                const Tile& tl = g_world.tiles[sec][ti];
                if (tl.ownerTribe() == owner && tl.bldgId() == BLDG_SYMBIONT_PEN &&
                    tl.bldgState() != BSTATE_RUIN) {
                    has_pen = true;
                    pen_x = static_cast<uint8_t>(ti % SECTOR_W);
                    pen_y = static_cast<uint8_t>(ti / SECTOR_W);
                    break;
                }
            }
        }

        if (owner < MAX_TRIBES && g_world.tribes[owner].active) {
            Tribe& tr = g_world.tribes[owner];
            if (tr.fauna_stance == STANCE_DOMESTICATE && has_pen) {
                f.state = 1; // TamedInPen
                f.tamed_tribe_id = owner;
                // Stay clustered near the Symbiont Pen
                if (absDiffU8(f.x, pen_x) > 1 || absDiffU8(f.y, pen_y) > 1) {
                    f.tx = pen_x;
                    f.ty = pen_y;
                } else if (simRngRange(100) < 35) {
                    f.tx = clampU8(static_cast<int32_t>(pen_x) + static_cast<int32_t>(simRngRange(3)) - 1, 1, SECTOR_W - 2);
                    f.ty = clampU8(static_cast<int32_t>(pen_y) + static_cast<int32_t>(simRngRange(3)) - 1, 1, SECTOR_H - 2);
                }
                // Passive domesticated yield
                if ((f.anim_phase % 10U) == 0) {
                    uint8_t res_idx = (f.species == FAUNA_CRYSTAL_BEETLE) ? 1
                                    : (f.species == FAUNA_STATIC_WISP || f.species == FAUNA_SAND_SCAVENGER) ? 2
                                                                                                            : 0;
                    tr.stockpiles[res_idx] = clampU16(tr.stockpiles[res_idx] + 2, 0, 999);
                }
            } else if (tr.fauna_stance == STANCE_REVERE) {
                f.state = 3; // Revered
                f.tamed_tribe_id = 0xFF;
                // Boost cohesion & morale of nearby reverent believers
                for (uint8_t ci = 0; ci < MAX_CREATURES; ++ci) {
                    Creature& c = g_world.creatures[ci];
                    if (c.id != 0 && c.sector == sec && c.tribe_id == owner &&
                        absDiffU8(c.x, f.x) <= 2 && absDiffU8(c.y, f.y) <= 2) {
                        c.morale = clampU8(static_cast<int32_t>(c.morale) + 4, 0, 255);
                        if (c.cult_id < MAX_CULTS && g_world.cults[c.cult_id].active == 1) {
                            c.cult_devotion = clampU8(static_cast<int32_t>(c.cult_devotion) + 3, 0, 255);
                            g_world.cults[c.cult_id].cohesion =
                                clampU8(static_cast<int32_t>(g_world.cults[c.cult_id].cohesion) + 1, 0, 100);
                        }
                    }
                }
            } else if (tr.fauna_stance == STANCE_HUNT) {
                // Check if any hungry creature/sentinel intercepts this fauna
                f.state = 0;
                f.tamed_tribe_id = 0xFF;
                for (uint8_t ci = 0; ci < MAX_CREATURES; ++ci) {
                    Creature& c = g_world.creatures[ci];
                    if (c.id != 0 && c.sector == sec && c.tribe_id == owner) {
                        uint8_t d = static_cast<uint8_t>(absDiffU8(c.x, f.x) + absDiffU8(c.y, f.y));
                        if (d <= 1) {
                            // Harvested for emergency energy; fauna relocates & respawns in the wild
                            c.energy = clampU8(static_cast<int32_t>(c.energy) + 55, 0, 255);
                            tr.stockpiles[0] = clampU16(tr.stockpiles[0] + 5, 0, 999);
                            f.x = static_cast<uint8_t>(2 + simRngRange(SECTOR_W - 4));
                            f.y = static_cast<uint8_t>(2 + simRngRange(SECTOR_H - 4));
                            f.tx = f.x;
                            f.ty = f.y;
                            f.cooldown = 28;
                            break;
                        } else if (d <= 3) {
                            f.state = 2; // Flee
                            f.tx = clampU8(static_cast<int32_t>(f.x) + (f.x >= c.x ? 3 : -3), 1, SECTOR_W - 2);
                            f.ty = clampU8(static_cast<int32_t>(f.y) + (f.y >= c.y ? 3 : -3), 1, SECTOR_H - 2);
                        }
                    }
                }
            } else {
                f.state = 0;
                f.tamed_tribe_id = 0xFF;
            }
        } else {
            f.state = 0;
            f.tamed_tribe_id = 0xFF;
        }

        // Pick new roaming target if arrived
        if (f.x == f.tx && f.y == f.ty) {
            f.tx = clampU8(static_cast<int32_t>(f.x) + static_cast<int32_t>(simRngRange(7)) - 3, 1, SECTOR_W - 2);
            f.ty = clampU8(static_cast<int32_t>(f.y) + static_cast<int32_t>(simRngRange(5)) - 2, 1, SECTOR_H - 2);
        }

        // Single step toward target on walkable terrain
        int8_t dx = (f.tx > f.x) ? 1 : ((f.tx < f.x) ? -1 : 0);
        int8_t dy = (f.ty > f.y) ? 1 : ((f.ty < f.y) ? -1 : 0);
        int16_t nx = static_cast<int16_t>(f.x) + dx;
        int16_t ny = static_cast<int16_t>(f.y) + dy;
        if (nx >= 1 && nx < SECTOR_W - 1 && ny >= 1 && ny < SECTOR_H - 1) {
            uint8_t terr = g_world.tiles[sec][tileIndex(static_cast<uint8_t>(nx), static_cast<uint8_t>(ny))].terrain();
            if (isWalkableTerrain(terr) && terr != TERRAIN_BRIDGE_OPEN) {
                f.x = static_cast<uint8_t>(nx);
                f.y = static_cast<uint8_t>(ny);
            } else {
                f.tx = f.x;
                f.ty = f.y;
            }
        }
    }
}

void updateTribeStatsAndEras() {
    uint8_t pop_counts[MAX_TRIBES];
    uint32_t morale_sums[MAX_TRIBES];
    uint8_t sub_counts[MAX_TRIBES][5];
    memset(pop_counts, 0, sizeof(pop_counts));
    memset(morale_sums, 0, sizeof(morale_sums));
    memset(sub_counts, 0, sizeof(sub_counts));

    for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
        const Creature& c = g_world.creatures[i];
        if (c.id == 0 || c.tribe_id >= MAX_TRIBES) continue;
        // Count mimics under their true origin tribe for accurate census
        uint8_t tid = (c.flags & CFLAG_MIMIC) ? c.origin_tribe : c.tribe_id;
        if (tid >= MAX_TRIBES) continue;
        pop_counts[tid]++;
        morale_sums[tid] += c.morale;
        if (c.subspecies < 5) sub_counts[tid][c.subspecies]++;
    }

    uint8_t max_era = 0;
    for (uint8_t t = 0; t < MAX_TRIBES; ++t) {
        Tribe& tr = g_world.tribes[t];
        if (!tr.active) continue;

        tr.population = pop_counts[t];
        if (tr.population == 0) {
            simHandleTribeCollapse(t);
            continue;
        }
        tr.morale_avg = static_cast<uint8_t>(morale_sums[t] / tr.population);
        if (tr.schism_cooldown > 0) tr.schism_cooldown--;
        if (tr.touch_quarantine_timer > 0) tr.touch_quarantine_timer--;
        if (tr.last_signal_seen != 0xFF && tr.last_signal_age < 250) tr.last_signal_age++;

        // Speciation drift detection (Pillar 5)
        if (tr.population >= 4) {
            uint8_t dom_sub = s_tribe_dom_sub[t];
            uint8_t best_cnt = 0;
            for (uint8_t ss = 0; ss < 5; ++ss) {
                if (sub_counts[t][ss] > best_cnt) {
                    best_cnt = sub_counts[t][ss];
                    dom_sub = ss;
                }
            }
            if (dom_sub != s_tribe_dom_sub[t] && best_cnt * 2 > tr.population) {
                uint8_t old_sub = s_tribe_dom_sub[t];
                s_tribe_dom_sub[t] = dom_sub;
                simLogChronicle(tr.home_sector, CHRON_BIOLOGY, EV_SPECIATION_DRIFT,
                                t, old_sub, dom_sub, 0);
            }
        }

        // Periodic Fauna Stance re-evaluation (runs inside % 10 census cadence)
        if ((g_world.header.total_cycles % 160U) == static_cast<uint32_t>(t * 10U)) {
            uint8_t new_stance = tr.fauna_stance;
            if (tr.stockpiles[0] < 8) {
                new_stance = STANCE_HUNT;
            } else if (tr.primary_cult_id < MAX_CULTS &&
                       g_world.cults[tr.primary_cult_id].active == 1 &&
                       g_world.cults[tr.primary_cult_id].cohesion > 62) {
                new_stance = STANCE_REVERE;
            } else if (tr.stockpiles[0] > 20) {
                new_stance = STANCE_DOMESTICATE;
            }
            if (new_stance != tr.fauna_stance) {
                tr.fauna_stance = new_stance;
                simLogChronicle(tr.home_sector, CHRON_BIOLOGY, EV_FAUNA_STANCE,
                                t, new_stance, 0, 0);
            }
        }

        // Count active tribal buildings for Era progression
        uint8_t bldg_cnt = 0;
        for (uint16_t ti = 0; ti < SECTOR_TILES; ++ti) {
            const Tile& tl = g_world.tiles[tr.home_sector][ti];
            if (tl.ownerTribe() == t && tl.bldgId() != BLDG_NONE && tl.bldgState() != BSTATE_RUIN) {
                bldg_cnt++;
            }
        }
        uint8_t alc_cnt = popcount16(tr.alchemy_mask);

        if (tr.era < 1 && bldg_cnt >= 3 && (tr.population >= 7 || alc_cnt >= 1)) {
            tr.era = 1;
        }
        if (tr.era < 2 && bldg_cnt >= 6 && (alc_cnt >= 2 || tr.necro_mask != 0 || tr.population >= 12)) {
            tr.era = 2;
        }
        if (tr.era < 3 && tr.awareness >= 55 && (bldg_cnt >= 8 || alc_cnt >= 4 || tr.necro_mask != 0)) {
            tr.era = 3;
        }
        if (tr.era > max_era) max_era = tr.era;

        // Advanced tribes can autonomously attempt a bridge breach!
        if (tr.era >= 2 && (g_world.header.total_cycles % 220U) == static_cast<uint32_t>(t * 20U)) {
            if (simRngRange(100) < 18) {
                simTryTriggerBridgeBreach(t, tr.home_sector);
            }
        }
    }
    g_world.header.global_era = max_era;
}

const char* safeTribeName(uint16_t id) {
    if (id < MAX_TRIBES && g_world.tribes[id].name[0] != '\0') {
        return g_world.tribes[id].name;
    }
    return "Wanderers";
}

const char* safeCultName(uint16_t id) {
    if (id < MAX_CULTS && g_world.cults[id].name[0] != '\0') {
        return g_world.cults[id].name;
    }
    return "Unnamed Sect";
}

const char* subSpeciesName(uint16_t s) {
    static constexpr const char* kNames[5] = {
        "Meadow", "Arid-Shell", "Fungal-Veil", "Circuit-Core", "Crystal-Facet"
    };
    return (s < 5) ? kNames[s] : "Variant";
}

const char* faunaStanceVerb(uint16_t st) {
    switch (st) {
        case STANCE_DOMESTICATE: return "domesticate";
        case STANCE_HUNT:        return "hunt";
        case STANCE_REVERE:      return "revere";
        default:                 return "watch";
    }
}

const char* necroTechName(uint16_t mask) {
    if (mask & NECRO_BIO_ANTENNA)      return "Bio-Antenna";
    if (mask & NECRO_CRYSTAL_ARCHIVE)  return "Crystal Archive";
    if (mask & NECRO_ALCHEMY_CRUCIBLE) return "Alchemy Crucible";
    return "Archaeo-Tech";
}

const char* quorumTopicName(uint16_t topic) {
    switch (topic) {
        case 1:  return "bridge breach";
        case 2:  return "border war";
        case 3:  return "exile colony";
        case 4:  return "reform schism";
        default: return "civic motion";
    }
}

const char* fashionName(uint16_t fm) {
    static constexpr const char* kNames[8] = {
        "Plain", "Fungal Cap", "Quartz Chip", "Double-Hop",
        "Border Dots", "Antenna Fin", "Crest Plume", "Halo Mote"
    };
    return (fm < 8) ? kNames[fm] : "Ornament";
}

} // namespace

// ============================================================================
// Shared Procedural Tribe Name Generator (used by world_core & politics_economy)
// ============================================================================
void simGenerateTribeName(uint8_t biome_id, uint32_t seed_val, char out_name[16]) {
    static constexpr const char* kPre[BIOME_COUNT][8] = {
        {"Moss", "Clover", "Dew", "Fern", "Sun", "Reed", "Leaf", "Meadow"},
        {"Sili", "Trace", "Wire", "Null", "Clock", "Pulse", "Volt", "Chip"},
        {"Quartz", "Prism", "Cairn", "Shard", "Lumen", "Facet", "Gleam", "Glass"},
        {"Dune", "Ash", "Cinder", "Grit", "Silt", "Ochre", "Salt", "Mesa"},
        {"Spore", "Myco", "Gloom", "Cap", "Lichen", "Shade", "Mold", "Veil"}
    };
    static constexpr const char* kSuf[12] = {
        "kin", "veil", "folk", "cant", "ward", "born",
        "weave", "mere", "root", "spire", "drift", "herd"
    };

    uint8_t b = (biome_id < BIOME_COUNT) ? biome_id : static_cast<uint8_t>(BIOME_MEADOW);
    uint32_t s = seed_val ^ 0xA511E9B3UL;
    for (uint8_t attempt = 0; attempt < 16; ++attempt) {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        const char* pre = kPre[b][s % 8U];
        const char* suf = kSuf[(s >> 5) % 12U];
        snprintf(out_name, 16, "%s%s", pre, suf);

        bool duplicate = false;
        for (uint8_t t = 0; t < MAX_TRIBES; ++t) {
            if (g_world.tribes[t].active && strcmp(g_world.tribes[t].name, out_name) == 0) {
                duplicate = true;
                break;
            }
        }
        if (!duplicate) return;
    }
}

// ============================================================================
// Public Simulation API (src/sim/world_core.cpp)
// ============================================================================

uint32_t simRngNext() {
    if (s_rng_state == 0) s_rng_state = 0x6D2B79F5UL;
    uint32_t x = s_rng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    s_rng_state = x;
    return x;
}

uint32_t simRngRange(uint32_t max_exclusive) {
    if (max_exclusive <= 1U) return 0U;
    return simRngNext() % max_exclusive;
}

int16_t simFindFreeCreatureSlot() {
    for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
        if (g_world.creatures[i].id == 0) {
            return static_cast<int16_t>(i);
        }
    }
    return -1;
}

void simInitNewWorld(uint32_t seed, bool preserve_meta) {
    memset(&g_world, 0, sizeof(g_world));
    if (!preserve_meta) {
        memset(&g_meta, 0, sizeof(g_meta));
    }
    memset(s_tribe_dom_sub, 0, sizeof(s_tribe_dom_sub));

    s_rng_state = (seed != 0) ? seed : 0x5A17C0DEUL;
    s_next_creature_id = 1;

    g_world.header.magic = WORLD_MAGIC;
    g_world.header.version = WORLD_FORMAT_VERSION;
    g_world.header.world_seed = s_rng_state;
    g_world.header.total_cycles = 0;
    g_world.header.power_cycles = 1;
    g_world.header.bridge_mask = 0; // All 12 bridges start locked
    g_world.header.time_scale = 1;
    g_world.header.active_sector = 4; // Center Sunlit Meadow
    g_world.header.global_era = 0;
    g_world.header.ambient_light = 192;
    g_world.header.eclipse_active = 0;
    g_world.header.uplink_active = uplinkIsEnabled() ? 1 : 0;
    g_world.header.day_phase = 56; // Start in crisp sunlit morning

    // Assign the 9 sector biomes
    static constexpr uint8_t kBiomes[WORLD_SECTORS] = {
        BIOME_CIRCUIT, // 0: NW
        BIOME_CRYSTAL, // 1: North
        BIOME_CRYSTAL, // 2: NE
        BIOME_FUNGAL,  // 3: West
        BIOME_MEADOW,  // 4: Center Start (Sunlit Meadow)
        BIOME_ARID,    // 5: East
        BIOME_ARID,    // 6: SW
        BIOME_CIRCUIT, // 7: South
        BIOME_FUNGAL   // 8: SE
    };

    for (uint8_t s = 0; s < WORLD_SECTORS; ++s) {
        g_world.sector_biomes[s] = kBiomes[s];
        g_world.sector_weather[s] = WEATHER_CLEAR;
        g_world.weather_timer[s] = static_cast<uint8_t>(80 + simRngRange(120));
        generateSectorTerrain(s, kBiomes[s]);
    }
    syncAllBridgeTiles();

    // Seed procedural alchemy table for this world seed
    simInitAlchemyTable(g_world.header.world_seed);

    // Seed 5 autonomous initial tribes (leaving sectors 2, 6, 7, 8 ready for exile/colonization)
    seedInitialTribe(0, 4, 10, GOV_MYCELIAL_CONSENSUS, URBAN_ORGANIC_SPIRAL,
                     STANCE_DOMESTICATE, BLDG_SPORE_NEST, BLDG_COMMUNAL_BASIN);
    seedInitialTribe(1, 0, 6,  GOV_ALGORITHMIC_QUORUM, URBAN_ORTHOGONAL_GRID,
                     STANCE_DOMESTICATE, BLDG_ALCHEMY_BENCH, BLDG_LOGIC_TOTEM);
    seedInitialTribe(2, 1, 6,  GOV_CASTE_LATTICE,      URBAN_RING_FORTRESS,
                     STANCE_REVERE,      BLDG_MEMORY_CAIRN, BLDG_NONE);
    seedInitialTribe(3, 3, 6,  GOV_MYCELIAL_CONSENSUS, URBAN_ORGANIC_SPIRAL,
                     STANCE_REVERE,      BLDG_SPORE_NEST, BLDG_NONE);
    seedInitialTribe(4, 5, 6,  GOV_PULSE_HEGEMONY,     URBAN_HERMIT_NODES,
                     STANCE_HUNT,        BLDG_COMMUNAL_BASIN, BLDG_NONE);

    // Spawn 36 wild Micro-Fauna entities across all 9 sectors (4 per sector)
    spawnAllInitialFauna();

    simLogChronicle(4, CHRON_GENERAL, EV_WORLD_GENESIS,
                    static_cast<uint16_t>(g_world.header.world_seed & 0xFFFFU),
                    static_cast<uint16_t>((g_world.header.world_seed >> 16) & 0xFFFFU),
                    BIOME_MEADOW, 0);
}

void simTickWorld() {
    g_world.header.total_cycles++;
    if ((g_world.header.total_cycles & 3U) == 0U) {
        g_world.header.day_phase++; // Full natural day/night cycle (~102s at 1x)
    }

    if (g_world.active_signal_timer > 0) g_world.active_signal_timer--;
    if (g_world.hud_erosion_timer > 0) g_world.hud_erosion_timer--;

    // Staggered environment & building tick: 1 sector per tick (plus active sector every 4 ticks)
    uint8_t env_sec = static_cast<uint8_t>(g_world.header.total_cycles % WORLD_SECTORS);
    tickSectorEnvironmentAndBuildings(env_sec);
    if ((g_world.header.total_cycles & 3U) == 0 && env_sec != g_world.header.active_sector) {
        tickSectorEnvironmentAndBuildings(g_world.header.active_sector);
    }

    // Tick all creatures: active sector at full spatial fidelity, off-screen at synchronized macro-tick
    uint8_t act_sec = g_world.header.active_sector;
    for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
        Creature& c = g_world.creatures[i];
        if (c.id == 0) continue;
        bool full_detail = (c.sector == act_sec);
        tickSingleCreature(c, full_detail);
    }

    // Tick all 36 wild / domesticated / revered Micro-Fauna entities
    tickMicroFauna();

    // Update exact population census, morale, speciation drift, fauna stance & era progression
    if ((g_world.header.total_cycles % 10U) == 0) {
        updateTribeStatsAndEras();
    }

    // Run higher-level emergent subsystems on clean per-tick cadences
    simTickPoliticsAndEconomy();
    simTickScienceAndCulture();
    simTickOccultEngine();
    simTickObserverMeta();
}

void simTryTriggerBridgeBreach(uint8_t tribe_id, uint8_t sector_from) {
    if (tribe_id >= MAX_TRIBES || !g_world.tribes[tribe_id].active) return;
    if (sector_from >= WORLD_SECTORS) return;

    Tribe& tr = g_world.tribes[tribe_id];
    // Require meaningful Circuit/Crystal capability, high awareness, or Necro-Tech
    if (tr.stockpiles[2] < 14 && tr.stockpiles[1] < 14 &&
        tr.era < 2 && tr.awareness < 30 && tr.necro_mask == 0) {
        return;
    }

    uint8_t sx = sector_from % WORLD_GRID_DIM;
    uint8_t sy = sector_from / WORLD_GRID_DIM;
    uint8_t neighbors[4];
    uint8_t ncount = 0;
    if (sx > 0) neighbors[ncount++] = static_cast<uint8_t>(sector_from - 1);
    if (sx < 2) neighbors[ncount++] = static_cast<uint8_t>(sector_from + 1);
    if (sy > 0) neighbors[ncount++] = static_cast<uint8_t>(sector_from - WORLD_GRID_DIM);
    if (sy < 2) neighbors[ncount++] = static_cast<uint8_t>(sector_from + WORLD_GRID_DIM);

    int8_t chosen_bridge = -1;
    uint8_t chosen_dest = 0;
    for (uint8_t i = 0; i < ncount; ++i) {
        uint8_t nb = neighbors[i];
        int8_t bidx = bridgeIndexBetween(sector_from, nb);
        if (bidx >= 0 && ((g_world.header.bridge_mask & (1U << bidx)) == 0)) {
            // Prefer empty sectors when overcrowded, otherwise first available locked border
            chosen_bridge = bidx;
            chosen_dest = nb;
            if (findSectorOwnerTribe(nb) == 0xFF) break;
        }
    }

    if (chosen_bridge < 0) return;

    g_world.header.bridge_mask |= static_cast<uint16_t>(1U << chosen_bridge);
    syncAllBridgeTiles();

    if (tr.stockpiles[2] >= 10) tr.stockpiles[2] = static_cast<uint16_t>(tr.stockpiles[2] - 10);
    else if (tr.stockpiles[1] >= 10) tr.stockpiles[1] = static_cast<uint16_t>(tr.stockpiles[1] - 10);

    tr.awareness = clampU8(static_cast<int32_t>(tr.awareness) + 5, 0, 100);
    simLogChronicle(sector_from, CHRON_POLITICS, EV_BRIDGE_BREACH,
                    tribe_id, static_cast<uint16_t>(chosen_bridge), chosen_dest, 0);
    simRecordApophenia(tribe_id, TRIG_BEZEL_PROXIMITY, 14);
}

void simProcessCommand(const SimCommand& cmd) {
    switch (cmd.type) {
        case CMD_NONE:
            break;

        case CMD_SELECT_SECTOR:
            if (cmd.arg0 < WORLD_SECTORS) {
                g_world.header.active_sector = cmd.arg0;
            }
            break;

        case CMD_TOUCH_TILE:
            if (cmd.sector < WORLD_SECTORS && cmd.x < SECTOR_W && cmd.y < SECTOR_H) {
                Tile& tl = g_world.tiles[cmd.sector][tileIndex(cmd.x, cmd.y)];
                tl.touch_charge = clampU8(static_cast<int32_t>(tl.touch_charge) + 48, 0, 255);
                if (tl.touch_charge >= 200 &&
                    tl.terrain() != TERRAIN_WATER &&
                    tl.terrain() != TERRAIN_WALL &&
                    tl.terrain() != TERRAIN_BRIDGE_LOCK &&
                    tl.terrain() != TERRAIN_BRIDGE_OPEN) {
                    tl.setTerrain(TERRAIN_SCAR);
                }
                // Creatures immediately next to the glass poke scatter or react
                for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
                    Creature& c = g_world.creatures[i];
                    if (c.id != 0 && c.sector == cmd.sector &&
                        absDiffU8(c.x, cmd.x) <= 1 && absDiffU8(c.y, cmd.y) <= 1) {
                        c.tx = clampU8(static_cast<int32_t>(c.x) + (c.x >= cmd.x ? 2 : -2), 1, SECTOR_W - 2);
                        c.ty = clampU8(static_cast<int32_t>(c.y) + (c.y >= cmd.y ? 2 : -2), 1, SECTOR_H - 2);
                        c.state = CSTATE_FLEE;
                        c.action_timer = 10;
                    }
                }
                if (tl.bldgState() == BSTATE_RUIN) {
                    uint8_t owner = findSectorOwnerTribe(cmd.sector);
                    if (owner < MAX_TRIBES) {
                        simTryReviveDeadCult(owner, cmd.sector, cmd.x, cmd.y);
                    }
                }
                simOnObserverTouch(cmd.sector, cmd.x, cmd.y);
            }
            break;

        case CMD_DROP_RESOURCE:
            if (cmd.sector < WORLD_SECTORS && cmd.x < SECTOR_W && cmd.y < SECTOR_H) {
                uint8_t rtype = (cmd.arg0 >= RES_ORGANIC && cmd.arg0 <= RES_CIRCUIT)
                                    ? cmd.arg0
                                    : static_cast<uint8_t>(RES_ORGANIC);
                Tile& tl = g_world.tiles[cmd.sector][tileIndex(cmd.x, cmd.y)];
                if (isWalkableTerrain(tl.terrain()) && tl.terrain() != TERRAIN_BRIDGE_OPEN &&
                    tl.bldgId() == BLDG_NONE) {
                    tl.setResType(rtype);
                    tl.setResAmt(3);
                }
                simOnObserverDrop(cmd.sector, cmd.x, cmd.y, rtype);
            }
            break;

        case CMD_EMIT_SIGNAL:
            if (cmd.sector < WORLD_SECTORS && cmd.x < SECTOR_W && cmd.y < SECTOR_H) {
                g_world.active_signal_sector = cmd.sector;
                g_world.active_signal_id = cmd.arg0;
                g_world.active_signal_x = cmd.x;
                g_world.active_signal_y = cmd.y;
                g_world.active_signal_timer = 24;

                uint8_t owner = findSectorOwnerTribe(cmd.sector);
                if (owner < MAX_TRIBES && g_world.tribes[owner].active) {
                    g_world.tribes[owner].last_signal_seen = cmd.arg0;
                    g_world.tribes[owner].last_signal_age = 0;
                }
                for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
                    Creature& c = g_world.creatures[i];
                    if (c.id != 0 && c.sector == cmd.sector &&
                        absDiffU8(c.x, cmd.x) <= 5 && absDiffU8(c.y, cmd.y) <= 4) {
                        if (!creatureHasTaboo(c, TABOO_BORDER_SILENCE) || !isEdgeTile(c.x, c.y)) {
                            c.signal_id = cmd.arg0;
                            c.signal_timer = 14;
                        }
                    }
                }
                simOnObserverSignal(cmd.sector, cmd.x, cmd.y, cmd.arg0);
            }
            break;

        case CMD_TOGGLE_WALL:
            if (cmd.sector < WORLD_SECTORS && cmd.x < SECTOR_W && cmd.y < SECTOR_H) {
                if (isBridgeGateCoord(cmd.sector, cmd.x, cmd.y)) break;
                Tile& tl = g_world.tiles[cmd.sector][tileIndex(cmd.x, cmd.y)];
                if (tl.terrain() == TERRAIN_WALL) {
                    tl.setTerrain(defaultGroundForBiome(g_world.sector_biomes[cmd.sector]));
                    simOnObserverWall(cmd.sector, cmd.x, cmd.y, false);
                } else if (tl.terrain() != TERRAIN_WATER &&
                           tl.terrain() != TERRAIN_BRIDGE_LOCK &&
                           tl.terrain() != TERRAIN_BRIDGE_OPEN) {
                    tl.setTerrain(TERRAIN_WALL);
                    tl.setResType(RES_NONE);
                    tl.setResAmt(0);
                    tl.setBldgId(BLDG_NONE);
                    tl.setBldgState(BSTATE_NORMAL);
                    simOnObserverWall(cmd.sector, cmd.x, cmd.y, true);
                }
            }
            break;

        case CMD_TOGGLE_BRIDGE:
            if (cmd.arg0 < NUM_BRIDGES) {
                bool now_open = ((g_world.header.bridge_mask & (1U << cmd.arg0)) == 0);
                g_world.header.bridge_mask ^= static_cast<uint16_t>(1U << cmd.arg0);
                syncAllBridgeTiles();

                // Reward tribes if the Observer answered their bridge petition
                uint8_t sa = 0, sb = 0;
                bridgeEndpoints(cmd.arg0, sa, sb);
                for (uint8_t t = 0; t < MAX_TRIBES; ++t) {
                    Tribe& tr = g_world.tribes[t];
                    if (!tr.active) continue;
                    if (tr.home_sector == sa || tr.home_sector == sb) {
                        if ((now_open && tr.petition_code == PET_UNLOCK_BRIDGE) ||
                            (!now_open && tr.petition_code == PET_LOCK_BRIDGE)) {
                            tr.observer_trust = clampU8(static_cast<int32_t>(tr.observer_trust) + 12, 0, 100);
                            tr.petition_code = PET_NONE;
                            simRecordApophenia(t, TRIG_BEZEL_PROXIMITY, 20);
                        }
                    }
                }
            }
            break;

        case CMD_SET_ENVOY:
            for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
                Creature& c = g_world.creatures[i];
                if (c.id != 0 && c.id == cmd.arg16) {
                    bool already = ((c.flags & CFLAG_ENVOY) != 0);
                    // Clear other envoys in same tribe
                    for (uint8_t j = 0; j < MAX_CREATURES; ++j) {
                        if (g_world.creatures[j].id != 0 &&
                            g_world.creatures[j].tribe_id == c.tribe_id &&
                            (g_world.creatures[j].flags & CFLAG_ENVOY)) {
                            g_world.creatures[j].flags &= static_cast<uint8_t>(~CFLAG_ENVOY);
                            if (g_world.creatures[j].role == ROLE_ENVOY) {
                                g_world.creatures[j].role = ROLE_FORAGER;
                            }
                        }
                    }
                    if (!already) {
                        c.flags |= CFLAG_ENVOY;
                        c.role = ROLE_ENVOY;
                        c.signal_id = 5;
                        c.signal_timer = 18;
                        if (c.tribe_id < MAX_TRIBES && g_world.tribes[c.tribe_id].active) {
                            Tribe& tr = g_world.tribes[c.tribe_id];
                            if (tribeHasTaboo(tr, TABOO_VESSEL_REJECT)) {
                                tr.observer_fear = clampU8(static_cast<int32_t>(tr.observer_fear) + 10, 0, 100);
                                c.morale = clampU8(static_cast<int32_t>(c.morale) - 25, 0, 255);
                            } else {
                                tr.observer_dependency = clampU8(static_cast<int32_t>(tr.observer_dependency) + 8, 0, 100);
                                tr.awareness = clampU8(static_cast<int32_t>(tr.awareness) + 3, 0, 100);
                            }
                        }
                    }
                    break;
                }
            }
            break;

        case CMD_RELOCATE_CREATURE:
            if (cmd.sector < WORLD_SECTORS && cmd.x < SECTOR_W && cmd.y < SECTOR_H) {
                for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
                    Creature& c = g_world.creatures[i];
                    if (c.id != 0 && c.id == cmd.arg16) {
                        uint8_t rx = cmd.x;
                        uint8_t ry = cmd.y;
                        if (!isWalkableTerrain(g_world.tiles[cmd.sector][tileIndex(rx, ry)].terrain())) {
                            rx = 10;
                            ry = 6;
                        }
                        c.sector = cmd.sector;
                        c.x = rx;
                        c.y = ry;
                        c.tx = rx;
                        c.ty = ry;
                        c.state = CSTATE_IDLE;
                        c.action_timer = 0;
                        if (c.tribe_id < MAX_TRIBES && g_world.tribes[c.tribe_id].active) {
                            simRecordApophenia(c.tribe_id, TRIG_BEZEL_PROXIMITY, 10);
                        }
                        break;
                    }
                }
            }
            break;

        case CMD_SPAWN_FAUNA:
            if (cmd.sector < WORLD_SECTORS && cmd.x < SECTOR_W && cmd.y < SECTOR_H) {
                int16_t slot = -1;
                for (uint8_t i = 0; i < MAX_FAUNA; ++i) {
                    if (!g_world.fauna[i].active) {
                        slot = i;
                        break;
                    }
                }
                if (slot < 0) {
                    // Recycle an untamed roaming fauna slot if pool is full
                    for (uint8_t i = 0; i < MAX_FAUNA; ++i) {
                        if (g_world.fauna[i].state == 0 && g_world.fauna[i].sector != cmd.sector) {
                            slot = i;
                            break;
                        }
                    }
                    if (slot < 0) slot = 0;
                }
                MicroFauna& f = g_world.fauna[slot];
                f.active = 1;
                f.sector = cmd.sector;
                f.species = (cmd.arg0 < 5) ? cmd.arg0 : defaultFaunaForBiome(g_world.sector_biomes[cmd.sector]);
                f.x = cmd.x;
                f.y = cmd.y;
                f.tx = cmd.x;
                f.ty = cmd.y;
                f.state = 0;
                f.tamed_tribe_id = 0xFF;
                f.energy = 190;
                f.cooldown = 4;
            }
            break;

        case CMD_TRIGGER_WEATHER:
            if (cmd.sector < WORLD_SECTORS) {
                uint8_t wx = (cmd.arg0 <= WEATHER_ECLIPSE) ? cmd.arg0 : static_cast<uint8_t>(WEATHER_CLEAR);
                g_world.sector_weather[cmd.sector] = wx;
                g_world.weather_timer[cmd.sector] = 200;
            }
            break;

        case CMD_SET_TIME_SCALE: {
            uint8_t sc = cmd.arg0;
            if (sc != 0 && sc != 1 && sc != 4 && sc != 10) sc = 1;
            g_world.header.time_scale = sc;
            break;
        }

        case CMD_TOGGLE_UPLINK: {
            bool target = (cmd.arg0 == 0) ? false : ((cmd.arg0 == 1) ? true : !uplinkIsEnabled());
            uplinkSetEnabled(target);
            g_world.header.uplink_active = uplinkIsEnabled() ? 1 : 0;
            gfxShowToast(g_world.header.uplink_active ? "Uplink ON" : "Uplink OFF", 1800);
            break;
        }

        case CMD_FORCE_SLEEP: {
            bool sleep_now = (cmd.arg0 == 0) ? false : ((cmd.arg0 == 1) ? true : !hwIsScreenSleeping());
            hwSetScreenSleep(sleep_now);
            if (!sleep_now) hwRegisterActivity();
            break;
        }

        case CMD_QUICK_SAVE: {
            bool ok = false;
            if (cmd.arg0 == 0) {
                ok = storageSaveAutosave();
            } else {
                char slot_name[12];
                snprintf(slot_name, sizeof(slot_name), "quick%u", static_cast<unsigned>(cmd.arg0));
                ok = storageSaveSlot(slot_name, true);
            }
            gfxShowToast(ok ? "World saved" : "Save failed", 1800);
            break;
        }

        case CMD_QUICK_LOAD: {
            bool ok = false;
            if (cmd.arg0 == 0) {
                ok = storageLoadAutosave();
            } else {
                char slot_name[12];
                snprintf(slot_name, sizeof(slot_name), "quick%u", static_cast<unsigned>(cmd.arg0));
                ok = storageLoadSlot(slot_name);
            }
            if (ok) {
                syncAllBridgeTiles();
                resyncCreatureIdCounter();
                s_rng_state = (g_world.header.world_seed ^ g_world.header.total_cycles) | 1UL;
                gfxShowToast("Timeline restored", 1800);
            } else {
                gfxShowToast("Slot empty", 1800);
            }
            break;
        }

        case CMD_NAMED_SAVE:
            if (cmd.text[0] != '\0') {
                bool ok = storageSaveSlot(cmd.text, true);
                gfxShowToast(ok ? "Named save written" : "Save failed", 1800);
            }
            break;

        case CMD_NAMED_LOAD:
            if (cmd.text[0] != '\0') {
                bool ok = storageLoadSlot(cmd.text);
                if (ok) {
                    syncAllBridgeTiles();
                    resyncCreatureIdCounter();
                    s_rng_state = (g_world.header.world_seed ^ g_world.header.total_cycles) | 1UL;
                    gfxShowToast("Timeline loaded", 1800);
                } else {
                    gfxShowToast("Load failed", 1800);
                }
            }
            break;

        case CMD_NAMED_DELETE:
            if (cmd.text[0] != '\0') {
                bool ok = storageDeleteSlot(cmd.text);
                gfxShowToast(ok ? "Slot deleted" : "Delete failed", 1800);
            }
            break;

        case CMD_SOFT_RESET: {
            g_meta.total_extinctions++;
            storageSaveMeta();
            uint32_t new_seed = simRngNext() ^ millis() ^ (g_meta.total_extinctions * 2654435761UL);
            simInitNewWorld(new_seed, true);
            storageSaveAutosave();
            gfxShowToast("Soft reset complete", 2000);
            break;
        }

        case CMD_HARD_WIPE: {
            storageWipeMeta();
            storageDeleteSlot("quick1");
            storageDeleteSlot("quick2");
            storageDeleteSlot("quick3");
            uint32_t new_seed = simRngNext() ^ millis() ^ 0x9E3779B9UL;
            simInitNewWorld(new_seed, false);
            storageSaveAutosave();
            gfxShowToast("Hard wipe complete", 2000);
            break;
        }

        case CMD_START_CALIBRATION:
            gfxTriggerCalibrationRequest();
            break;

        case CMD_APPLY_CONFIG:
            storageSaveConfig();
            hwSetBacklight(g_config.brightness);
            if (uplinkIsEnabled()) {
                uplinkSetEnabled(false);
                uplinkSetEnabled(true);
            }
            gfxShowToast("Config applied", 1800);
            break;

        case CMD_SMITE: {
            if (cmd.sector >= WORLD_SECTORS || cmd.x >= SECTOR_W || cmd.y >= SECTOR_H) break;
            const uint8_t sec = cmd.sector;
            const uint8_t tx  = cmd.x;
            const uint8_t ty  = cmd.y;
            const uint8_t mode = cmd.arg0;
            uint8_t owner = findSectorOwnerTribe(sec);

            if (mode == SMITE_LIGHTNING) {
                gfxSpawnVisualFx(sec, tx, ty, VFX_LIGHTNING);
                Tile& tl = g_world.tiles[sec][tileIndex(tx, ty)];
                if (tl.terrain() != TERRAIN_WATER && tl.terrain() != TERRAIN_BRIDGE_LOCK &&
                    tl.terrain() != TERRAIN_BRIDGE_OPEN) {
                    tl.setTerrain(TERRAIN_SCAR);
                    tl.touch_charge = 255;
                }
                uint8_t killed = 0;
                for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
                    Creature& c = g_world.creatures[i];
                    if (c.id == 0 || c.sector != sec) continue;
                    bool hit = (cmd.arg16 != 0 && c.id == cmd.arg16) ||
                               (absDiffU8(c.x, tx) <= 1 && absDiffU8(c.y, ty) <= 1);
                    if (hit) {
                        if (c.tribe_id < MAX_TRIBES && g_world.tribes[c.tribe_id].active) {
                            Tribe& tr = g_world.tribes[c.tribe_id];
                            if (tr.population > 0) tr.population--;
                            tr.deaths_total++;
                            tr.observer_fear = clampU8(static_cast<int32_t>(tr.observer_fear) + 22, 0, 100);
                            tr.observer_trust = (tr.observer_trust > 15) ? static_cast<uint8_t>(tr.observer_trust - 15) : 0;
                            tr.awareness = clampU8(static_cast<int32_t>(tr.awareness) + 4, 0, 100);
                            simRecordApophenia(c.tribe_id, TRIG_TOUCH_SCAR, -30);
                        }
                        gfxSpawnVisualFx(sec, c.x, c.y, VFX_DEATH);
                        c.id = 0;
                        killed++;
                    } else if (absDiffU8(c.x, tx) <= 4 && absDiffU8(c.y, ty) <= 4) {
                        c.state = CSTATE_FLEE;
                        c.action_timer = 18;
                        c.tx = clampU8(static_cast<int32_t>(c.x) + (c.x >= tx ? 3 : -3), 1, SECTOR_W - 2);
                        c.ty = clampU8(static_cast<int32_t>(c.y) + (c.y >= ty ? 3 : -3), 1, SECTOR_H - 2);
                    }
                }
                if (g_meta.global_observer_reputation > -95) g_meta.global_observer_reputation -= 5;
                gfxShowToast(killed > 0 ? "LIGHTNING STRIKE!" : "LIGHTNING SCORCHED", 1500);
            } else if (mode == SMITE_PLAGUE) {
                gfxSpawnVisualFx(sec, tx, ty, VFX_PLAGUE);
                Tile& tl = g_world.tiles[sec][tileIndex(tx, ty)];
                if (isWalkableTerrain(tl.terrain()) && tl.terrain() != TERRAIN_BRIDGE_OPEN) {
                    tl.setTerrain(TERRAIN_BLIGHT);
                }
                uint8_t infected = 0;
                for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
                    Creature& c = g_world.creatures[i];
                    if (c.id == 0 || c.sector != sec) continue;
                    bool hit = (cmd.arg16 != 0 && c.id == cmd.arg16) ||
                               (absDiffU8(c.x, tx) <= 2 && absDiffU8(c.y, ty) <= 2);
                    if (hit) {
                        c.state = CSTATE_PLAGUE;
                        c.action_timer = 100;
                        infected++;
                        if (infected >= 3 && cmd.arg16 == 0) break;
                    }
                }
                if (owner < MAX_TRIBES && g_world.tribes[owner].active) {
                    g_world.tribes[owner].observer_fear = clampU8(static_cast<int32_t>(g_world.tribes[owner].observer_fear) + 14, 0, 100);
                    simRecordApophenia(owner, TRIG_TOUCH_SCAR, -24);
                }
                gfxShowToast(infected > 0 ? "PLAGUE UNLEASHED!" : "BLIGHT SPREAD", 1500);
            } else if (mode == SMITE_METEOR) {
                gfxSpawnVisualFx(sec, tx, ty, VFX_METEOR);
                for (int8_t dy = -1; dy <= 1; ++dy) {
                    for (int8_t dx = -1; dx <= 1; ++dx) {
                        int16_t nx = static_cast<int16_t>(tx) + dx;
                        int16_t ny = static_cast<int16_t>(ty) + dy;
                        if (nx < 0 || nx >= SECTOR_W || ny < 0 || ny >= SECTOR_H) continue;
                        Tile& t = g_world.tiles[sec][tileIndex(static_cast<uint8_t>(nx), static_cast<uint8_t>(ny))];
                        if (t.bldgId() != BLDG_NONE && t.bldgState() != BSTATE_RUIN) {
                            t.setBldgState(BSTATE_RUIN);
                        }
                        if (t.terrain() != TERRAIN_WATER && t.terrain() != TERRAIN_BRIDGE_LOCK &&
                            t.terrain() != TERRAIN_BRIDGE_OPEN) {
                            t.setTerrain((dx == 0 && dy == 0) ? TERRAIN_SCAR : TERRAIN_RUIN_FLOOR);
                            t.setResType(RES_NONE);
                            t.setResAmt(0);
                            t.touch_charge = 220;
                        }
                    }
                }
                for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
                    Creature& c = g_world.creatures[i];
                    if (c.id == 0 || c.sector != sec) continue;
                    uint8_t dist = static_cast<uint8_t>(absDiffU8(c.x, tx) + absDiffU8(c.y, ty));
                    if (dist <= 2) {
                        if (c.tribe_id < MAX_TRIBES && g_world.tribes[c.tribe_id].active) {
                            if (g_world.tribes[c.tribe_id].population > 0) g_world.tribes[c.tribe_id].population--;
                            g_world.tribes[c.tribe_id].deaths_total++;
                            g_world.tribes[c.tribe_id].observer_fear = clampU8(static_cast<int32_t>(g_world.tribes[c.tribe_id].observer_fear) + 28, 0, 100);
                        }
                        gfxSpawnVisualFx(sec, c.x, c.y, VFX_DEATH);
                        c.id = 0;
                    } else if (dist <= 5) {
                        c.state = CSTATE_FLEE;
                        c.action_timer = 24;
                        c.tx = clampU8(static_cast<int32_t>(c.x) + (c.x >= tx ? 4 : -4), 1, SECTOR_W - 2);
                        c.ty = clampU8(static_cast<int32_t>(c.y) + (c.y >= ty ? 4 : -4), 1, SECTOR_H - 2);
                    }
                }
                if (g_meta.global_observer_reputation > -90) g_meta.global_observer_reputation -= 10;
                gfxShowToast("METEOR IMPACT!", 1600);
            } else if (mode == SMITE_ERASE) {
                // Uncanny simulation-theory deletion: erases entity or building and plants a ghost anomaly
                gfxSpawnVisualFx(sec, tx, ty, VFX_ERASE);
                bool erased_entity = false;
                for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
                    Creature& c = g_world.creatures[i];
                    if (c.id == 0 || c.sector != sec) continue;
                    bool hit = (cmd.arg16 != 0 && c.id == cmd.arg16) ||
                               (cmd.arg16 == 0 && absDiffU8(c.x, tx) <= 1 && absDiffU8(c.y, ty) <= 1);
                    if (hit) {
                        if (c.tribe_id < MAX_TRIBES && g_world.tribes[c.tribe_id].active) {
                            Tribe& tr = g_world.tribes[c.tribe_id];
                            if (tr.population > 0) tr.population--;
                            tr.deaths_total++;
                            tr.awareness = clampU8(static_cast<int32_t>(tr.awareness) + 10, 0, 100);
                            tr.observer_fear = clampU8(static_cast<int32_t>(tr.observer_fear) + 18, 0, 100);
                            simRecordApophenia(c.tribe_id, TRIG_NVS_REWIND, -26);
                        }
                        c.id = 0;
                        erased_entity = true;
                        break;
                    }
                }
                Tile& tl = g_world.tiles[sec][tileIndex(tx, ty)];
                if (!erased_entity && tl.bldgId() != BLDG_NONE) {
                    // Record erased structure into NVS ghost memory!
                    for (uint8_t g = 0; g < MAX_GHOSTS; ++g) {
                        if (!g_meta.ghost_coords[g].active || g == MAX_GHOSTS - 1) {
                            g_meta.ghost_coords[g].active = 1;
                            g_meta.ghost_coords[g].sector = sec;
                            g_meta.ghost_coords[g].x = tx;
                            g_meta.ghost_coords[g].y = ty;
                            g_meta.ghost_coords[g].bldg_id = tl.bldgId();
                            g_meta.ghost_coords[g].tribe_id = tl.ownerTribe();
                            g_meta.ghost_coords[g].lost_cycle = static_cast<uint16_t>(g_world.header.total_cycles & 0xFFFFU);
                            break;
                        }
                    }
                    tl.setBldgId(BLDG_NONE);
                    tl.setBldgState(BSTATE_NORMAL);
                    storageSaveMeta();
                }
                if (tl.terrain() != TERRAIN_BRIDGE_LOCK && tl.terrain() != TERRAIN_BRIDGE_OPEN) {
                    tl.setTerrain(TERRAIN_ANOMALY);
                }
                gfxShowToast(erased_entity ? "ENTITY DELETED" : "TILE NULLIFIED", 1600);
            } else if (mode == SMITE_PROVOKE_WAR) {
                if (owner < MAX_TRIBES && g_world.tribes[owner].active) {
                    // Find nearest other active tribe, open bridge if adjacent, ignite war!
                    uint8_t enemy = 0xFF;
                    for (uint8_t t = 0; t < MAX_TRIBES; ++t) {
                        if (t != owner && g_world.tribes[t].active) {
                            int8_t b = bridgeIndexBetween(sec, g_world.tribes[t].home_sector);
                            if (b >= 0) {
                                enemy = t;
                                g_world.header.bridge_mask |= static_cast<uint16_t>(1U << b);
                                syncAllBridgeTiles();
                                break;
                            }
                            if (enemy == 0xFF) enemy = t;
                        }
                    }
                    if (enemy < MAX_TRIBES) {
                        g_world.tribes[owner].diplomacy[enemy] = -90;
                        g_world.tribes[enemy].diplomacy[owner] = -90;
                        // Mobilize sentinels into a warband immediately
                        uint8_t rallied = 0;
                        for (uint8_t i = 0; i < MAX_CREATURES && rallied < 3; ++i) {
                            Creature& c = g_world.creatures[i];
                            if (c.id != 0 && c.tribe_id == owner && c.sector == sec &&
                                (c.flags & (CFLAG_ALPHA | CFLAG_ENVOY)) == 0) {
                                c.role = ROLE_SENTINEL;
                                c.state = CSTATE_RAID;
                                c.action_timer = 140;
                                rallied++;
                            }
                        }
                        gfxSpawnVisualFx(sec, tx, ty, VFX_CLASH);
                        gfxShowToast("WAR DECLARED!", 1800);
                    }
                }
            } else if (mode == SMITE_HEAL_BLESS) {
                gfxSpawnVisualFx(sec, tx, ty, VFX_BLESS);
                for (int8_t dy = -1; dy <= 1; ++dy) {
                    for (int8_t dx = -1; dx <= 1; ++dx) {
                        int16_t nx = static_cast<int16_t>(tx) + dx;
                        int16_t ny = static_cast<int16_t>(ty) + dy;
                        if (nx >= 0 && nx < SECTOR_W && ny >= 0 && ny < SECTOR_H) {
                            Tile& t = g_world.tiles[sec][tileIndex(static_cast<uint8_t>(nx), static_cast<uint8_t>(ny))];
                            if (t.terrain() == TERRAIN_BLIGHT) t.setTerrain(TERRAIN_GRASS);
                        }
                    }
                }
                for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
                    Creature& c = g_world.creatures[i];
                    if (c.id != 0 && c.sector == sec && absDiffU8(c.x, tx) <= 3 && absDiffU8(c.y, ty) <= 3) {
                        if (c.state == CSTATE_PLAGUE) c.state = CSTATE_IDLE;
                        c.energy = 245;
                        c.morale = 235;
                    }
                }
                if (owner < MAX_TRIBES && g_world.tribes[owner].active) {
                    g_world.tribes[owner].observer_trust = clampU8(static_cast<int32_t>(g_world.tribes[owner].observer_trust) + 12, 0, 100);
                    g_world.tribes[owner].observer_fear = (g_world.tribes[owner].observer_fear > 8) ? static_cast<uint8_t>(g_world.tribes[owner].observer_fear - 8) : 0;
                }
                if (g_meta.global_observer_reputation < 95) g_meta.global_observer_reputation += 4;
                gfxShowToast("AREA BLESSED & HEALED", 1500);
            } else if (mode == SMITE_SPAWN_SETTLER) {
                uint8_t tid = owner;
                if (tid >= MAX_TRIBES) {
                    // Found a fresh tribe in an empty sector!
                    for (uint8_t t = 0; t < MAX_TRIBES; ++t) {
                        if (!g_world.tribes[t].active) {
                            seedInitialTribe(t, sec, 4, GOV_MYCELIAL_CONSENSUS,
                                             static_cast<uint8_t>(simRngRange(4)),
                                             STANCE_DOMESTICATE, BLDG_SPORE_NEST, BLDG_NONE);
                            tid = t;
                            break;
                        }
                    }
                    gfxSpawnVisualFx(sec, tx, ty, VFX_BLESS);
                    gfxShowToast("NEW SETTLEMENT!", 1600);
                } else {
                    static constexpr uint8_t kSpawnRoles[5] = {
                        ROLE_FORAGER, ROLE_BUILDER, ROLE_TINKERER, ROLE_SENTINEL, ROLE_MYSTIC
                    };
                    spawnInitialCreature(tid, sec, kSpawnRoles[simRngRange(5)], tx, ty);
                    gfxSpawnVisualFx(sec, tx, ty, VFX_BLESS);
                    gfxShowToast("SETTLER SPAWNED", 1400);
                }
            } else if (mode == SMITE_FORCE_PEACE) {
                if (owner < MAX_TRIBES && g_world.tribes[owner].active) {
                    for (uint8_t t = 0; t < MAX_TRIBES; ++t) {
                        if (t != owner && g_world.tribes[t].active) {
                            g_world.tribes[owner].diplomacy[t] = 55;
                            g_world.tribes[t].diplomacy[owner] = 55;
                        }
                    }
                    for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
                        Creature& c = g_world.creatures[i];
                        if (c.id != 0 && (c.state == CSTATE_RAID || c.state == CSTATE_FIGHT) &&
                            (c.tribe_id == owner || c.sector == sec)) {
                            c.state = CSTATE_IDLE;
                        }
                    }
                    gfxSpawnVisualFx(sec, tx, ty, VFX_BLESS);
                    gfxShowToast("PEACE BROKERED", 1600);
                }
            }
            break;
        }

        case CMD_SET_DIPLOMACY: {
            uint8_t a = cmd.arg0;
            uint8_t b = cmd.arg1;
            if (a < MAX_TRIBES && b < MAX_TRIBES && a != b &&
                g_world.tribes[a].active && g_world.tribes[b].active) {
                if (cmd.x != 0) {
                    // Declare war + unlock connecting bridge if adjacent + rally raiders
                    g_world.tribes[a].diplomacy[b] = -90;
                    g_world.tribes[b].diplomacy[a] = -90;
                    int8_t br = bridgeIndexBetween(g_world.tribes[a].home_sector, g_world.tribes[b].home_sector);
                    if (br >= 0) {
                        g_world.header.bridge_mask |= static_cast<uint16_t>(1U << br);
                        syncAllBridgeTiles();
                    }
                    uint8_t rallied = 0;
                    for (uint8_t i = 0; i < MAX_CREATURES && rallied < 3; ++i) {
                        Creature& c = g_world.creatures[i];
                        if (c.id != 0 && c.tribe_id == a && c.sector == g_world.tribes[a].home_sector &&
                            (c.flags & (CFLAG_ALPHA | CFLAG_ENVOY)) == 0) {
                            c.role = ROLE_SENTINEL;
                            c.state = CSTATE_RAID;
                            c.action_timer = 150;
                            rallied++;
                        }
                    }
                    gfxShowToast("WAR DECLARED!", 1600);
                } else {
                    // Force peace
                    g_world.tribes[a].diplomacy[b] = 60;
                    g_world.tribes[b].diplomacy[a] = 60;
                    for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
                        Creature& c = g_world.creatures[i];
                        if (c.id != 0 && (c.tribe_id == a || c.tribe_id == b) &&
                            (c.state == CSTATE_RAID || c.state == CSTATE_FIGHT)) {
                            c.state = CSTATE_IDLE;
                        }
                    }
                    gfxShowToast("TRUCE SIGNED", 1600);
                }
            }
            break;
        }

        default:
            break;
    }
}

void simLogChronicle(uint8_t sector, ChronicleCategory cat, ChronicleEventCode code,
                     uint16_t arg1, uint16_t arg2, uint16_t arg3, uint16_t arg4) {
    ChronicleEvent ev;
    ev.cycle = g_world.header.total_cycles;
    ev.sector = sector;
    ev.category = static_cast<uint8_t>(cat);
    ev.event_code = static_cast<uint16_t>(code);
    ev.arg1 = arg1;
    ev.arg2 = arg2;
    ev.arg3 = arg3;
    ev.arg4 = arg4;

    g_world.chronicles[g_world.chronicle_head] = ev;
    g_world.chronicle_head = static_cast<uint8_t>((g_world.chronicle_head + 1U) % MAX_CHRONICLES);
    if (g_world.chronicle_count < MAX_CHRONICLES) {
        g_world.chronicle_count++;
    }

    if (storageIsSdPresent()) {
        storageAppendChronicleToSd(ev);
    }
}

void simFormatChronicleLine(const ChronicleEvent& ev, char* out_buf, size_t out_len) {
    if (out_buf == nullptr || out_len == 0) return;

    switch (static_cast<ChronicleEventCode>(ev.event_code)) {
        case EV_WORLD_GENESIS: {
            uint32_t full_seed = static_cast<uint32_t>(ev.arg1) | (static_cast<uint32_t>(ev.arg2) << 16);
            snprintf(out_buf, out_len, "World genesis %08lX in %s",
                     static_cast<unsigned long>(full_seed),
                     simGetBiomeName(static_cast<uint8_t>(ev.arg3)));
            break;
        }
        case EV_ALCHEMY_DISCOVERED:
            snprintf(out_buf, out_len, "%s discovered %s",
                     safeTribeName(ev.arg1), simGetAlchemyName(static_cast<uint8_t>(ev.arg2)));
            break;
        case EV_ALCHEMY_BLIGHT:
            snprintf(out_buf, out_len, "%s alchemy mishap blighted S%u soil",
                     safeTribeName(ev.arg1), static_cast<unsigned>(ev.sector));
            break;
        case EV_ALCHEMY_LOST:
            snprintf(out_buf, out_len, "%s lost %s as elders faded",
                     safeTribeName(ev.arg1), simGetAlchemyName(static_cast<uint8_t>(ev.arg2)));
            break;
        case EV_NECRO_UNLOCKED:
            snprintf(out_buf, out_len, "%s unlocked %s from mossy ruins",
                     safeTribeName(ev.arg1), necroTechName(ev.arg2));
            break;
        case EV_GOV_SHIFT:
            snprintf(out_buf, out_len, "%s adopted %s",
                     safeTribeName(ev.arg1), simGetGovernanceName(static_cast<uint8_t>(ev.arg2)));
            break;
        case EV_ALPHA_SUCCESSION:
            snprintf(out_buf, out_len, "%s entered an Alpha succession crisis",
                     safeTribeName(ev.arg1));
            break;
        case EV_QUORUM_VOTE:
            snprintf(out_buf, out_len, "%s quorum voted %s on %s (%u-%u)",
                     safeTribeName(ev.arg1),
                     (ev.arg3 > ev.arg4) ? "YES" : "NO",
                     quorumTopicName(ev.arg2),
                     static_cast<unsigned>(ev.arg3),
                     static_cast<unsigned>(ev.arg4));
            break;
        case EV_CARAVAN_ROUTE:
            snprintf(out_buf, out_len, "%s and %s opened a barter route",
                     safeTribeName(ev.arg1), safeTribeName(ev.arg2));
            break;
        case EV_BORDER_SMUGGLE:
            snprintf(out_buf, out_len, "%s smuggled goods past locked gate to %s",
                     safeTribeName(ev.arg1), safeTribeName(ev.arg2));
            break;
        case EV_MIMIC_DETECTED:
            snprintf(out_buf, out_len, "%s exposed a mimic spy from %s",
                     safeTribeName(ev.arg1), safeTribeName(ev.arg2));
            break;
        case EV_TRIBUTE_VASSAL:
            snprintf(out_buf, out_len, "%s became tributary vassal to %s",
                     safeTribeName(ev.arg1), safeTribeName(ev.arg2));
            break;
        case EV_VASSAL_REBEL:
            snprintf(out_buf, out_len, "%s rebelled against overlord %s",
                     safeTribeName(ev.arg1), safeTribeName(ev.arg2));
            break;
        case EV_EXILE_COLONY:
            snprintf(out_buf, out_len, "%s pioneers founded %s in S%u",
                     safeTribeName(ev.arg1), safeTribeName(ev.arg2),
                     static_cast<unsigned>(ev.sector));
            break;
        case EV_SPECIATION_DRIFT:
            snprintf(out_buf, out_len, "%s drifted into %s lineage",
                     safeTribeName(ev.arg1), subSpeciesName(ev.arg3));
            break;
        case EV_FAUNA_STANCE:
            snprintf(out_buf, out_len, "%s chose to %s wild fauna",
                     safeTribeName(ev.arg1), faunaStanceVerb(ev.arg2));
            break;
        case EV_CULT_FOUNDED:
            snprintf(out_buf, out_len, "%s birthed cult: %s",
                     safeTribeName(ev.arg1), safeCultName(ev.arg2));
            break;
        case EV_CULT_SCHISM:
            snprintf(out_buf, out_len, "Schism split %s into %s",
                     safeCultName(ev.arg1), safeCultName(ev.arg2));
            break;
        case EV_CULT_SYNCRETISM:
            snprintf(out_buf, out_len, "Syncretic fusion forged %s",
                     safeCultName(ev.arg1));
            break;
        case EV_CULT_REVIVED:
            snprintf(out_buf, out_len, "%s revived extinct %s",
                     safeTribeName(ev.arg1), safeCultName(ev.arg2));
            break;
        case EV_LEY_LINE_MANIFEST:
            snprintf(out_buf, out_len, "%s aligned a glowing ley line in S%u",
                     safeCultName(ev.arg1), static_cast<unsigned>(ev.sector));
            break;
        case EV_REALITY_BLEED:
            snprintf(out_buf, out_len, "Reality bled across S%u under %s",
                     static_cast<unsigned>(ev.sector), safeCultName(ev.arg1));
            break;
        case EV_MONUMENT_ERECTED:
            snprintf(out_buf, out_len, "%s raised a living monument in S%u",
                     safeTribeName(ev.arg1), static_cast<unsigned>(ev.sector));
            break;
        case EV_FASHION_VIRAL:
            snprintf(out_buf, out_len, "%s trend swept %s",
                     fashionName(ev.arg2), safeTribeName(ev.arg1));
            break;
        case EV_OBSERVER_RUMOR:
            snprintf(out_buf, out_len, "%s named the Sky %s",
                     safeTribeName(ev.arg1), simGetArchetypeName(static_cast<uint8_t>(ev.arg2)));
            break;
        case EV_SIGNAL_BOUND:
            snprintf(out_buf, out_len, "%s bound Signal #%u to dialect",
                     safeTribeName(ev.arg1), static_cast<unsigned>(ev.arg2));
            break;
        case EV_ECLIPSE_RITUAL:
            snprintf(out_buf, out_len, "%s held an eclipse nocturne in S%u",
                     safeTribeName(ev.arg1), static_cast<unsigned>(ev.sector));
            break;
        case EV_DEJA_VU_ANOMALY:
            snprintf(out_buf, out_len, "Deja vu rippled in S%u (rewind #%u)",
                     static_cast<unsigned>(ev.sector), static_cast<unsigned>(ev.arg1));
            break;
        case EV_BRIDGE_BREACH:
            snprintf(out_buf, out_len, "%s breached bridge #%u to S%u",
                     safeTribeName(ev.arg1), static_cast<unsigned>(ev.arg2),
                     static_cast<unsigned>(ev.arg3));
            break;
        case EV_TRIBE_COLLAPSE:
            snprintf(out_buf, out_len, "%s collapsed; mossy ruins mark S%u",
                     safeTribeName(ev.arg1), static_cast<unsigned>(ev.sector));
            break;
        case EV_UPLINK_PETITION:
            snprintf(out_buf, out_len, "%s sent an uplink petition",
                     safeTribeName(ev.arg1));
            break;
        case EV_ESCHATOLOGY_REACHED:
            snprintf(out_buf, out_len, "%s fulfilled %s",
                     safeCultName(ev.arg1), simGetEschatologyName(static_cast<uint8_t>(ev.arg2)));
            break;
        default:
            snprintf(out_buf, out_len, "Cycle %lu event #%u in S%u",
                     static_cast<unsigned long>(ev.cycle),
                     static_cast<unsigned>(ev.event_code),
                     static_cast<unsigned>(ev.sector));
            break;
    }
}
