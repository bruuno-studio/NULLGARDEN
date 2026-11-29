// NULLGARDEN - Pillar 2 (Emergent Governance & Spatial Politics)
//              Pillar 4 (Trade, Smuggling, Espionage & Parasitic Mimicry)
// Runs on Core 0 under g_world_mutex. Strictly zero dynamic allocation.

#include <string.h>
#include "sim_api.h"

extern void simGenerateTribeName(uint8_t biome_id, uint32_t seed_val, char out_name[16]);

namespace {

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

inline int8_t clampI8(int32_t v, int32_t lo, int32_t hi) {
    if (v < lo) return static_cast<int8_t>(lo);
    if (v > hi) return static_cast<int8_t>(hi);
    return static_cast<int8_t>(v);
}

inline uint8_t absDiffU8(uint8_t a, uint8_t b) {
    return (a >= b) ? static_cast<uint8_t>(a - b) : static_cast<uint8_t>(b - a);
}

bool isWalkable(uint8_t sector, uint8_t x, uint8_t y) {
    if (sector >= WORLD_SECTORS || x >= SECTOR_W || y >= SECTOR_H) return false;
    uint8_t t = g_world.tiles[sector][tileIndex(x, y)].terrain();
    return (t != TERRAIN_WATER && t != TERRAIN_WALL && t != TERRAIN_BRIDGE_LOCK && t != TERRAIN_VOID);
}

uint8_t findSectorOwner(uint8_t sector) {
    for (uint8_t t = 0; t < MAX_TRIBES; ++t) {
        if (g_world.tribes[t].active && g_world.tribes[t].home_sector == sector) {
            return t;
        }
    }
    return 0xFF;
}

bool findBridgeSideCoord(uint8_t from_sec, uint8_t to_sec, bool inward,
                         uint8_t& out_x, uint8_t& out_y) {
    int8_t bidx = bridgeIndexBetween(from_sec, to_sec);
    if (bidx < 0) return false;

    uint8_t fx = from_sec % WORLD_GRID_DIM;
    uint8_t fy = from_sec / WORLD_GRID_DIM;
    uint8_t tx = to_sec % WORLD_GRID_DIM;
    uint8_t ty = to_sec / WORLD_GRID_DIM;

    if (tx > fx) {
        out_x = inward ? (SECTOR_W - 2) : (SECTOR_W - 1);
        out_y = 6;
    } else if (tx < fx) {
        out_x = inward ? 1 : 0;
        out_y = 6;
    } else if (ty > fy) {
        out_x = 9;
        out_y = inward ? (SECTOR_H - 2) : (SECTOR_H - 1);
    } else {
        out_x = 9;
        out_y = inward ? 1 : 0;
    }
    return true;
}

bool tribeHasTaboo(const Tribe& tr, TabooType taboo) {
    if (tr.primary_cult_id < MAX_CULTS && g_world.cults[tr.primary_cult_id].active == 1) {
        return g_world.cults[tr.primary_cult_id].taboo == static_cast<uint8_t>(taboo);
    }
    return false;
}

void setCaravanMarker(uint8_t sector, uint8_t x, uint8_t y, uint8_t kind) {
    if (sector >= WORLD_SECTORS) return;
    SectorOverlay& ov = g_world.overlays[sector];
    for (uint8_t i = 0; i < 2; ++i) {
        if (!ov.caravans[i].active || ov.caravans[i].kind == kind) {
            ov.caravans[i].active = 1;
            ov.caravans[i].x = clampU8(x, 0, SECTOR_W - 1);
            ov.caravans[i].y = clampU8(y, 0, SECTOR_H - 1);
            ov.caravans[i].kind = kind;
            return;
        }
    }
    ov.caravans[0].active = 1;
    ov.caravans[0].x = clampU8(x, 0, SECTOR_W - 1);
    ov.caravans[0].y = clampU8(y, 0, SECTOR_H - 1);
    ov.caravans[0].kind = kind;
}

void findQuorumPlaza(uint8_t tribe_id, uint8_t sector, uint8_t& out_x, uint8_t& out_y) {
    out_x = 10;
    out_y = 6;
    for (uint16_t i = 0; i < SECTOR_TILES; ++i) {
        const Tile& tl = g_world.tiles[sector][i];
        if (tl.ownerTribe() == tribe_id && tl.bldgId() == BLDG_QUORUM_PLAZA &&
            tl.bldgState() != BSTATE_RUIN) {
            out_x = static_cast<uint8_t>(i % SECTOR_W);
            out_y = static_cast<uint8_t>(i / SECTOR_W);
            return;
        }
    }
}

uint8_t countTribeBuildings(uint8_t tribe_id, uint8_t sector, bool& out_has_plaza) {
    uint8_t cnt = 0;
    out_has_plaza = false;
    for (uint16_t i = 0; i < SECTOR_TILES; ++i) {
        const Tile& tl = g_world.tiles[sector][i];
        if (tl.ownerTribe() == tribe_id && tl.bldgId() != BLDG_NONE &&
            tl.bldgState() != BSTATE_RUIN) {
            cnt++;
            if (tl.bldgId() == BLDG_QUORUM_PLAZA) out_has_plaza = true;
        }
    }
    return cnt;
}

bool tryLaunchExileColony(uint8_t parent_id, bool forced_split) {
    if (parent_id >= MAX_TRIBES || !g_world.tribes[parent_id].active) return false;
    Tribe& parent = g_world.tribes[parent_id];
    if (parent.population < 8) return false;

    // Locate a free Tribe slot
    uint8_t new_id = 0xFF;
    for (uint8_t t = 0; t < MAX_TRIBES; ++t) {
        if (!g_world.tribes[t].active) {
            new_id = t;
            break;
        }
    }
    if (new_id == 0xFF) return false;

    // Search adjacent empty sectors
    uint8_t ps = parent.home_sector;
    uint8_t sx = ps % WORLD_GRID_DIM;
    uint8_t sy = ps / WORLD_GRID_DIM;
    uint8_t nbs[4];
    uint8_t ncnt = 0;
    if (sx > 0) nbs[ncnt++] = static_cast<uint8_t>(ps - 1);
    if (sx < 2) nbs[ncnt++] = static_cast<uint8_t>(ps + 1);
    if (sy > 0) nbs[ncnt++] = static_cast<uint8_t>(ps - WORLD_GRID_DIM);
    if (sy < 2) nbs[ncnt++] = static_cast<uint8_t>(ps + WORLD_GRID_DIM);

    uint8_t dest_sec = 0xFF;
    for (uint8_t i = 0; i < ncnt; ++i) {
        uint8_t nb = nbs[i];
        if (findSectorOwner(nb) == 0xFF && isBridgeOpen(g_world.header.bridge_mask, ps, nb)) {
            dest_sec = nb;
            break;
        }
    }

    // If no open empty neighbor, advanced/overcrowded pioneers can attempt a bridge breach!
    if (dest_sec == 0xFF) {
        for (uint8_t i = 0; i < ncnt; ++i) {
            uint8_t nb = nbs[i];
            if (findSectorOwner(nb) == 0xFF) {
                simTryTriggerBridgeBreach(parent_id, ps);
                if (isBridgeOpen(g_world.header.bridge_mask, ps, nb)) {
                    dest_sec = nb;
                    break;
                }
            }
        }
    }
    if (dest_sec == 0xFF) return false;

    // Initialize new pioneer/exile tribe
    Tribe& col = g_world.tribes[new_id];
    memset(&col, 0, sizeof(col));
    col.active = 1;
    col.id = new_id;
    col.home_sector = dest_sec;
    col.era = (parent.era > 0) ? static_cast<uint8_t>(parent.era - 1) : 0;
    col.governance = forced_split ? static_cast<uint8_t>(GOV_NOMADIC_PACKS) : parent.governance;
    col.urban_style = parent.urban_style;
    col.fashion_meme = parent.fashion_meme;
    col.fauna_stance = parent.fauna_stance;
    col.alchemy_mask = parent.alchemy_mask;
    col.necro_mask = parent.necro_mask;
    col.primary_cult_id = parent.primary_cult_id;
    col.trade_partner = 0xFF;
    col.overlord_tribe = 0xFF;
    col.last_signal_seen = 0xFF;
    col.observer_trust = parent.observer_trust;
    col.observer_fear = parent.observer_fear;
    col.observer_dependency = static_cast<uint8_t>(parent.observer_dependency / 2);
    col.awareness = parent.awareness;
    col.observer_archetype = parent.observer_archetype;
    col.color_idx = new_id;
    col.morale_avg = 160;
    col.name_seed = simRngNext();
    simGenerateTribeName(g_world.sector_biomes[dest_sec], col.name_seed, col.name);

    for (uint8_t j = 0; j < MAX_TRIBES; ++j) {
        col.diplomacy[j] = (j == new_id) ? 100 : 0;
    }
    int8_t rel = forced_split ? -20 : 40;
    col.diplomacy[parent_id] = rel;
    parent.diplomacy[new_id] = rel;

    // Transfer pioneer seed supplies
    for (uint8_t r = 0; r < 3; ++r) {
        uint16_t share = (parent.stockpiles[r] >= 12) ? 10 : static_cast<uint16_t>(parent.stockpiles[r] / 2);
        parent.stockpiles[r] = static_cast<uint16_t>(parent.stockpiles[r] - share);
        col.stockpiles[r] = static_cast<uint16_t>(share + 6);
    }

    // Migrate 4..5 pioneers across the bridge into dest_sec
    uint8_t entry_x = 10, entry_y = 6;
    findBridgeSideCoord(dest_sec, ps, true, entry_x, entry_y);

    uint8_t moved = 0;
    uint8_t target_pioneers = (parent.population >= 14) ? 5 : 4;
    for (uint8_t i = 0; i < MAX_CREATURES && moved < target_pioneers; ++i) {
        Creature& c = g_world.creatures[i];
        if (c.id == 0 || c.tribe_id != parent_id || (c.flags & (CFLAG_ALPHA | CFLAG_ENVOY | CFLAG_MIMIC))) {
            continue;
        }
        c.tribe_id = new_id;
        c.origin_tribe = parent_id;
        c.sector = dest_sec;
        c.x = clampU8(static_cast<int32_t>(entry_x) + static_cast<int32_t>(simRngRange(3)) - 1, 1, SECTOR_W - 2);
        c.y = clampU8(static_cast<int32_t>(entry_y) + static_cast<int32_t>(simRngRange(3)) - 1, 1, SECTOR_H - 2);
        if (!isWalkable(dest_sec, c.x, c.y)) {
            c.x = 10;
            c.y = 6;
        }
        c.tx = 10;
        c.ty = 6;
        c.state = CSTATE_MOVE;
        c.energy = clampU8(static_cast<int32_t>(c.energy) + 30, 120, 255);
        moved++;
    }

    col.population = moved;
    if (parent.population >= moved) parent.population = static_cast<uint8_t>(parent.population - moved);
    parent.schism_cooldown = 200;

    simLogChronicle(dest_sec, CHRON_POLITICS, EV_EXILE_COLONY, parent_id, new_id, 0, 0);
    return true;
}

// ============================================================================
// Pillar 2: Governance Topology Evolution & Active Mechanics
// ============================================================================

void evolveGovernance(Tribe& tr) {
    bool has_plaza = false;
    uint8_t bldgs = countTribeBuildings(tr.id, tr.home_sector, has_plaza);
    uint8_t wx = g_world.sector_weather[tr.home_sector];
    uint16_t total_res = static_cast<uint16_t>(tr.stockpiles[0] + tr.stockpiles[1] + tr.stockpiles[2]);

    int8_t min_dip = 100;
    bool has_vassal = false;
    for (uint8_t j = 0; j < MAX_TRIBES; ++j) {
        if (j == tr.id || !g_world.tribes[j].active) continue;
        if (tr.diplomacy[j] < min_dip) min_dip = tr.diplomacy[j];
        if (g_world.tribes[j].overlord_tribe == tr.id) has_vassal = true;
    }

    bool severe_scarcity = (tr.stockpiles[0] < 6 && (wx == WEATHER_DROUGHT || total_res < 20));
    bool trauma = (tr.observer_fear > 55 || tr.morale_avg < 92 || min_dip < -50);

    uint8_t cand = tr.governance;

    if (severe_scarcity && tr.population <= 10) {
        cand = GOV_NOMADIC_PACKS;
    } else if (has_vassal) {
        cand = GOV_TRIBUTARY_HEGEMONY;
    } else if (trauma && tr.population >= 5) {
        cand = GOV_PULSE_HEGEMONY;
    } else if ((has_plaza || tr.awareness >= 26 || tr.era >= 2) && tr.population >= 7 && !trauma) {
        cand = GOV_ALGORITHMIC_QUORUM;
    } else if (tr.population >= 13 && bldgs >= 5 && tr.stockpiles[0] >= 16) {
        cand = GOV_CASTE_LATTICE;
    } else if (tr.stockpiles[0] >= 24 && tr.observer_fear < 30 && tr.population <= 11 &&
               (g_world.sector_biomes[tr.home_sector] == BIOME_MEADOW ||
                g_world.sector_biomes[tr.home_sector] == BIOME_FUNGAL)) {
        cand = GOV_MYCELIAL_CONSENSUS;
    }

    if (cand != tr.governance && simRngRange(100) < 35) {
        tr.governance = cand;
        if (cand == GOV_CASTE_LATTICE) tr.urban_style = URBAN_RING_FORTRESS;
        else if (cand == GOV_ALGORITHMIC_QUORUM) tr.urban_style = URBAN_ORTHOGONAL_GRID;
        else if (cand == GOV_NOMADIC_PACKS) tr.urban_style = URBAN_HERMIT_NODES;
        else if (cand == GOV_MYCELIAL_CONSENSUS) tr.urban_style = URBAN_ORGANIC_SPIRAL;

        simLogChronicle(tr.home_sector, CHRON_POLITICS, EV_GOV_SHIFT, tr.id, cand, 0, 0);
    }
}

void tickPulseHegemony(Tribe& tr) {
    int16_t alpha_slot = -1;
    int16_t best_slot = -1;
    uint16_t best_score = 0;

    for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
        Creature& c = g_world.creatures[i];
        if (c.id == 0 || c.tribe_id != tr.id || (c.flags & CFLAG_MIMIC)) continue;
        if (tr.alpha_id != 0 && c.id == tr.alpha_id) {
            alpha_slot = i;
        }
        uint16_t score = static_cast<uint16_t>(c.energy) + c.genes[4] + (c.age >> 4);
        if (score > best_score) {
            best_score = score;
            best_slot = i;
        }
    }

    if (tr.alpha_id != 0 && alpha_slot < 0) {
        // Alpha died -> Succession Crisis!
        for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
            Creature& c = g_world.creatures[i];
            if (c.id == 0 || c.tribe_id != tr.id || (c.flags & CFLAG_MIMIC)) continue;
            c.morale = clampU8(static_cast<int32_t>(c.morale) - 35, 10, 255);
            c.state = CSTATE_FLEE;
            c.action_timer = 18;
            c.tx = static_cast<uint8_t>(2 + simRngRange(SECTOR_W - 4));
            c.ty = static_cast<uint8_t>(2 + simRngRange(SECTOR_H - 4));
            c.flags &= static_cast<uint8_t>(~CFLAG_ALPHA);
        }

        if (best_slot >= 0) {
            Creature& na = g_world.creatures[best_slot];
            na.flags |= CFLAG_ALPHA;
            na.role = ROLE_ALPHA;
            na.signal_id = 4;
            na.signal_timer = 20;
            tr.alpha_id = na.id;
        } else {
            tr.alpha_id = 0;
        }

        simLogChronicle(tr.home_sector, CHRON_POLITICS, EV_ALPHA_SUCCESSION, tr.id, tr.alpha_id, 0, 0);
        simRecordApophenia(tr.id, TRIG_PRIME_POP, -18);

        if (tr.population >= 10 && tr.schism_cooldown == 0 && simRngRange(100) < 30) {
            tryLaunchExileColony(tr.id, true);
        }
    } else if (tr.alpha_id == 0 && best_slot >= 0) {
        // Crown initial Alpha upon entering Pulse-Hegemony
        Creature& na = g_world.creatures[best_slot];
        na.flags |= CFLAG_ALPHA;
        na.role = ROLE_ALPHA;
        tr.alpha_id = na.id;
    } else if (alpha_slot >= 0 && (g_world.header.total_cycles % 12U) == 0) {
        // Living Alpha projects command aura to nearby subjects
        const Creature& alpha = g_world.creatures[alpha_slot];
        for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
            Creature& c = g_world.creatures[i];
            if (c.id != 0 && c.tribe_id == tr.id && c.sector == alpha.sector &&
                absDiffU8(c.x, alpha.x) <= 4 && absDiffU8(c.y, alpha.y) <= 4) {
                c.morale = clampU8(static_cast<int32_t>(c.morale) + 2, 0, 255);
            }
        }
    }
}

void tickAlgorithmicQuorum(Tribe& tr) {
    uint8_t px = 10, py = 6;
    findQuorumPlaza(tr.id, tr.home_sector, px, py);

    if (tr.quorum_timer > 0) {
        tr.quorum_timer--;
        uint8_t yes_cnt = 0;
        uint8_t no_cnt = 0;
        for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
            Creature& c = g_world.creatures[i];
            if (c.id == 0 || c.tribe_id != tr.id || c.sector != tr.home_sector || (c.flags & CFLAG_MIMIC)) {
                continue;
            }
            if (c.state == CSTATE_VOTE_YES) yes_cnt++;
            else if (c.state == CSTATE_VOTE_NO) no_cnt++;
        }
        tr.quorum_yes = yes_cnt;
        tr.quorum_no = no_cnt;

        if (tr.quorum_timer == 0) {
            uint8_t topic = tr.quorum_topic;
            simLogChronicle(tr.home_sector, CHRON_POLITICS, EV_QUORUM_VOTE,
                            tr.id, topic, yes_cnt, no_cnt);

            if (yes_cnt > no_cnt) {
                if (topic == 1) {
                    simTryTriggerBridgeBreach(tr.id, tr.home_sector);
                } else if (topic == 2) {
                    // Declare skirmish/hostility against lowest-diplomacy neighbor
                    uint8_t rival = 0xFF;
                    int8_t worst = 100;
                    for (uint8_t j = 0; j < MAX_TRIBES; ++j) {
                        if (j != tr.id && g_world.tribes[j].active && tr.diplomacy[j] < worst) {
                            worst = tr.diplomacy[j];
                            rival = j;
                        }
                    }
                    if (rival < MAX_TRIBES) {
                        tr.diplomacy[rival] = clampI8(tr.diplomacy[rival] - 35, -100, 100);
                        g_world.tribes[rival].diplomacy[tr.id] =
                            clampI8(g_world.tribes[rival].diplomacy[tr.id] - 30, -100, 100);
                    }
                } else if (topic == 3) {
                    tryLaunchExileColony(tr.id, false);
                } else if (topic == 4) {
                    tr.urban_style = static_cast<uint8_t>((tr.urban_style + 1U) % 4U);
                    tr.awareness = clampU8(static_cast<int32_t>(tr.awareness) + 3, 0, 100);
                }
            }

            // Release all voters cleanly
            for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
                Creature& c = g_world.creatures[i];
                if (c.id != 0 && c.tribe_id == tr.id &&
                    (c.state == CSTATE_VOTE_YES || c.state == CSTATE_VOTE_NO)) {
                    c.state = CSTATE_IDLE;
                    c.action_timer = 0;
                }
            }
            tr.quorum_topic = 0;
        }
        return;
    }

    // Periodically initiate a new 40-tick physical vote on Quorum Plaza
    if (tr.population >= 5 &&
        (g_world.header.total_cycles % 95U) == static_cast<uint32_t>(tr.id * 9U) &&
        simRngRange(100) < 35) {
        uint8_t topic = 4;
        if (tr.population >= 13) topic = 3; // Exile expedition
        else if (simRngRange(100) < 45) topic = 1; // Bridge breach
        else {
            for (uint8_t j = 0; j < MAX_TRIBES; ++j) {
                if (j != tr.id && g_world.tribes[j].active && tr.diplomacy[j] < -20) {
                    topic = 2; // War
                    break;
                }
            }
        }

        tr.quorum_topic = topic;
        tr.quorum_timer = 40;
        tr.quorum_yes = 0;
        tr.quorum_no = 0;

        for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
            Creature& c = g_world.creatures[i];
            if (c.id == 0 || c.tribe_id != tr.id || c.sector != tr.home_sector || (c.flags & CFLAG_MIMIC)) {
                continue;
            }
            if (c.state == CSTATE_STASIS || c.state == CSTATE_RITUAL) continue;

            // Creatures vote based on curiosity, morale, resilience, and topic
            bool vote_yes = false;
            if (topic == 1) vote_yes = (c.genes[2] + simRngRange(60) > 155);
            else if (topic == 2) vote_yes = (c.morale < 130 || c.role == ROLE_SENTINEL || simRngRange(100) < 40);
            else if (topic == 3) vote_yes = (c.genes[1] + c.genes[2] > 260 || simRngRange(100) < 55);
            else vote_yes = (simRngRange(100) < 55);

            int8_t dy = static_cast<int8_t>(simRngRange(3)) - 1;
            if (vote_yes) {
                c.state = CSTATE_VOTE_YES;
                c.tx = clampU8(static_cast<int32_t>(px) - 2 - static_cast<int32_t>(simRngRange(2)), 1, SECTOR_W - 2);
                c.ty = clampU8(static_cast<int32_t>(py) + dy, 1, SECTOR_H - 2);
                tr.quorum_yes++;
            } else {
                c.state = CSTATE_VOTE_NO;
                c.tx = clampU8(static_cast<int32_t>(px) + 2 + static_cast<int32_t>(simRngRange(2)), 1, SECTOR_W - 2);
                c.ty = clampU8(static_cast<int32_t>(py) + dy, 1, SECTOR_H - 2);
                tr.quorum_no++;
            }
            c.action_timer = 40;
            c.signal_id = vote_yes ? 1 : 0;
            c.signal_timer = 10;
        }
    }
}

void tickCasteLattice(Tribe& tr) {
    // Enforce strict spatial rings: Sentinels outer perimeter, Builders inner core, Foragers mid-ring
    for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
        Creature& c = g_world.creatures[i];
        if (c.id == 0 || c.tribe_id != tr.id || c.sector != tr.home_sector || (c.flags & CFLAG_MIMIC)) {
            continue;
        }
        if (c.state != CSTATE_IDLE && c.state != CSTATE_MOVE) continue;

        uint8_t dist = static_cast<uint8_t>(absDiffU8(c.x, 10) + absDiffU8(c.y, 6));
        if (c.role == ROLE_SENTINEL) {
            if (dist < 5) {
                uint8_t edge = static_cast<uint8_t>(simRngRange(4));
                if (edge == 0) { c.tx = static_cast<uint8_t>(2 + simRngRange(SECTOR_W - 4)); c.ty = 2; }
                else if (edge == 1) { c.tx = static_cast<uint8_t>(2 + simRngRange(SECTOR_W - 4)); c.ty = SECTOR_H - 3; }
                else if (edge == 2) { c.tx = 2; c.ty = static_cast<uint8_t>(2 + simRngRange(SECTOR_H - 4)); }
                else { c.tx = SECTOR_W - 3; c.ty = static_cast<uint8_t>(2 + simRngRange(SECTOR_H - 4)); }
                c.state = CSTATE_MOVE;
            }
        } else if (c.role == ROLE_BUILDER) {
            if (dist > 3) {
                c.tx = clampU8(10 + static_cast<int32_t>(simRngRange(5)) - 2, 2, SECTOR_W - 3);
                c.ty = clampU8(6 + static_cast<int32_t>(simRngRange(3)) - 1, 2, SECTOR_H - 3);
                c.state = CSTATE_MOVE;
            }
        } else if (c.role == ROLE_FORAGER) {
            if (dist < 3 || dist > 7) {
                int8_t sx = (simRngRange(2) == 0) ? -4 : 4;
                int8_t sy = static_cast<int8_t>(simRngRange(5)) - 2;
                c.tx = clampU8(10 + sx, 2, SECTOR_W - 3);
                c.ty = clampU8(6 + sy, 2, SECTOR_H - 3);
                c.state = CSTATE_MOVE;
            }
        }
    }
}

void tickNomadicPacks(Tribe& tr) {
    // Tight roaming pack orbiting resource fringes during drought/scarcity
    uint32_t phase = (g_world.header.total_cycles / 25U + tr.id * 3U) % 8U;
    static constexpr uint8_t kWayX[8] = {4, 10, 16, 16, 15, 10, 4, 4};
    static constexpr uint8_t kWayY[8] = {3, 2,  3,  6,  10, 10, 9, 6};
    uint8_t wx = kWayX[phase];
    uint8_t wy = kWayY[phase];

    for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
        Creature& c = g_world.creatures[i];
        if (c.id == 0 || c.tribe_id != tr.id || c.sector != tr.home_sector || (c.flags & CFLAG_MIMIC)) {
            continue;
        }
        if (c.state == CSTATE_IDLE || c.state == CSTATE_MOVE) {
            if (absDiffU8(c.x, wx) > 3 || absDiffU8(c.y, wy) > 3) {
                c.tx = clampU8(static_cast<int32_t>(wx) + static_cast<int32_t>(simRngRange(3)) - 1, 1, SECTOR_W - 2);
                c.ty = clampU8(static_cast<int32_t>(wy) + static_cast<int32_t>(simRngRange(3)) - 1, 1, SECTOR_H - 2);
                c.state = CSTATE_MOVE;
            }
        }
    }
}

void tickTributaryHegemony() {
    // 1. Intimidation: strong tribe subjugates weaker neighbor across an OPEN bridge
    for (uint8_t a = 0; a < MAX_TRIBES; ++a) {
        Tribe& ta = g_world.tribes[a];
        if (!ta.active || ta.population < 10) continue;

        for (uint8_t b = 0; b < MAX_TRIBES; ++b) {
            if (a == b) continue;
            Tribe& tb = g_world.tribes[b];
            if (!tb.active || tb.overlord_tribe != 0xFF || ta.overlord_tribe == b) continue;
            if (!isBridgeOpen(g_world.header.bridge_mask, ta.home_sector, tb.home_sector)) continue;

            if (ta.population >= static_cast<uint8_t>(tb.population + 4) &&
                ta.diplomacy[b] < 30 && simRngRange(100) < 18) {
                tb.overlord_tribe = a;
                tb.rebellion_meter = 12;
                ta.diplomacy[b] = clampI8(ta.diplomacy[b] - 15, -100, 100);
                tb.diplomacy[a] = clampI8(tb.diplomacy[a] - 35, -100, 100);
                if (ta.governance != GOV_TRIBUTARY_HEGEMONY) {
                    ta.governance = GOV_TRIBUTARY_HEGEMONY;
                    simLogChronicle(ta.home_sector, CHRON_POLITICS, EV_GOV_SHIFT,
                                    a, GOV_TRIBUTARY_HEGEMONY, 0, 0);
                }
                simLogChronicle(tb.home_sector, CHRON_POLITICS, EV_TRIBUTE_VASSAL, b, a, 0, 0);
                break;
            }
        }
    }

    // 2. Tribute delivery & rebellion overflow
    for (uint8_t b = 0; b < MAX_TRIBES; ++b) {
        Tribe& vassal = g_world.tribes[b];
        if (!vassal.active || vassal.overlord_tribe >= MAX_TRIBES) continue;

        uint8_t ov_id = vassal.overlord_tribe;
        Tribe& overlord = g_world.tribes[ov_id];
        if (!overlord.active) {
            vassal.overlord_tribe = 0xFF;
            vassal.rebellion_meter = 0;
            continue;
        }

        bool open = isBridgeOpen(g_world.header.bridge_mask, vassal.home_sector, overlord.home_sector);
        if (!open) {
            vassal.rebellion_meter = clampU8(static_cast<int32_t>(vassal.rebellion_meter) + 5, 0, 100);
        } else {
            // Dispatch a CSTATE_TRIBUTE carrier from vassal toward overlord's bridge
            uint8_t bx = 10, by = 6;
            findBridgeSideCoord(vassal.home_sector, overlord.home_sector, false, bx, by);

            bool has_carrier = false;
            for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
                Creature& c = g_world.creatures[i];
                if (c.id != 0 && c.tribe_id == b && c.state == CSTATE_TRIBUTE) {
                    has_carrier = true;
                    setCaravanMarker(c.sector, c.x, c.y, 1); // kind 1 = Tribute
                    if (c.sector == overlord.home_sector) {
                        // Tribute delivered!
                        uint8_t r_idx = 0;
                        if (vassal.stockpiles[1] > vassal.stockpiles[r_idx]) r_idx = 1;
                        if (vassal.stockpiles[2] > vassal.stockpiles[r_idx]) r_idx = 2;
                        uint16_t amt = (vassal.stockpiles[r_idx] >= 6) ? 5 : vassal.stockpiles[r_idx];
                        vassal.stockpiles[r_idx] = static_cast<uint16_t>(vassal.stockpiles[r_idx] - amt);
                        overlord.stockpiles[r_idx] = clampU16(overlord.stockpiles[r_idx] + amt, 0, 999);
                        vassal.rebellion_meter = clampU8(
                            static_cast<int32_t>(vassal.rebellion_meter) + 14 +
                                (vassal.population >= overlord.population ? 14 : 0),
                            0, 100);
                        c.sector = vassal.home_sector;
                        c.x = 10;
                        c.y = 6;
                        c.tx = 10;
                        c.ty = 6;
                        c.carry_type = 0;
                        c.carry_amt = 0;
                        c.state = CSTATE_IDLE;
                        c.action_timer = 0;
                    }
                    break;
                }
            }

            if (!has_carrier) {
                for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
                    Creature& c = g_world.creatures[i];
                    if (c.id != 0 && c.tribe_id == b && c.sector == vassal.home_sector &&
                        (c.state == CSTATE_IDLE || c.state == CSTATE_MOVE) &&
                        (c.flags & (CFLAG_ALPHA | CFLAG_ENVOY | CFLAG_MIMIC)) == 0) {
                        c.state = CSTATE_TRIBUTE;
                        c.carry_type = 5; // Tribute
                        c.carry_amt = 5;
                        c.tx = bx;
                        c.ty = by;
                        c.action_timer = 45;
                        setCaravanMarker(vassal.home_sector, c.x, c.y, 1);
                        break;
                    }
                }
            }
        }

        // Rebellion check
        if (vassal.rebellion_meter >= 100) {
            vassal.overlord_tribe = 0xFF;
            vassal.rebellion_meter = 0;
            vassal.diplomacy[ov_id] = -85;
            overlord.diplomacy[b] = -85;

            // Rally Sentinels on both sides
            for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
                Creature& c = g_world.creatures[i];
                if (c.id != 0 && (c.tribe_id == b || c.tribe_id == ov_id) && c.role == ROLE_SENTINEL) {
                    c.state = CSTATE_FIGHT;
                    c.action_timer = 18;
                    c.signal_id = 4;
                    c.signal_timer = 14;
                }
            }
            simLogChronicle(vassal.home_sector, CHRON_POLITICS, EV_VASSAL_REBEL, b, ov_id, 0, 0);
        }
    }
}

// ============================================================================
// Pillar 4: Border Smuggling, Parasitic Mimicry & Border Skirmishes
// ============================================================================

void tickBorderSmuggling() {
    for (uint8_t a = 0; a < MAX_TRIBES; ++a) {
        Tribe& ta = g_world.tribes[a];
        if (!ta.active) continue;

        for (uint8_t b = static_cast<uint8_t>(a + 1U); b < MAX_TRIBES; ++b) {
            Tribe& tb = g_world.tribes[b];
            if (!tb.active) continue;

            int8_t bidx = bridgeIndexBetween(ta.home_sector, tb.home_sector);
            if (bidx < 0) continue;
            // Smuggling happens strictly across LOCKED bridges!
            if ((g_world.header.bridge_mask & (1U << bidx)) != 0) continue;
            if (ta.diplomacy[b] < -55) continue;

            uint8_t ax = 10, ay = 6, bx = 10, by = 6;
            findBridgeSideCoord(ta.home_sector, tb.home_sector, true, ax, ay);
            findBridgeSideCoord(tb.home_sector, ta.home_sector, true, bx, by);

            int16_t scout_a = -1;
            int16_t scout_b = -1;
            for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
                const Creature& c = g_world.creatures[i];
                if (c.id == 0 || (c.flags & CFLAG_MIMIC)) continue;
                if (scout_a < 0 && c.tribe_id == a && c.sector == ta.home_sector &&
                    (c.genes[2] > 125 || c.role == ROLE_TINKERER || c.role == ROLE_TRADER)) {
                    scout_a = i;
                } else if (scout_b < 0 && c.tribe_id == b && c.sector == tb.home_sector &&
                           (c.genes[2] > 125 || c.role == ROLE_TINKERER || c.role == ROLE_TRADER)) {
                    scout_b = i;
                }
            }

            if (scout_a >= 0 && scout_b >= 0 && simRngRange(100) < 28) {
                Creature& ca = g_world.creatures[scout_a];
                Creature& cb = g_world.creatures[scout_b];
                ca.state = CSTATE_SMUGGLE;
                ca.tx = ax;
                ca.ty = ay;
                ca.action_timer = 18;
                ca.signal_id = 2;
                ca.signal_timer = 14;

                cb.state = CSTATE_SMUGGLE;
                cb.tx = bx;
                cb.ty = by;
                cb.action_timer = 18;
                cb.signal_id = 2;
                cb.signal_timer = 14;

                setCaravanMarker(ta.home_sector, ax, ay, 2); // kind 2 = Smuggle
                setCaravanMarker(tb.home_sector, bx, by, 2);

                // Toss biome resources across the locked border
                uint8_t res_a = (g_world.sector_biomes[ta.home_sector] == BIOME_CRYSTAL) ? 1
                              : (g_world.sector_biomes[ta.home_sector] == BIOME_CIRCUIT) ? 2
                                                                                          : 0;
                uint8_t res_b = (g_world.sector_biomes[tb.home_sector] == BIOME_CRYSTAL) ? 1
                              : (g_world.sector_biomes[tb.home_sector] == BIOME_CIRCUIT) ? 2
                                                                                          : 0;
                ta.stockpiles[res_b] = clampU16(ta.stockpiles[res_b] + 4, 0, 999);
                tb.stockpiles[res_a] = clampU16(tb.stockpiles[res_a] + 4, 0, 999);

                // Chance to toss a secret Alchemy formula across!
                uint16_t diff_ab = static_cast<uint16_t>(ta.alchemy_mask & ~tb.alchemy_mask);
                if (diff_ab != 0 && simRngRange(100) < 35) {
                    for (uint8_t bit = 0; bit < NUM_ALCHEMY_FORMULAS; ++bit) {
                        if (diff_ab & (1U << bit)) {
                            tb.alchemy_mask |= static_cast<uint16_t>(1U << bit);
                            break;
                        }
                    }
                }
                uint16_t diff_ba = static_cast<uint16_t>(tb.alchemy_mask & ~ta.alchemy_mask);
                if (diff_ba != 0 && simRngRange(100) < 35) {
                    for (uint8_t bit = 0; bit < NUM_ALCHEMY_FORMULAS; ++bit) {
                        if (diff_ba & (1U << bit)) {
                            ta.alchemy_mask |= static_cast<uint16_t>(1U << bit);
                            break;
                        }
                    }
                }

                ta.smuggle_count++;
                tb.smuggle_count++;
                ta.diplomacy[b] = clampI8(ta.diplomacy[b] + 2, -100, 100);
                tb.diplomacy[a] = clampI8(tb.diplomacy[a] + 2, -100, 100);

                if ((ta.smuggle_count % 3U) == 1U) {
                    simLogChronicle(ta.home_sector, CHRON_TRADE, EV_BORDER_SMUGGLE, a, b, 0, 0);
                }
            }
        }
    }
}

void tickParasiticMimicry() {
    // 1. Dispatch new mimic infiltrators from starving or hostile tribes across OPEN bridges
    if (((g_world.header.total_cycles >> 2) % 9U) == 0) {
        for (uint8_t a = 0; a < MAX_TRIBES; ++a) {
            Tribe& ta = g_world.tribes[a];
            if (!ta.active || ta.population < 5) continue;

            // Check if tribe A already has an active mimic deployed
            bool has_mimic = false;
            for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
                if (g_world.creatures[i].id != 0 &&
                    (g_world.creatures[i].flags & CFLAG_MIMIC) &&
                    g_world.creatures[i].origin_tribe == a) {
                    has_mimic = true;
                    break;
                }
            }
            if (has_mimic) continue;

            for (uint8_t b = 0; b < MAX_TRIBES; ++b) {
                if (a == b) continue;
                Tribe& tb = g_world.tribes[b];
                if (!tb.active) continue;
                if (!isBridgeOpen(g_world.header.bridge_mask, ta.home_sector, tb.home_sector)) continue;

                bool motivated = (ta.stockpiles[0] < 12 && tb.stockpiles[0] > 18) ||
                                 (ta.diplomacy[b] < -20);
                if (!motivated || simRngRange(100) >= 24) continue;

                for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
                    Creature& c = g_world.creatures[i];
                    if (c.id != 0 && c.tribe_id == a && c.sector == ta.home_sector &&
                        (c.flags & (CFLAG_ALPHA | CFLAG_ENVOY | CFLAG_MIMIC)) == 0 &&
                        (c.role == ROLE_FORAGER || c.role == ROLE_TINKERER)) {
                        uint8_t ex = 10, ey = 6;
                        findBridgeSideCoord(tb.home_sector, ta.home_sector, true, ex, ey);
                        c.origin_tribe = a;
                        c.tribe_id = b; // Adopt victim's disguise
                        c.role = ROLE_INFILTRATOR;
                        c.flags |= CFLAG_MIMIC;
                        c.state = CSTATE_MIMIC;
                        c.sector = tb.home_sector;
                        c.x = ex;
                        c.y = ey;
                        c.tx = 10;
                        c.ty = 6;
                        c.action_timer = 75;
                        break;
                    }
                }
                break;
            }
        }
    }

    // 2. Run active mimics: siphon stockpiles & check Sentinel detection
    for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
        Creature& m = g_world.creatures[i];
        if (m.id == 0 || (m.flags & CFLAG_MIMIC) == 0) continue;

        uint8_t victim_id = m.tribe_id;
        uint8_t origin_id = m.origin_tribe;
        if (victim_id >= MAX_TRIBES || origin_id >= MAX_TRIBES ||
            !g_world.tribes[victim_id].active || !g_world.tribes[origin_id].active) {
            m.flags &= static_cast<uint8_t>(~CFLAG_MIMIC);
            m.tribe_id = origin_id;
            m.role = ROLE_FORAGER;
            m.state = CSTATE_IDLE;
            continue;
        }

        Tribe& victim = g_world.tribes[victim_id];
        Tribe& origin = g_world.tribes[origin_id];

        // Siphon stockpiles while near victim core (runs inside 4-tick cadence)
        if (m.sector == victim.home_sector &&
            absDiffU8(m.x, 10) <= 3 && absDiffU8(m.y, 6) <= 3 &&
            (((g_world.header.total_cycles >> 2) % 3U) == 0)) {
            uint8_t best_r = 0;
            if (victim.stockpiles[1] > victim.stockpiles[best_r]) best_r = 1;
            if (victim.stockpiles[2] > victim.stockpiles[best_r]) best_r = 2;
            if (victim.stockpiles[best_r] > 2) {
                victim.stockpiles[best_r] = static_cast<uint16_t>(victim.stockpiles[best_r] - 3);
                origin.stockpiles[best_r] = clampU16(origin.stockpiles[best_r] + 3, 0, 999);
            }
            m.tx = clampU8(10 + static_cast<int32_t>(simRngRange(5)) - 2, 2, SECTOR_W - 3);
            m.ty = clampU8(6 + static_cast<int32_t>(simRngRange(5)) - 2, 2, SECTOR_H - 3);
        }

        // Sentinel detection check!
        bool detected = false;
        uint32_t detect_chance = (victim.governance == GOV_CASTE_LATTICE) ? 34U : 18U;
        for (uint8_t j = 0; j < MAX_CREATURES; ++j) {
            Creature& s = g_world.creatures[j];
            if (s.id == 0 || s.id == m.id || s.sector != m.sector) continue;
            if (s.tribe_id != victim_id || (s.flags & CFLAG_MIMIC)) continue;
            if (s.role != ROLE_SENTINEL && s.role != ROLE_ALPHA && s.role != ROLE_ELDER) continue;

            if (absDiffU8(s.x, m.x) <= 2 && absDiffU8(s.y, m.y) <= 2 &&
                simRngRange(100) < detect_chance) {
                detected = true;
                s.state = CSTATE_FIGHT;
                s.action_timer = 12;
                s.tx = m.x;
                s.ty = m.y;
                s.signal_id = 4;
                s.signal_timer = 16;

                // Expose mimic, injure it, collapse diplomacy!
                m.flags &= static_cast<uint8_t>(~CFLAG_MIMIC);
                m.tribe_id = origin_id;
                m.role = ROLE_FORAGER;
                m.state = CSTATE_FLEE;
                m.action_timer = 22;
                m.energy = (m.energy > 45) ? static_cast<uint8_t>(m.energy - 45) : 10;
                findBridgeSideCoord(victim.home_sector, origin.home_sector, false, m.tx, m.ty);

                victim.diplomacy[origin_id] = clampI8(victim.diplomacy[origin_id] - 45, -100, 100);
                origin.diplomacy[victim_id] = clampI8(origin.diplomacy[victim_id] - 30, -100, 100);
                if (victim.trade_partner == origin_id) victim.trade_partner = 0xFF;
                if (origin.trade_partner == victim_id) origin.trade_partner = 0xFF;

                simLogChronicle(victim.home_sector, CHRON_POLITICS, EV_MIMIC_DETECTED,
                                victim_id, origin_id, 0, 0);
                break;
            }
        }

        // Exfiltrate cleanly when mission timer expires
        if (!detected && m.action_timer == 0) {
            m.flags &= static_cast<uint8_t>(~CFLAG_MIMIC);
            m.tribe_id = origin_id;
            m.role = ROLE_FORAGER;
            m.sector = origin.home_sector;
            m.x = 10;
            m.y = 6;
            m.tx = 10;
            m.ty = 6;
            m.state = CSTATE_IDLE;
        }
    }
}

void tickHostileSkirmishes() {
    for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
        Creature& a = g_world.creatures[i];
        if (a.id == 0 || (a.flags & CFLAG_MIMIC)) continue;
        if (a.tribe_id >= MAX_TRIBES || !g_world.tribes[a.tribe_id].active) continue;

        for (uint8_t j = static_cast<uint8_t>(i + 1U); j < MAX_CREATURES; ++j) {
            Creature& b = g_world.creatures[j];
            if (b.id == 0 || b.sector != a.sector || (b.flags & CFLAG_MIMIC)) continue;
            if (b.tribe_id == a.tribe_id || b.tribe_id >= MAX_TRIBES) continue;
            if (!g_world.tribes[b.tribe_id].active) continue;

            if (absDiffU8(a.x, b.x) <= 1 && absDiffU8(a.y, b.y) <= 1) {
                int8_t dip = g_world.tribes[a.tribe_id].diplomacy[b.tribe_id];
                if (dip < -50) {
                    a.state = CSTATE_FIGHT;
                    b.state = CSTATE_FIGHT;
                    a.action_timer = 6;
                    b.action_timer = 6;
                    uint8_t dmg_a = static_cast<uint8_t>(24 - (a.genes[4] >> 4));
                    uint8_t dmg_b = static_cast<uint8_t>(24 - (b.genes[4] >> 4));
                    a.energy = (a.energy > dmg_a) ? static_cast<uint8_t>(a.energy - dmg_a) : 0;
                    b.energy = (b.energy > dmg_b) ? static_cast<uint8_t>(b.energy - dmg_b) : 0;
                }
            }
        }
    }
}

void decayStaleCaravanMarkers() {
    for (uint8_t s = 0; s < WORLD_SECTORS; ++s) {
        for (uint8_t k = 0; k < 2; ++k) {
            if (g_world.overlays[s].caravans[k].active && simRngRange(100) < 25) {
                g_world.overlays[s].caravans[k].active = 0;
            }
        }
    }
}

} // namespace

// ============================================================================
// Public Politics & Economy API (src/sim/politics_economy.cpp)
// ============================================================================

void simSpreadDiplomacyAndTrade(uint8_t tribe_a, uint8_t tribe_b) {
    if (tribe_a >= MAX_TRIBES || tribe_b >= MAX_TRIBES || tribe_a == tribe_b) return;
    Tribe& ta = g_world.tribes[tribe_a];
    Tribe& tb = g_world.tribes[tribe_b];
    if (!ta.active || !tb.active) return;

    bool open = isBridgeOpen(g_world.header.bridge_mask, ta.home_sector, tb.home_sector);
    bool crystal_link = ((ta.necro_mask & NECRO_CRYSTAL_ARCHIVE) != 0) &&
                        ((tb.necro_mask & NECRO_CRYSTAL_ARCHIVE) != 0);

    if (!open && !crystal_link) return;

    int32_t delta = 0;
    if (ta.primary_cult_id != 0xFF && ta.primary_cult_id == tb.primary_cult_id) {
        delta += 4;
    }
    if (g_world.sector_biomes[ta.home_sector] != g_world.sector_biomes[tb.home_sector] && open) {
        delta += 3;
    }
    if (tribeHasTaboo(ta, TABOO_XENOPHOBIA) || tribeHasTaboo(tb, TABOO_XENOPHOBIA)) {
        delta -= 6;
    }
    if (crystal_link && !open) {
        delta += 2; // Crystal Archive links unbridged sectors
    }

    ta.diplomacy[tribe_b] = clampI8(static_cast<int32_t>(ta.diplomacy[tribe_b]) + delta, -100, 100);
    tb.diplomacy[tribe_a] = clampI8(static_cast<int32_t>(tb.diplomacy[tribe_a]) + delta, -100, 100);

    if (!open) return;

    // Asymmetric Barter Caravans across open bridges
    if (ta.diplomacy[tribe_b] >= -10 && tb.diplomacy[tribe_a] >= -10 &&
        g_world.sector_biomes[ta.home_sector] != g_world.sector_biomes[tb.home_sector]) {
        if (ta.trade_partner != tribe_b) {
            ta.trade_partner = tribe_b;
            tb.trade_partner = tribe_a;
            simLogChronicle(ta.home_sector, CHRON_TRADE, EV_CARAVAN_ROUTE, tribe_a, tribe_b, 0, 0);
        }

        // Determine each tribe's surplus resource
        uint8_t surp_a = 0;
        if (ta.stockpiles[1] > ta.stockpiles[surp_a]) surp_a = 1;
        if (ta.stockpiles[2] > ta.stockpiles[surp_a]) surp_a = 2;

        uint8_t surp_b = 0;
        if (tb.stockpiles[1] > tb.stockpiles[surp_b]) surp_b = 1;
        if (tb.stockpiles[2] > tb.stockpiles[surp_b]) surp_b = 2;

        if (surp_a != surp_b && ta.stockpiles[surp_a] >= 8 && tb.stockpiles[surp_b] >= 8) {
            ta.stockpiles[surp_a] = static_cast<uint16_t>(ta.stockpiles[surp_a] - 4);
            tb.stockpiles[surp_b] = static_cast<uint16_t>(tb.stockpiles[surp_b] - 4);
            ta.stockpiles[surp_b] = clampU16(ta.stockpiles[surp_b] + 5, 0, 999);
            tb.stockpiles[surp_a] = clampU16(tb.stockpiles[surp_a] + 5, 0, 999);

            ta.diplomacy[tribe_b] = clampI8(ta.diplomacy[tribe_b] + 3, -100, 100);
            tb.diplomacy[tribe_a] = clampI8(tb.diplomacy[tribe_a] + 3, -100, 100);

            // Designate a visible ROLE_TRADER caravan creature & CaravanMarker
            uint8_t bx = 10, by = 6;
            findBridgeSideCoord(ta.home_sector, tb.home_sector, true, bx, by);
            for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
                Creature& c = g_world.creatures[i];
                if (c.id != 0 && c.tribe_id == tribe_a && c.sector == ta.home_sector &&
                    (c.flags & (CFLAG_ALPHA | CFLAG_ENVOY | CFLAG_MIMIC)) == 0 &&
                    (c.role == ROLE_TRADER || c.role == ROLE_FORAGER)) {
                    c.role = ROLE_TRADER;
                    c.tx = bx;
                    c.ty = by;
                    c.state = CSTATE_MOVE;
                    c.signal_id = 1;
                    c.signal_timer = 12;
                    setCaravanMarker(ta.home_sector, c.x, c.y, 0); // kind 0 = Barter
                    setCaravanMarker(tb.home_sector, 10, 6, 0);
                    break;
                }
            }
        }
    }
}

void simHandleTribeCollapse(uint8_t tribe_id) {
    if (tribe_id >= MAX_TRIBES || !g_world.tribes[tribe_id].active) return;

    Tribe& tr = g_world.tribes[tribe_id];
    uint8_t home_sec = tr.home_sector;

    // Convert ALL buildings belonging to the collapsed tribe into cracked mossy ruins
    // (enabling Necro-Architecture discovery instead of erasing history!)
    for (uint8_t s = 0; s < WORLD_SECTORS; ++s) {
        for (uint16_t i = 0; i < SECTOR_TILES; ++i) {
            Tile& tl = g_world.tiles[s][i];
            if (tl.ownerTribe() == tribe_id && tl.bldgId() != BLDG_NONE) {
                tl.setBldgState(BSTATE_RUIN);
                tl.setOwnerTribe(15); // Mark as ancient ruin studyable by future tribes
                if (tl.terrain() != TERRAIN_WATER &&
                    tl.terrain() != TERRAIN_BRIDGE_LOCK &&
                    tl.terrain() != TERRAIN_BRIDGE_OPEN &&
                    tl.terrain() != TERRAIN_ANOMALY) {
                    tl.setTerrain(TERRAIN_RUIN_FLOOR);
                }
            }
        }
    }

    // Release vassals & clear trade links
    for (uint8_t j = 0; j < MAX_TRIBES; ++j) {
        if (g_world.tribes[j].overlord_tribe == tribe_id) {
            g_world.tribes[j].overlord_tribe = 0xFF;
            g_world.tribes[j].rebellion_meter = 0;
        }
        if (g_world.tribes[j].trade_partner == tribe_id) {
            g_world.tribes[j].trade_partner = 0xFF;
        }
    }

    // Release tamed Micro-Fauna back to the wild
    for (uint8_t f = 0; f < MAX_FAUNA; ++f) {
        if (g_world.fauna[f].active && g_world.fauna[f].tamed_tribe_id == tribe_id) {
            g_world.fauna[f].tamed_tribe_id = 0xFF;
            g_world.fauna[f].state = 0;
        }
    }

    // Log collapse while tr.name is still preserved for chronicle formatting
    simLogChronicle(home_sec, CHRON_POLITICS, EV_TRIBE_COLLAPSE, tribe_id, 0, 0, 0);

    tr.active = 0;
    tr.population = 0;
    tr.alpha_id = 0;
    tr.quorum_timer = 0;
    tr.quorum_topic = 0;
    tr.trade_partner = 0xFF;
    tr.overlord_tribe = 0xFF;

    // Count remaining active tribes; if universe went wholly silent, record extinction in NVS meta
    bool any_alive = false;
    for (uint8_t t = 0; t < MAX_TRIBES; ++t) {
        if (g_world.tribes[t].active) {
            any_alive = true;
            break;
        }
    }
    if (!any_alive) {
        g_meta.total_extinctions++;
        storageSaveMeta();
    }
}

void simTickPoliticsAndEconomy() {
    uint32_t cyc = g_world.header.total_cycles;

    // Per-tick responsive political mechanics: Quorum 40-tick countdown & Pulse-Hegemony Alpha
    for (uint8_t t = 0; t < MAX_TRIBES; ++t) {
        Tribe& tr = g_world.tribes[t];
        if (!tr.active) continue;

        if (tr.governance == GOV_ALGORITHMIC_QUORUM) {
            tickAlgorithmicQuorum(tr);
        } else if (tr.governance == GOV_PULSE_HEGEMONY && (cyc & 3U) == 0) {
            tickPulseHegemony(tr);
        } else if (tr.governance == GOV_CASTE_LATTICE && (cyc % 12U) == static_cast<uint32_t>(t)) {
            tickCasteLattice(tr);
        } else if (tr.governance == GOV_NOMADIC_PACKS && (cyc % 10U) == static_cast<uint32_t>(t)) {
            tickNomadicPacks(tr);
        } else if (tr.governance == GOV_MYCELIAL_CONSENSUS && (cyc % 16U) == static_cast<uint32_t>(t)) {
            // Gentle morale sharing across mycelial network
            for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
                Creature& c = g_world.creatures[i];
                if (c.id != 0 && c.tribe_id == t && (c.flags & CFLAG_MIMIC) == 0) {
                    if (c.morale < tr.morale_avg) c.morale++;
                }
            }
        }
    }

    // Governance evolution check (staggered across tribes)
    if ((cyc % 15U) == 0) {
        uint8_t t = static_cast<uint8_t>((cyc / 15U) % MAX_TRIBES);
        if (g_world.tribes[t].active) {
            evolveGovernance(g_world.tribes[t]);
        }
    }

    // Diplomacy & Barter Caravans
    if ((cyc % 25U) == 5U) {
        decayStaleCaravanMarkers();
        for (uint8_t a = 0; a < MAX_TRIBES; ++a) {
            if (!g_world.tribes[a].active) continue;
            for (uint8_t b = static_cast<uint8_t>(a + 1U); b < MAX_TRIBES; ++b) {
                if (!g_world.tribes[b].active) continue;
                simSpreadDiplomacyAndTrade(a, b);
            }
        }
    }

    // Tributary Hegemony & Vassal Tribute / Rebellion
    if ((cyc % 20U) == 10U) {
        tickTributaryHegemony();
    }

    // Border Smuggling across locked gates
    if ((cyc % 30U) == 15U) {
        tickBorderSmuggling();
    }

    // Parasitic Mimicry & Sentinel Detection
    if ((cyc & 3U) == 2U) {
        tickParasiticMimicry();
    }

    // Hostile Skirmishes & Optional Warband Conquest
    if ((cyc % 8U) == 0) {
        tickHostileSkirmishes();

        // Optional emergent warfare: tribes with hostility <= -45 send raiding warbands across open bridges
        for (uint8_t a = 0; a < MAX_TRIBES; ++a) {
            Tribe& ta = g_world.tribes[a];
            if (!ta.active || ta.population < 5) continue;

            // Find an active enemy with open bridge
            uint8_t enemy = 0xFF;
            for (uint8_t b = 0; b < MAX_TRIBES; ++b) {
                if (b == a || !g_world.tribes[b].active) continue;
                if (ta.diplomacy[b] <= -45 &&
                    isBridgeOpen(g_world.header.bridge_mask, ta.home_sector, g_world.tribes[b].home_sector)) {
                    enemy = b;
                    break;
                }
            }
            if (enemy >= MAX_TRIBES) continue;
            Tribe& tb = g_world.tribes[enemy];

            // Rally up to 3 soldiers into CSTATE_RAID if not already raiding
            uint8_t active_raiders = 0;
            for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
                if (g_world.creatures[i].id != 0 && g_world.creatures[i].tribe_id == a &&
                    g_world.creatures[i].state == CSTATE_RAID) {
                    active_raiders++;
                }
            }
            if (active_raiders < 2 && simRngRange(100) < 18) {
                for (uint8_t i = 0; i < MAX_CREATURES && active_raiders < 3; ++i) {
                    Creature& c = g_world.creatures[i];
                    if (c.id != 0 && c.tribe_id == a && c.sector == ta.home_sector &&
                        c.role == ROLE_SENTINEL && c.state != CSTATE_RAID && c.state != CSTATE_SLEEP) {
                        c.state = CSTATE_RAID;
                        c.action_timer = 140;
                        active_raiders++;
                    }
                }
            }

            // Direct active raiders: march across bridge, fight defenders, and CONQUER enemy buildings!
            for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
                Creature& r = g_world.creatures[i];
                if (r.id == 0 || r.tribe_id != a || r.state != CSTATE_RAID) continue;

                if (r.sector == ta.home_sector) {
                    // Aim directly at the open bridge gate tile leading to enemy sector
                    uint8_t gx = 10, gy = 6;
                    findBridgeSideCoord(ta.home_sector, tb.home_sector, false, gx, gy);
                    r.tx = gx;
                    r.ty = gy;
                } else if (r.sector == tb.home_sector) {
                    // Look for nearest enemy defender or enemy building to conquer
                    bool engaged = false;
                    for (uint8_t j = 0; j < MAX_CREATURES; ++j) {
                        Creature& d = g_world.creatures[j];
                        if (d.id != 0 && d.sector == r.sector && d.tribe_id == enemy) {
                            uint8_t dist = static_cast<uint8_t>(absDiffU8(d.x, r.x) + absDiffU8(d.y, r.y));
                            if (dist <= 1) {
                                // Live combat clash!
                                uint8_t dmg_r = static_cast<uint8_t>(18 + (r.genes[4] >> 4));
                                uint8_t dmg_d = static_cast<uint8_t>(12 + (d.genes[4] >> 4));
                                d.energy = (d.energy > dmg_r) ? static_cast<uint8_t>(d.energy - dmg_r) : 0;
                                r.energy = (r.energy > dmg_d) ? static_cast<uint8_t>(r.energy - dmg_d) : 0;
                                d.state = CSTATE_FIGHT;
                                d.tx = r.x; d.ty = r.y;
                                d.action_timer = 10;
                                gfxSpawnVisualFx(r.sector, d.x, d.y, VFX_CLASH);
                                engaged = true;
                                break;
                            } else if (dist <= 4) {
                                r.tx = d.x; r.ty = d.y;
                                engaged = true;
                            }
                        }
                    }

                    // If adjacent to an enemy building, CONQUER it!
                    if (!engaged) {
                        uint8_t target_bx = 10, target_by = 6, best_d = 255;
                        for (uint8_t yy = 1; yy < SECTOR_H - 1; ++yy) {
                            for (uint8_t xx = 1; xx < SECTOR_W - 1; ++xx) {
                                Tile& bt = g_world.tiles[r.sector][tileIndex(xx, yy)];
                                if (bt.bldgId() != BLDG_NONE && bt.bldgState() != BSTATE_RUIN &&
                                    bt.ownerTribe() == enemy) {
                                    uint8_t d = static_cast<uint8_t>(absDiffU8(xx, r.x) + absDiffU8(yy, r.y));
                                    if (d <= 1) {
                                        bt.setOwnerTribe(a); // CONQUERED!
                                        gfxSpawnVisualFx(r.sector, xx, yy, VFX_CONQUER);
                                        if (tb.stockpiles[0] >= 5) {
                                            tb.stockpiles[0] -= 5;
                                            ta.stockpiles[0] = clampU16(ta.stockpiles[0] + 5, 0, 999);
                                        }
                                        engaged = true;
                                        break;
                                    } else if (d < best_d) {
                                        best_d = d; target_bx = xx; target_by = yy;
                                    }
                                }
                            }
                            if (engaged) break;
                        }
                        if (!engaged && best_d < 255) {
                            r.tx = target_bx;
                            r.ty = target_by;
                        } else if (!engaged) {
                            // All enemy buildings conquered -> victory! Return home or occupy
                            r.state = CSTATE_IDLE;
                        }
                    }
                } else {
                    r.state = CSTATE_IDLE;
                }
            }
        }
    }

    // Exile & Colonization for overcrowded (>22 pop) or fractured tribes
    if ((cyc % 40U) == 20U) {
        for (uint8_t t = 0; t < MAX_TRIBES; ++t) {
            Tribe& tr = g_world.tribes[t];
            if (!tr.active) continue;
            if (tr.population > 22) {
                tryLaunchExileColony(t, false);
            } else if (tr.morale_avg < 75 && tr.population >= 10 && tr.schism_cooldown == 0) {
                if (simRngRange(100) < 35) {
                    tryLaunchExileColony(t, true);
                }
            }
        }
    }
}
