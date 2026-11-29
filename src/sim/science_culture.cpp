// NULLGARDEN - Science, Experimental Alchemy, Urban Morphology & Memetic Culture
// Pillar 1: Experimental Proto-Science & Material Alchemy
// Pillar 3: Autonomous Art, Urban Morphology & Viral Memetic Fashion
// Strictly zero dynamic allocation inside simulation ticks.

#include "sim_api.h"
#include <stdint.h>
#include <stddef.h>

namespace {

constexpr uint8_t kAlchemyCount = NUM_ALCHEMY_FORMULAS;

static const char* const kAlchemyNames[kAlchemyCount] = {
    "Myco-Glass",
    "Phase-Ink",
    "Thermal Spores",
    "Conductive Quartz",
    "Memory Alloy",
    "Lumen Resin",
    "Static Amber",
    "Echo Salt",
    "Vitrified Ash",
    "Null-Mercury",
    "Spore-Solder",
    "Prism Gel",
    "Cairn Mortar",
    "Bio-Phosphor",
    "Drift-Carbon",
    "Aether Flux"
};

static const char* const kGovernanceNames[6] = {
    "Mycelial Consensus",
    "Pulse Hegemony",
    "Algorithmic Quorum",
    "Caste Lattice",
    "Tributary Hegemony",
    "Nomadic Packs"
};

static const char* const kBiomeNames[BIOME_COUNT] = {
    "Meadow",
    "Circuit",
    "Crystal",
    "Arid",
    "Fungal"
};

inline uint32_t localXorshift32(uint32_t& state) {
    state ^= (state << 13);
    state ^= (state >> 17);
    state ^= (state << 5);
    return state;
}

inline uint8_t clampU8Add(uint8_t val, uint8_t add, uint8_t hi) {
    uint16_t sum = static_cast<uint16_t>(val) + add;
    return (sum > hi) ? hi : static_cast<uint8_t>(sum);
}

inline uint8_t clampU8Sub(uint8_t val, uint8_t sub) {
    return (val > sub) ? static_cast<uint8_t>(val - sub) : 0;
}

inline uint8_t absDiffU8(uint8_t a, uint8_t b) {
    return (a >= b) ? static_cast<uint8_t>(a - b) : static_cast<uint8_t>(b - a);
}

inline bool hasAlchemy(const Tribe& t, uint8_t formula_idx) {
    return (formula_idx < kAlchemyCount) && ((t.alchemy_mask & (1U << formula_idx)) != 0);
}

// Determine which of the 16 raw field combinations are inherently volatile in this universe.
// Controlled laboratory benches/crucibles can stabilize even raw-volatile pairs.
bool isRawVolatileSlot(uint32_t world_seed, uint8_t slot) {
    uint32_t s = (world_seed ^ 0x51C3A729UL) | 1UL;
    uint16_t volatile_mask = 0;
    for (uint8_t k = 0; k < 5; ++k) {
        volatile_mask |= static_cast<uint16_t>(1U << (localXorshift32(s) & 0x0F));
    }
    return (volatile_mask & (1U << (slot & 0x0F))) != 0;
}

// Map creature carry_type (1..4) to reagent index (0..3), or 0xFF if carrying nothing usable.
uint8_t reagentFromCarry(uint8_t carry_type) {
    if (carry_type >= 1 && carry_type <= 4) {
        return static_cast<uint8_t>(carry_type - 1);
    }
    return 0xFF;
}

// Map tile substrate to reagent B index (0..3), or 0xFF if inert.
uint8_t substrateFromTile(const Tile& tile) {
    uint8_t terr = tile.terrain();
    uint8_t res  = tile.resType();
    uint8_t bst  = tile.bldgState();

    if (terr == TERRAIN_SCAR || terr == TERRAIN_ANOMALY ||
        terr == TERRAIN_RUIN_FLOOR || bst == BSTATE_RUIN) {
        return 3;
    }
    if (res == RES_ORGANIC || terr == TERRAIN_MYCELIUM || terr == TERRAIN_GRASS) {
        return 0;
    }
    if (res == RES_CRYSTAL || terr == TERRAIN_STONE) {
        return 1;
    }
    if (res == RES_CIRCUIT || terr == TERRAIN_CIRCUIT_PAD) {
        return 2;
    }
    return 0xFF;
}

bool isLabBuilding(uint8_t bldg_id, uint8_t bldg_state) {
    if (bldg_state == BSTATE_RUIN) return false;
    return (bldg_id == BLDG_ALCHEMY_BENCH || bldg_id == BLDG_ALCHEMY_CRUCIBLE);
}

bool isArchiveBuilding(uint8_t bldg_id, uint8_t bldg_state) {
    if (bldg_state == BSTATE_RUIN) return false;
    return (bldg_id == BLDG_MEMORY_CAIRN ||
            bldg_id == BLDG_ALCHEMY_BENCH ||
            bldg_id == BLDG_CRYSTAL_ARCHIVE);
}

bool isGroundPaveable(const Tile& tile) {
    if (tile.bldgId() != BLDG_NONE) return false;
    uint8_t terr = tile.terrain();
    return (terr == TERRAIN_SOIL ||
            terr == TERRAIN_GRASS ||
            terr == TERRAIN_SAND ||
            terr == TERRAIN_MYCELIUM ||
            terr == TERRAIN_CIRCUIT_PAD);
}

uint8_t nativeBiomeTerrain(uint8_t biome) {
    switch (biome) {
        case BIOME_MEADOW:  return TERRAIN_GRASS;
        case BIOME_CIRCUIT: return TERRAIN_CIRCUIT_PAD;
        case BIOME_CRYSTAL: return TERRAIN_STONE;
        case BIOME_ARID:    return TERRAIN_SAND;
        case BIOME_FUNGAL:  return TERRAIN_MYCELIUM;
        default:            return TERRAIN_SOIL;
    }
}

bool hasNearbyLab(uint8_t sector, uint8_t x, uint8_t y) {
    int8_t y0 = (y > 0) ? static_cast<int8_t>(y - 1) : 0;
    int8_t y1 = (y + 1 < SECTOR_H) ? static_cast<int8_t>(y + 1) : static_cast<int8_t>(SECTOR_H - 1);
    int8_t x0 = (x > 0) ? static_cast<int8_t>(x - 1) : 0;
    int8_t x1 = (x + 1 < SECTOR_W) ? static_cast<int8_t>(x + 1) : static_cast<int8_t>(SECTOR_W - 1);
    for (int8_t ny = y0; ny <= y1; ++ny) {
        for (int8_t nx = x0; nx <= x1; ++nx) {
            const Tile& t = g_world.tiles[sector][tileIndex(static_cast<uint8_t>(nx), static_cast<uint8_t>(ny))];
            if (isLabBuilding(t.bldgId(), t.bldgState())) {
                return true;
            }
        }
    }
    return false;
}

void empowerAdjacentBuilding(uint8_t sector, uint8_t x, uint8_t y, uint8_t tribe_id) {
    int8_t y0 = (y > 1) ? static_cast<int8_t>(y - 2) : 0;
    int8_t y1 = (y + 2 < SECTOR_H) ? static_cast<int8_t>(y + 2) : static_cast<int8_t>(SECTOR_H - 1);
    int8_t x0 = (x > 1) ? static_cast<int8_t>(x - 2) : 0;
    int8_t x1 = (x + 2 < SECTOR_W) ? static_cast<int8_t>(x + 2) : static_cast<int8_t>(SECTOR_W - 1);
    for (int8_t ny = y0; ny <= y1; ++ny) {
        for (int8_t nx = x0; nx <= x1; ++nx) {
            Tile& t = g_world.tiles[sector][tileIndex(static_cast<uint8_t>(nx), static_cast<uint8_t>(ny))];
            if (t.bldgId() != BLDG_NONE &&
                t.bldgState() == BSTATE_NORMAL &&
                (t.ownerTribe() == tribe_id || t.ownerTribe() == 15)) {
                t.setBldgState(BSTATE_EMPOWERED);
                return;
            }
        }
    }
}

void applyScienceOccultFriction(Creature& c, Tribe& t, const Tile& tile) {
    if (t.primary_cult_id >= MAX_CULTS) return;
    Cult& cult = g_world.cults[t.primary_cult_id];
    if (cult.active != 1) return;

    uint8_t terr = tile.terrain();
    bool is_ruin = (terr == TERRAIN_RUIN_FLOOR || tile.bldgState() == BSTATE_RUIN);
    bool is_scar = (terr == TERRAIN_SCAR || tile.touch_charge >= 40);

    bool violated_ruin = (is_ruin && cult.taboo == TABOO_RUIN_INVIOLABLE);
    bool violated_scar = (is_scar && cult.taboo == TABOO_TOUCH_QUARANTINE);
    bool violated_gem  = (cult.taboo == TABOO_GEMATRIA_BUILD && !simIsSacredCoord(cult, c.x, c.y));

    if (!violated_ruin && !violated_scar && !violated_gem) {
        return;
    }

    uint8_t cohesion_loss = (violated_ruin || violated_scar) ? 11 : 6;
    cult.cohesion = clampU8Sub(cult.cohesion, cohesion_loss);
    cult.doubt = clampU8Add(cult.doubt, 7, 100);
    c.cult_devotion = clampU8Sub(c.cult_devotion, 24);
    t.rebellion_meter = clampU8Add(t.rebellion_meter, 8, 100);

    // Nearby mystics register ideological alarm
    for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
        Creature& other = g_world.creatures[i];
        if (other.id == 0 || other.sector != c.sector || other.tribe_id != t.id) continue;
        if (other.role == ROLE_MYSTIC && other.cult_id == cult.id) {
            uint8_t dist = static_cast<uint8_t>(absDiffU8(other.x, c.x) + absDiffU8(other.y, c.y));
            if (dist <= 5) {
                other.morale = clampU8Sub(other.morale, 14);
                other.signal_id = static_cast<uint8_t>(0x80U | cult.id);
                other.signal_timer = 10;
            }
        }
    }

    if (violated_ruin) {
        simRecordApophenia(t.id, TRIG_RUIN_PROXIMITY, -20);
    } else if (violated_scar) {
        simRecordApophenia(t.id, TRIG_TOUCH_SCAR, -20);
    }
}

void tryUnlockNecroTech(Creature& c, Tribe& t, const Tile& tile, uint8_t reag_a) {
    if (tile.bldgState() != BSTATE_RUIN && tile.terrain() != TERRAIN_RUIN_FLOOR) {
        return;
    }
    uint8_t biome = g_world.sector_biomes[c.sector];
    uint8_t unlocked_bit = 0;

    if (reag_a == 0 && (biome == BIOME_CIRCUIT || tile.terrain() == TERRAIN_CIRCUIT_PAD ||
                        tile.bldgId() == BLDG_DATA_OBELISK || tile.bldgId() == BLDG_LOGIC_TOTEM)) {
        if ((t.necro_mask & NECRO_BIO_ANTENNA) == 0) {
            unlocked_bit = NECRO_BIO_ANTENNA;
        }
    } else if (reag_a == 1 && (biome == BIOME_CIRCUIT || biome == BIOME_CRYSTAL ||
                               tile.bldgId() == BLDG_MEMORY_CAIRN || tile.bldgId() == BLDG_DATA_OBELISK)) {
        if ((t.necro_mask & NECRO_CRYSTAL_ARCHIVE) == 0) {
            unlocked_bit = NECRO_CRYSTAL_ARCHIVE;
        }
    } else if ((reag_a == 0 || reag_a == 1) && (biome == BIOME_FUNGAL || biome == BIOME_CRYSTAL)) {
        if ((t.necro_mask & NECRO_ALCHEMY_CRUCIBLE) == 0) {
            unlocked_bit = NECRO_ALCHEMY_CRUCIBLE;
        }
    }

    if (unlocked_bit != 0 && c.genes[2] >= 120) {
        t.necro_mask |= unlocked_bit;
        t.awareness = clampU8Add(t.awareness, 4, 100);
        simLogChronicle(c.sector, CHRON_SCIENCE, EV_NECRO_UNLOCKED,
                        t.id, unlocked_bit, c.x, c.y);
    }
}

void tickTinkererExperiments() {
    for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
        Creature& c = g_world.creatures[i];
        if (c.id == 0 || c.sector >= WORLD_SECTORS || c.tribe_id >= MAX_TRIBES) continue;
        Tribe& t = g_world.tribes[c.tribe_id];
        if (!t.active) continue;

        // Ongoing experiment completion
        if (c.state == CSTATE_EXPERIMENT) {
            if (c.action_timer > 1) {
                c.action_timer--;
                continue;
            }
            c.action_timer = 0;
            c.state = CSTATE_IDLE;

            Tile& tile = g_world.tiles[c.sector][tileIndex(c.x, c.y)];
            uint8_t reag_a = reagentFromCarry(c.carry_type);
            if (reag_a == 0xFF) {
                reag_a = static_cast<uint8_t>(simRngRange(3));
            }
            uint8_t reag_b = substrateFromTile(tile);
            if (reag_b == 0xFF) {
                reag_b = static_cast<uint8_t>(g_world.sector_biomes[c.sector] & 0x03);
            }

            uint8_t slot = static_cast<uint8_t>((reag_a << 2) | (reag_b & 0x03));
            uint8_t formula_idx = g_world.alchemy_recipe_map[slot] & 0x0F;
            uint16_t formula_bit = static_cast<uint16_t>(1U << formula_idx);
            uint16_t slot_bit    = static_cast<uint16_t>(1U << slot);

            bool in_lab = hasNearbyLab(c.sector, c.x, c.y);
            applyScienceOccultFriction(c, t, tile);
            tryUnlockNecroTech(c, t, tile, reag_a);

            // Already known?
            if ((t.alchemy_mask & formula_bit) != 0) {
                c.carry_type = 0;
                c.carry_amt = 0;
                continue;
            }

            // Evaluate reaction stability
            bool raw_volatile = isRawVolatileSlot(g_world.header.world_seed, slot);
            uint16_t success_chance = 48U + (c.genes[2] / 3U); // Curiosity boosts precision
            if (in_lab) success_chance += 30U;
            if ((t.lost_alchemy_mask & formula_bit) != 0) success_chance += 20U; // Rediscovery bonus
            if (raw_volatile && !in_lab) {
                success_chance = (success_chance > 45U) ? (success_chance - 45U) : 8U;
            }
            if (success_chance > 94U) success_chance = 94U;

            uint32_t roll = simRngRange(100);
            if (roll < success_chance) {
                // Successful synthesis!
                t.alchemy_mask |= formula_bit;
                t.lost_alchemy_mask &= static_cast<uint16_t>(~formula_bit);
                t.failed_alchemy_mask &= static_cast<uint16_t>(~slot_bit);
                t.awareness = clampU8Add(t.awareness, 3, 100);
                c.morale = clampU8Add(c.morale, 24, 255);
                c.carry_type = 4; // Compound sample
                c.carry_amt = formula_idx;

                empowerAdjacentBuilding(c.sector, c.x, c.y, t.id);

                // Count total discoveries to advance tribe era organically
                uint8_t known_count = 0;
                for (uint8_t b = 0; b < kAlchemyCount; ++b) {
                    if ((t.alchemy_mask & (1U << b)) != 0) known_count++;
                }
                uint8_t target_era = 0;
                if (known_count >= 9) target_era = 3;
                else if (known_count >= 5) target_era = 2;
                else if (known_count >= 2) target_era = 1;
                if (target_era > t.era) {
                    t.era = target_era;
                    if (t.era > g_world.header.global_era) {
                        g_world.header.global_era = t.era;
                    }
                }

                simLogChronicle(c.sector, CHRON_SCIENCE, EV_ALCHEMY_DISCOVERED,
                                t.id, formula_idx, reag_a, reag_b);
                simRecordApophenia(t.id, (reag_b == 3) ? TRIG_RUIN_PROXIMITY : TRIG_GEO_FORMATION, 22);
            } else {
                // Volatile mishap -> mark bad combination & temporary soil blight
                t.failed_alchemy_mask |= slot_bit;
                c.energy = clampU8Sub(c.energy, 24);
                c.morale = clampU8Sub(c.morale, 16);
                c.carry_type = 0;
                c.carry_amt = 0;

                uint8_t terr = tile.terrain();
                if (terr != TERRAIN_WATER && terr != TERRAIN_WALL &&
                    terr != TERRAIN_BRIDGE_LOCK && terr != TERRAIN_BRIDGE_OPEN &&
                    terr != TERRAIN_RUIN_FLOOR && tile.bldgId() == BLDG_NONE) {
                    tile.setTerrain(TERRAIN_BLIGHT);
                }

                simLogChronicle(c.sector, CHRON_SCIENCE, EV_ALCHEMY_BLIGHT,
                                t.id, formula_idx, c.x, c.y);
                simRecordApophenia(t.id, (reag_b == 3) ? TRIG_TOUCH_SCAR : TRIG_COORD_PARITY, -20);
            }
            continue;
        }

        // Initiate new experiment for high-curiosity Tinkerers (or occasional Elders)
        if (c.role != ROLE_TINKERER && !(c.role == ROLE_ELDER && c.genes[2] >= 180)) {
            continue;
        }
        if (c.state != CSTATE_IDLE && c.state != CSTATE_MOVE) continue;
        if (c.energy < 60 || c.genes[2] < 110) continue;
        if (t.alchemy_mask == 0xFFFFU && t.necro_mask == 0x07U) continue;
        if ((g_world.header.total_cycles + i * 7U) % 19U != 0U) continue;

        Tile& tile = g_world.tiles[c.sector][tileIndex(c.x, c.y)];
        uint8_t reag_b = substrateFromTile(tile);
        if (reag_b == 0xFF) continue;

        // Determine carried reagent (or pull 1 unit from tribe stockpiles if Tinkerer is near lab/substrate)
        uint8_t reag_a = reagentFromCarry(c.carry_type);
        if (reag_a == 0xFF) {
            uint8_t start_r = static_cast<uint8_t>(simRngRange(3));
            for (uint8_t off = 0; off < 3; ++off) {
                uint8_t r = static_cast<uint8_t>((start_r + off) % 3);
                if (t.stockpiles[r] >= 3) {
                    t.stockpiles[r]--;
                    c.carry_type = static_cast<uint8_t>(r + 1);
                    c.carry_amt = 1;
                    reag_a = r;
                    break;
                }
            }
            if (reag_a == 0xFF) continue;
        }

        uint8_t slot = static_cast<uint8_t>((reag_a << 2) | (reag_b & 0x03));
        uint8_t formula_idx = g_world.alchemy_recipe_map[slot] & 0x0F;
        uint16_t formula_bit = static_cast<uint16_t>(1U << formula_idx);
        uint16_t slot_bit    = static_cast<uint16_t>(1U << slot);
        bool in_lab = hasNearbyLab(c.sector, c.x, c.y);

        // Skip already-known formulas unless inspecting a ruin for Necro-Tech
        bool ruin_inspect = (tile.bldgState() == BSTATE_RUIN || tile.terrain() == TERRAIN_RUIN_FLOOR) &&
                            (t.necro_mask != 0x07U);
        if ((t.alchemy_mask & formula_bit) != 0 && !ruin_inspect) {
            continue;
        }

        // Tribe remembers failed raw pairs and avoids them unless working inside a lab
        if ((t.failed_alchemy_mask & slot_bit) != 0 && !in_lab) {
            continue;
        }

        c.state = CSTATE_EXPERIMENT;
        c.action_timer = 8;
        c.tx = c.x;
        c.ty = c.y;
    }
}

void applyAlchemyGameplayPerks() {
    uint32_t cyc = g_world.header.total_cycles;

    // 1. Creature-level perks (drought resistance, faster pathing, longevity)
    if ((cyc % 5U) == 0U) {
        for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
            Creature& c = g_world.creatures[i];
            if (c.id == 0 || c.sector >= WORLD_SECTORS || c.tribe_id >= MAX_TRIBES) continue;
            const Tribe& t = g_world.tribes[c.tribe_id];
            if (!t.active || t.alchemy_mask == 0) continue;

            // Drought resistance: Myco-Glass (0), Thermal Spores (2), Prism Gel (11)
            if (g_world.sector_weather[c.sector] == WEATHER_DROUGHT) {
                if (hasAlchemy(t, 0) || hasAlchemy(t, 2) || hasAlchemy(t, 11)) {
                    c.energy = clampU8Add(c.energy, 3, 255);
                    c.morale = clampU8Add(c.morale, 2, 255);
                }
            }

            // Faster movement on paved paths: Phase-Ink (1), Null-Mercury (9), Drift-Carbon (14)
            const Tile& tile = g_world.tiles[c.sector][tileIndex(c.x, c.y)];
            if (tile.terrain() == TERRAIN_PATH) {
                if (hasAlchemy(t, 1) || hasAlchemy(t, 9) || hasAlchemy(t, 14)) {
                    if (c.anim_offset > 0) c.anim_offset--;
                    c.energy = clampU8Add(c.energy, 1, 255);
                }
            }

            // Extended lifespan & elder vigor: Memory Alloy (4), Echo Salt (7), Bio-Phosphor (13)
            if (c.age > 240 && (cyc % 25U) == 0U) {
                if (hasAlchemy(t, 4) || hasAlchemy(t, 7) || hasAlchemy(t, 13)) {
                    c.energy = clampU8Add(c.energy, 4, 255);
                    if (c.age > 260 && (simRngNext() & 1U) == 0U) {
                        c.age--; // Slow effective aging
                    }
                }
            }
        }
    }

    // 2. Tribe-level perks: building empowerment, awareness drift, blight recovery
    if ((cyc % 35U) == 0U) {
        for (uint8_t tid = 0; tid < MAX_TRIBES; ++tid) {
            Tribe& t = g_world.tribes[tid];
            if (!t.active || t.home_sector >= WORLD_SECTORS) continue;

            // Awareness perk: Static Amber (6), Vitrified Ash (8), Aether Flux (15)
            if ((cyc % 140U) == 0U && t.awareness < 85 &&
                (hasAlchemy(t, 6) || hasAlchemy(t, 8) || hasAlchemy(t, 15))) {
                t.awareness = clampU8Add(t.awareness, 1, 90);
            }

            // Building empowerment perk: Conductive Quartz (3), Lumen Resin (5), Spore-Solder (10), Cairn Mortar (12), Aether Flux (15)
            bool has_empower = hasAlchemy(t, 3) || hasAlchemy(t, 5) ||
                               hasAlchemy(t, 10) || hasAlchemy(t, 12) || hasAlchemy(t, 15);
            if (has_empower && (simRngRange(100) < 30)) {
                uint8_t sec = t.home_sector;
                uint16_t start = static_cast<uint16_t>(simRngRange(SECTOR_TILES));
                for (uint16_t step = 0; step < SECTOR_TILES; ++step) {
                    Tile& tile = g_world.tiles[sec][(start + step) % SECTOR_TILES];
                    if (tile.bldgId() != BLDG_NONE && tile.ownerTribe() == tid) {
                        if (tile.bldgState() == BSTATE_DAMAGED) {
                            tile.setBldgState(BSTATE_NORMAL);
                            break;
                        } else if (tile.bldgState() == BSTATE_NORMAL) {
                            tile.setBldgState(BSTATE_EMPOWERED);
                            break;
                        }
                    }
                }
            }
        }
    }

    // 3. Temporary blight decay back to native biome ground
    if ((cyc % 29U) == 0U) {
        uint8_t sec = static_cast<uint8_t>((cyc / 29U) % WORLD_SECTORS);
        uint8_t native_t = nativeBiomeTerrain(g_world.sector_biomes[sec]);
        for (uint16_t idx = 0; idx < SECTOR_TILES; ++idx) {
            Tile& tile = g_world.tiles[sec][idx];
            if (tile.terrain() == TERRAIN_BLIGHT && simRngRange(100) < 28) {
                tile.setTerrain(native_t);
            }
        }
    }
}

void tickKnowledgePreservation() {
    uint32_t cyc = g_world.header.total_cycles;
    for (uint8_t tid = 0; tid < MAX_TRIBES; ++tid) {
        Tribe& t = g_world.tribes[tid];
        if (!t.active || t.alchemy_mask == 0) continue;
        if (((cyc + static_cast<uint32_t>(tid) * 11U) % 85U) != 0U) continue;

        bool has_elder = false;
        for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
            const Creature& c = g_world.creatures[i];
            if (c.id != 0 && c.tribe_id == tid && (c.role == ROLE_ELDER || c.age > 400)) {
                has_elder = true;
                break;
            }
        }
        if (has_elder) continue;

        bool has_archive = false;
        for (uint8_t sec = 0; sec < WORLD_SECTORS && !has_archive; ++sec) {
            for (uint16_t idx = 0; idx < SECTOR_TILES; ++idx) {
                const Tile& tile = g_world.tiles[sec][idx];
                if (!isArchiveBuilding(tile.bldgId(), tile.bldgState())) continue;
                if (tile.ownerTribe() == tid || (sec == t.home_sector && tile.ownerTribe() == 15)) {
                    has_archive = true;
                    break;
                }
            }
        }
        if (has_archive) continue;

        // Zero living Elders AND zero intact Knowledge Buildings: lose a discovered compound!
        uint8_t known_bits[kAlchemyCount];
        uint8_t count = 0;
        for (uint8_t b = 0; b < kAlchemyCount; ++b) {
            if ((t.alchemy_mask & (1U << b)) != 0) {
                known_bits[count++] = b;
            }
        }
        if (count > 0) {
            uint8_t lost_idx = known_bits[simRngRange(count)];
            uint16_t bit = static_cast<uint16_t>(1U << lost_idx);
            t.alchemy_mask &= static_cast<uint16_t>(~bit);
            t.lost_alchemy_mask |= bit;
            simLogChronicle(t.home_sector, CHRON_SCIENCE, EV_ALCHEMY_LOST,
                            tid, lost_idx, 0, 0);
        }
    }
}

void computeTribeCentroid(uint8_t tid, uint8_t sec, uint8_t& out_cx, uint8_t& out_cy) {
    uint32_t sx = 0;
    uint32_t sy = 0;
    uint16_t cnt = 0;

    for (uint8_t y = 0; y < SECTOR_H; ++y) {
        for (uint8_t x = 0; x < SECTOR_W; ++x) {
            const Tile& tile = g_world.tiles[sec][tileIndex(x, y)];
            if (tile.bldgId() != BLDG_NONE && tile.bldgId() != BLDG_MOSAIC_TILE &&
                tile.ownerTribe() == tid) {
                sx += x;
                sy += y;
                cnt++;
            }
        }
    }
    if (cnt == 0) {
        for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
            const Creature& c = g_world.creatures[i];
            if (c.id != 0 && c.tribe_id == tid && c.sector == sec) {
                sx += c.x;
                sy += c.y;
                cnt++;
            }
        }
    }
    if (cnt > 0) {
        out_cx = static_cast<uint8_t>(sx / cnt);
        out_cy = static_cast<uint8_t>(sy / cnt);
    } else {
        out_cx = SECTOR_W / 2;
        out_cy = SECTOR_H / 2;
    }
}

bool matchesUrbanGene(uint8_t style, uint8_t x, uint8_t y, uint8_t cx, uint8_t cy, uint8_t sec) {
    int16_t dx = static_cast<int16_t>(x) - static_cast<int16_t>(cx);
    int16_t dy = static_cast<int16_t>(y) - static_cast<int16_t>(cy);
    int16_t adx = (dx < 0) ? -dx : dx;
    int16_t ady = (dy < 0) ? -dy : dy;
    int16_t manh = adx + ady;
    int16_t cheb = (adx > ady) ? adx : ady;

    switch (style) {
        case URBAN_ORGANIC_SPIRAL: {
            if (manh < 1 || manh > 7) return false;
            // Quadrant-rotated spiral rib pattern
            uint8_t quad = static_cast<uint8_t>(((dx >= 0) ? 0 : 1) + ((dy >= 0) ? 0 : 2));
            return (((adx * 2 + ady + quad) % 3) == 0);
        }
        case URBAN_ORTHOGONAL_GRID: {
            if (cheb < 1 || cheb > 7) return false;
            return ((adx % 3) == 0) || ((ady % 3) == 0);
        }
        case URBAN_RING_FORTRESS: {
            return (cheb == 2 || cheb == 4 || (manh <= 5 && (dx == 0 || dy == 0)));
        }
        case URBAN_HERMIT_NODES: {
            // Only adjacent to existing buildings or outer quiet pockets
            if (x <= 2 || x >= SECTOR_W - 3 || y <= 2 || y >= SECTOR_H - 3) {
                return ((x + y) % 3) == 0;
            }
            for (int8_t oy = -1; oy <= 1; ++oy) {
                for (int8_t ox = -1; ox <= 1; ++ox) {
                    if (ox == 0 && oy == 0) continue;
                    int16_t nx = static_cast<int16_t>(x) + ox;
                    int16_t ny = static_cast<int16_t>(y) + oy;
                    if (nx >= 0 && nx < SECTOR_W && ny >= 0 && ny < SECTOR_H) {
                        uint8_t b = g_world.tiles[sec][tileIndex(static_cast<uint8_t>(nx), static_cast<uint8_t>(ny))].bldgId();
                        if (b != BLDG_NONE && b != BLDG_MOSAIC_TILE) return true;
                    }
                }
            }
            return false;
        }
        default:
            return (manh <= 4);
    }
}

void tickUrbanMorphologyAndMonuments() {
    uint32_t cyc = g_world.header.total_cycles;

    for (uint8_t tid = 0; tid < MAX_TRIBES; ++tid) {
        Tribe& t = g_world.tribes[tid];
        if (!t.active || t.home_sector >= WORLD_SECTORS || t.population < 4) continue;
        if (((cyc + static_cast<uint32_t>(tid) * 7U) % 31U) != 0U) continue;

        uint8_t sec = t.home_sector;
        uint8_t cx = 10, cy = 6;
        computeTribeCentroid(tid, sec, cx, cy);

        const Cult* cult = (t.primary_cult_id < MAX_CULTS && g_world.cults[t.primary_cult_id].active == 1)
                           ? &g_world.cults[t.primary_cult_id]
                           : nullptr;

        // 1. Modest Paved Footpaths & Rare Mosaics (strictly capped so maps stay natural & open!)
        uint8_t path_count = 0;
        uint8_t mosaic_count = 0;
        for (uint16_t ti = 0; ti < SECTOR_TILES; ++ti) {
            uint8_t terr = g_world.tiles[sec][ti].terrain();
            if (terr == TERRAIN_PATH) path_count++;
            if (g_world.tiles[sec][ti].bldgId() == BLDG_MOSAIC_TILE) mosaic_count++;
        }

        if ((path_count < 12 || mosaic_count < 3) && (t.stockpiles[0] >= 8 || t.stockpiles[1] >= 6)) {
            uint8_t best_x = 0xFF, best_y = 0xFF;
            for (uint8_t attempt = 0; attempt < 18; ++attempt) {
                uint8_t px = static_cast<uint8_t>(1 + simRngRange(SECTOR_W - 2));
                uint8_t py = static_cast<uint8_t>(1 + simRngRange(SECTOR_H - 2));
                const Tile& tile = g_world.tiles[sec][tileIndex(px, py)];
                if (!isGroundPaveable(tile)) continue;
                if (!matchesUrbanGene(t.urban_style, px, py, cx, cy, sec)) continue;
                if (cult && cult->taboo == TABOO_GEMATRIA_BUILD && !simIsSacredCoord(*cult, px, py)) continue;
                if (cult && cult->taboo == TABOO_BORDER_SILENCE && isEdgeTile(px, py)) continue;
                best_x = px;
                best_y = py;
                break;
            }

            if (best_x != 0xFF) {
                Tile& target = g_world.tiles[sec][tileIndex(best_x, best_y)];
                bool place_mosaic = (mosaic_count < 3 && t.morale_avg >= 150 && t.stockpiles[1] >= 14 && simRngRange(100) < 20);
                if (place_mosaic) {
                    t.stockpiles[1] -= 2;
                    target.setBldgId(BLDG_MOSAIC_TILE);
                    target.setBldgState(BSTATE_NORMAL);
                    target.setOwnerTribe(tid);
                    target.setVariant(t.color_idx & 0x0F);
                } else if (path_count < 12) {
                    if (t.stockpiles[1] >= 2) t.stockpiles[1]--;
                    else if (t.stockpiles[0] >= 2) t.stockpiles[0]--;
                    target.setTerrain(TERRAIN_PATH);
                    target.setOwnerTribe(tid);
                }
            }
        }

        // 2. Prosperous Monument Erection honoring notable dead
        if (t.population >= 7 && t.morale_avg >= 140 && t.monuments_built < 4 &&
            (t.deaths_total >= 1 || cyc >= 200U) &&
            (t.stockpiles[1] >= 10 || t.stockpiles[0] >= 18) &&
            simRngRange(100) < 18) {

            uint8_t mx = 0xFF, my = 0xFF;
            for (uint8_t attempt = 0; attempt < 20; ++attempt) {
                int16_t ox = static_cast<int16_t>(simRngRange(7)) - 3;
                int16_t oy = static_cast<int16_t>(simRngRange(5)) - 2;
                int16_t nx = static_cast<int16_t>(cx) + ox;
                int16_t ny = static_cast<int16_t>(cy) + oy;
                if (nx < 1 || nx >= SECTOR_W - 1 || ny < 1 || ny >= SECTOR_H - 1) continue;
                const Tile& tile = g_world.tiles[sec][tileIndex(static_cast<uint8_t>(nx), static_cast<uint8_t>(ny))];
                if (!isGroundPaveable(tile) && tile.terrain() != TERRAIN_PATH) continue;
                if (tile.bldgId() != BLDG_NONE) continue;
                if (cult && cult->taboo == TABOO_GEMATRIA_BUILD &&
                    !simIsSacredCoord(*cult, static_cast<uint8_t>(nx), static_cast<uint8_t>(ny))) continue;
                mx = static_cast<uint8_t>(nx);
                my = static_cast<uint8_t>(ny);
                break;
            }

            if (mx != 0xFF) {
                // Choose monument honor type: 1=Founder, 2=Envoy, 3=Alchemist
                uint8_t mtype = 1;
                if (t.monuments_built == 0) {
                    mtype = 1;
                } else if (t.alchemy_mask != 0 && (t.monuments_built & 1U)) {
                    mtype = 3;
                } else if (t.awareness >= 35) {
                    mtype = 2;
                } else {
                    mtype = static_cast<uint8_t>(1 + simRngRange(3));
                }

                // Representative subspecies from a living member
                uint8_t sub = static_cast<uint8_t>(g_world.sector_biomes[sec] % 5);
                for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
                    if (g_world.creatures[i].id != 0 && g_world.creatures[i].tribe_id == tid) {
                        sub = g_world.creatures[i].subspecies;
                        break;
                    }
                }

                if (t.stockpiles[1] >= 6) t.stockpiles[1] -= 6;
                else if (t.stockpiles[0] >= 10) t.stockpiles[0] -= 10;

                uint16_t mseed = static_cast<uint16_t>((simRngNext() ^ t.name_seed ^ cyc) & 0xFFFFU);
                simErectMonument(sec, mx, my, mtype, tid, sub, mseed);
            }
        }
    }
}

void applyFashionToCreature(Creature& c, uint8_t meme) {
    c.fashion_meme = meme;
    if (meme == FASHION_DOUBLE_HOP) {
        c.flags |= CFLAG_DOUBLE_HOP;
    } else {
        c.flags &= static_cast<uint8_t>(~CFLAG_DOUBLE_HOP);
    }
}

void tickMemeticFashion() {
    uint32_t cyc = g_world.header.total_cycles;

    // 1. Spontaneous fashion mutation in high-morale tribes
    if ((cyc % 97U) == 0U) {
        for (uint8_t tid = 0; tid < MAX_TRIBES; ++tid) {
            Tribe& t = g_world.tribes[tid];
            if (!t.active || t.population < 5 || t.morale_avg < 145) continue;
            if (simRngRange(100) >= 24) continue;

            uint8_t next_meme = static_cast<uint8_t>(1 + simRngRange(7)); // 1..7
            if (next_meme == t.fashion_meme) {
                next_meme = static_cast<uint8_t>(1 + (next_meme % 7));
            }
            t.fashion_meme = next_meme;

            // Seed trendsetters within the tribe
            uint8_t seeded = 0;
            for (uint8_t i = 0; i < MAX_CREATURES && seeded < 3; ++i) {
                Creature& c = g_world.creatures[i];
                if (c.id != 0 && c.tribe_id == tid) {
                    applyFashionToCreature(c, next_meme);
                    seeded++;
                }
            }
        }
    }

    // 2. Intra-tribe adoption along social proximity
    if ((cyc % 17U) == 0U) {
        for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
            Creature& c = g_world.creatures[i];
            if (c.id == 0 || c.tribe_id >= MAX_TRIBES) continue;
            const Tribe& t = g_world.tribes[c.tribe_id];
            if (!t.active || t.fashion_meme == FASHION_NONE) continue;
            if (c.fashion_meme == t.fashion_meme) continue;
            if (simRngRange(100) < 18) {
                applyFashionToCreature(c, t.fashion_meme);
            }
        }
    }

    // 3. Inter-tribe viral fashion jumps across open bridges to trading partners
    if ((cyc % 67U) == 0U) {
        for (uint8_t a = 0; a < MAX_TRIBES; ++a) {
            const Tribe& ta = g_world.tribes[a];
            if (!ta.active || ta.fashion_meme == FASHION_NONE) continue;

            for (uint8_t b = 0; b < MAX_TRIBES; ++b) {
                if (a == b) continue;
                Tribe& tb = g_world.tribes[b];
                if (!tb.active || tb.fashion_meme == ta.fashion_meme) continue;

                // Xenophobic cults resist foreign fashion
                if (tb.primary_cult_id < MAX_CULTS) {
                    const Cult& cb = g_world.cults[tb.primary_cult_id];
                    if (cb.active == 1 && cb.taboo == TABOO_XENOPHOBIA && cb.cohesion >= 50) {
                        continue;
                    }
                }

                bool bridged = isBridgeOpen(g_world.header.bridge_mask, ta.home_sector, tb.home_sector);
                bool trading = (ta.trade_partner == b || tb.trade_partner == a || ta.diplomacy[b] >= 20);
                if (!bridged || !trading) continue;

                if (simRngRange(100) < 22) {
                    tb.fashion_meme = ta.fashion_meme;
                    uint8_t adopted = 0;
                    for (uint8_t i = 0; i < MAX_CREATURES && adopted < 4; ++i) {
                        Creature& c = g_world.creatures[i];
                        if (c.id != 0 && c.tribe_id == b) {
                            applyFashionToCreature(c, tb.fashion_meme);
                            adopted++;
                        }
                    }
                    simLogChronicle(tb.home_sector, CHRON_GENERAL, EV_FASHION_VIRAL,
                                    a, b, ta.fashion_meme, 0);
                    return; // One viral jump event per check cycle
                }
            }
        }
    }
}

} // namespace

// ============================================================================
// Public API Implementations (declared in sim_api.h)
// ============================================================================

void simInitAlchemyTable(uint32_t seed) {
    for (uint8_t i = 0; i < kAlchemyCount; ++i) {
        g_world.alchemy_recipe_map[i] = i;
    }
    uint32_t rng = (seed ^ 0xA1C8E315UL) | 1UL;
    // Fisher-Yates shuffle deterministic per world_seed
    for (uint8_t i = kAlchemyCount - 1; i > 0; --i) {
        uint8_t j = static_cast<uint8_t>(localXorshift32(rng) % (static_cast<uint32_t>(i) + 1U));
        uint8_t tmp = g_world.alchemy_recipe_map[i];
        g_world.alchemy_recipe_map[i] = g_world.alchemy_recipe_map[j];
        g_world.alchemy_recipe_map[j] = tmp;
    }
}

void simTickScienceAndCulture() {
    tickTinkererExperiments();
    applyAlchemyGameplayPerks();
    tickKnowledgePreservation();
    tickUrbanMorphologyAndMonuments();
    tickMemeticFashion();
}

const char* simGetAlchemyName(uint8_t formula_idx) {
    if (formula_idx < kAlchemyCount) {
        return kAlchemyNames[formula_idx];
    }
    return "Unknown Compound";
}

const char* simGetGovernanceName(uint8_t gov) {
    if (gov < 6) {
        return kGovernanceNames[gov];
    }
    return "Unstructured";
}

const char* simGetBiomeName(uint8_t biome) {
    if (biome < BIOME_COUNT) {
        return kBiomeNames[biome];
    }
    return "Unknown";
}

void simErectMonument(uint8_t sector, uint8_t x, uint8_t y, uint8_t type,
                      uint8_t tribe_id, uint8_t subspecies, uint16_t seed) {
    if (sector >= WORLD_SECTORS || x >= SECTOR_W || y >= SECTOR_H || tribe_id >= MAX_TRIBES) {
        return;
    }

    SectorOverlay& ov = g_world.overlays[sector];
    int8_t slot = -1;
    for (uint8_t i = 0; i < 4; ++i) {
        if (!ov.monuments[i].active) {
            slot = static_cast<int8_t>(i);
            break;
        }
    }
    if (slot < 0 && type > 0) {
        // Replace an earlier mosaic slot if all 4 overlay slots are full
        for (uint8_t i = 0; i < 4; ++i) {
            if (ov.monuments[i].type == 0) {
                slot = static_cast<int8_t>(i);
                break;
            }
        }
    }
    if (slot >= 0) {
        Monument& m = ov.monuments[slot];
        m.active = 1;
        m.x = x;
        m.y = y;
        m.type = type;
        m.tribe_id = tribe_id;
        m.subspecies = subspecies;
        m.memorial_seed = seed;
    }

    Tile& tile = g_world.tiles[sector][tileIndex(x, y)];
    tile.setBldgId((type == 0) ? BLDG_MOSAIC_TILE : BLDG_MEMORIAL_STATUE);
    tile.setBldgState(BSTATE_NORMAL);
    tile.setOwnerTribe(tribe_id);
    tile.setVariant(type & 0x0F);

    if (g_world.tribes[tribe_id].active) {
        g_world.tribes[tribe_id].monuments_built++;
    }

    simLogChronicle(sector, CHRON_GENERAL, EV_MONUMENT_ERECTED,
                    tribe_id, type, x, y);
}
