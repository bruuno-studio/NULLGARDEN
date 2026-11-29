// NULLGARDEN - Section 6: Uncanny Meta-Hardware & Observer Layer
// Observer Mythos, Rumor Contagion, Bidirectional Visual Signal Dialect,
// Touch Scars, LDR Eclipse Vigils, Save-Scum Deja Vu, Subtle HUD Erosion,
// Parasitic Tribe Petitions, and Save-File Signal Residue.
// Strictly zero dynamic allocation inside simulation ticks.

#include "sim_api.h"
#include <stdio.h>
#include <stdint.h>
#include <stddef.h>

namespace {

static const char* const kArchetypeNames[4] = {
    "Caretaker",
    "Absent Sky",
    "Eraser",
    "Architect"
};

// Track edge transitions of hardware sensors inside simTickObserverMeta
static uint8_t s_prev_eclipse = 0;
static uint8_t s_prev_uplink  = 0;
static bool    s_sensor_init  = false;

inline uint8_t clampU8Add(uint8_t val, uint8_t add, uint8_t hi) {
    uint16_t s = static_cast<uint16_t>(val) + add;
    return (s > hi) ? hi : static_cast<uint8_t>(s);
}

inline uint8_t clampU8Sub(uint8_t val, uint8_t sub) {
    return (val > sub) ? static_cast<uint8_t>(val - sub) : 0;
}

inline int8_t clampI8(int16_t v) {
    if (v > 100) return 100;
    if (v < -100) return -100;
    return static_cast<int8_t>(v);
}

inline int16_t clampRep(int32_t v) {
    if (v > 1000) return 1000;
    if (v < -1000) return -1000;
    return static_cast<int16_t>(v);
}

inline uint8_t absDiffU8(uint8_t a, uint8_t b) {
    return (a >= b) ? static_cast<uint8_t>(a - b) : static_cast<uint8_t>(b - a);
}

void resolveObserverArchetype(Tribe& t) {
    if (t.observer_fear >= 52 && t.observer_fear > static_cast<uint8_t>(t.observer_trust + 8U)) {
        t.observer_archetype = OBS_ERASER;
    } else if (t.observer_trust >= 48 && t.observer_dependency >= 32) {
        t.observer_archetype = OBS_CARETAKER;
    } else if (t.awareness >= 45 &&
               (t.observer_trust >= 30 || g_meta.timeline_rewinds > 0 || g_world.header.bridge_mask != 0)) {
        t.observer_archetype = OBS_ARCHITECT;
    } else if (t.observer_trust < 30 && t.observer_fear < 30) {
        t.observer_archetype = OBS_ABSENT_SKY;
    } else if (t.observer_trust >= t.observer_fear) {
        t.observer_archetype = OBS_CARETAKER;
    } else {
        t.observer_archetype = OBS_ERASER;
    }
}

bool tribeHasIntactBuilding(uint8_t tribe_id, uint8_t sector, uint8_t bldg_id) {
    if (sector >= WORLD_SECTORS) return false;
    for (uint16_t idx = 0; idx < SECTOR_TILES; ++idx) {
        const Tile& tl = g_world.tiles[sector][idx];
        if (tl.bldgId() == bldg_id && tl.bldgState() != BSTATE_RUIN) {
            if (tl.ownerTribe() == tribe_id || tl.ownerTribe() == 15) {
                return true;
            }
        }
    }
    return false;
}

bool tribePresentInSector(uint8_t tid, uint8_t sector) {
    if (tid >= MAX_TRIBES || !g_world.tribes[tid].active) return false;
    if (g_world.tribes[tid].home_sector == sector) return true;
    for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
        const Creature& c = g_world.creatures[i];
        if (c.id != 0 && c.tribe_id == tid && c.sector == sector) {
            return true;
        }
    }
    return false;
}

void nudgeCreatureAway(Creature& c, uint8_t from_x, uint8_t from_y) {
    int16_t dx = static_cast<int16_t>(c.x) - static_cast<int16_t>(from_x);
    int16_t dy = static_cast<int16_t>(c.y) - static_cast<int16_t>(from_y);
    int16_t tx = static_cast<int16_t>(c.x) + ((dx >= 0) ? 2 : -2);
    int16_t ty = static_cast<int16_t>(c.y) + ((dy >= 0) ? 2 : -2);
    if (tx < 0) tx = 0;
    if (tx >= SECTOR_W) tx = SECTOR_W - 1;
    if (ty < 0) ty = 0;
    if (ty >= SECTOR_H) ty = SECTOR_H - 1;
    c.tx = static_cast<uint8_t>(tx);
    c.ty = static_cast<uint8_t>(ty);
}

void bindPendingSignal(Tribe& t, int8_t delta, uint8_t sector) {
    if (t.last_signal_seen >= NUM_SIGNALS || t.last_signal_age > 36) return;

    uint8_t sig = t.last_signal_seen;
    int8_t prev = t.signal_dialect[sig];
    int8_t next = clampI8(static_cast<int16_t>(prev) + delta);
    t.signal_dialect[sig] = next;
    t.last_signal_seen = 0xFF;

    bool crossed_pos = (prev < 20 && next >= 20);
    bool crossed_neg = (prev > -20 && next <= -20);
    if (crossed_pos || crossed_neg) {
        uint16_t valence_u = static_cast<uint16_t>(static_cast<int16_t>(next) + 100);
        simLogChronicle(sector, CHRON_META, EV_SIGNAL_BOUND,
                        t.id, sig, valence_u, crossed_pos ? 1U : 0U);
    }
}

const char* bridgeDirectionName(uint8_t home_sec, uint8_t bridge_idx) {
    if (bridge_idx >= NUM_BRIDGES) return "Border";
    uint8_t a = 0, b = 0;
    bridgeEndpoints(bridge_idx, a, b);
    uint8_t other = (a == home_sec) ? b : a;
    int8_t dr = static_cast<int8_t>(other / WORLD_GRID_DIM) - static_cast<int8_t>(home_sec / WORLD_GRID_DIM);
    int8_t dc = static_cast<int8_t>(other % WORLD_GRID_DIM) - static_cast<int8_t>(home_sec % WORLD_GRID_DIM);
    if (dr < 0) return "North";
    if (dr > 0) return "South";
    if (dc < 0) return "West";
    if (dc > 0) return "East";
    return "Border";
}

const char* resourceCommonName(uint8_t res_type) {
    switch (res_type) {
        case RES_ORGANIC: return "Spores";
        case RES_CRYSTAL: return "Quartz";
        case RES_CIRCUIT: return "Silicon";
        default:          return "Materials";
    }
}

uint8_t biomePrimaryResource(uint8_t biome) {
    switch (biome) {
        case BIOME_CRYSTAL: return RES_CRYSTAL;
        case BIOME_CIRCUIT:
        case BIOME_ARID:    return RES_CIRCUIT;
        case BIOME_MEADOW:
        case BIOME_FUNGAL:
        default:            return RES_ORGANIC;
    }
}

void tickSensorTransitions() {
    uint8_t cur_eclipse = g_world.header.eclipse_active ? 1U : 0U;
    uint8_t cur_uplink  = g_world.header.uplink_active ? 1U : 0U;

    if (!s_sensor_init) {
        s_prev_eclipse = cur_eclipse;
        s_prev_uplink  = cur_uplink;
        s_sensor_init  = true;
        return;
    }

    // LDR Eclipse rising edge -> high-awareness tribes freeze in CSTATE_VIGIL facing center glass
    if (cur_eclipse && !s_prev_eclipse) {
        uint8_t best_tid = 0xFF;
        uint8_t best_aw = 0;

        for (uint8_t tid = 0; tid < MAX_TRIBES; ++tid) {
            Tribe& t = g_world.tribes[tid];
            if (!t.active || t.home_sector >= WORLD_SECTORS) continue;

            uint8_t biome = g_world.sector_biomes[t.home_sector];
            int8_t outcome = (biome == BIOME_FUNGAL) ? 24 : -18;
            simRecordApophenia(tid, TRIG_LDR_SHIFT, outcome);

            bool dark_cult = (t.primary_cult_id < MAX_CULTS &&
                              g_world.cults[t.primary_cult_id].active == 1 &&
                              (g_world.cults[t.primary_cult_id].cosmology == COSMO_PHOTONIC_BREATH ||
                               g_world.cults[t.primary_cult_id].ritual == RIT_ECLIPSE_NOCTURNE));

            if (t.awareness >= 35 || dark_cult) {
                t.awareness = clampU8Add(t.awareness, 2, 100);
                for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
                    Creature& c = g_world.creatures[i];
                    if (c.id == 0 || c.tribe_id != tid) continue;
                    if (c.state == CSTATE_FLEE || c.state == CSTATE_FIGHT) continue;
                    c.state = CSTATE_VIGIL;
                    c.tx = SECTOR_W / 2;
                    c.ty = SECTOR_H / 2;
                    c.action_timer = 18;
                }
                if (t.awareness >= best_aw) {
                    best_aw = t.awareness;
                    best_tid = tid;
                }
            }
        }

        if (best_tid < MAX_TRIBES) {
            simLogChronicle(g_world.tribes[best_tid].home_sector, CHRON_META, EV_ECLIPSE_RITUAL,
                            best_tid, g_world.header.ambient_light, 0, 0);
        }
    } else if (!cur_eclipse && s_prev_eclipse) {
        // Light returns
        for (uint8_t tid = 0; tid < MAX_TRIBES; ++tid) {
            Tribe& t = g_world.tribes[tid];
            if (!t.active || t.home_sector >= WORLD_SECTORS) continue;
            if (t.awareness >= 30) {
                simRecordApophenia(tid, TRIG_LDR_SHIFT, 16);
            }
        }
    }

    // Wi-Fi Uplink rising edge
    if (cur_uplink && !s_prev_uplink) {
        for (uint8_t tid = 0; tid < MAX_TRIBES; ++tid) {
            Tribe& t = g_world.tribes[tid];
            if (!t.active || t.home_sector >= WORLD_SECTORS) continue;
            bool has_receiver = tribeHasIntactBuilding(tid, t.home_sector, BLDG_DATA_OBELISK) ||
                                tribeHasIntactBuilding(tid, t.home_sector, BLDG_BIO_ANTENNA);
            if (has_receiver || t.awareness >= 40) {
                t.awareness = clampU8Add(t.awareness, 3, 100);
                simRecordApophenia(tid, TRIG_UPLINK_ACTIVE, 22);
            }
        }
    }

    s_prev_eclipse = cur_eclipse;
    s_prev_uplink  = cur_uplink;
}

void tickGhostHuntAndVigil() {
    uint32_t cyc = g_world.header.total_cycles;

    for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
        Creature& c = g_world.creatures[i];
        if (c.id == 0) continue;

        if (c.state == CSTATE_GHOST_HUNT) {
            if (c.x != c.tx || c.y != c.ty) {
                uint8_t nx = c.x;
                uint8_t ny = c.y;
                if (c.tx > c.x) nx++;
                else if (c.tx < c.x) nx--;
                if (c.ty > c.y) ny++;
                else if (c.ty < c.y) ny--;
                const Tile& tl = g_world.tiles[c.sector][tileIndex(nx, ny)];
                if (tl.terrain() != TERRAIN_WATER && tl.terrain() != TERRAIN_WALL &&
                    tl.terrain() != TERRAIN_BRIDGE_LOCK) {
                    c.x = nx;
                    c.y = ny;
                }
            } else if ((cyc % 4U) == 0U) {
                // Flash glitched signal at the missing structure's ghost coordinate
                c.signal_id = (c.cult_id < MAX_CULTS)
                              ? static_cast<uint8_t>(0x80U | c.cult_id)
                              : static_cast<uint8_t>(simRngRange(NUM_SIGNALS));
                c.signal_timer = 8;
            }

            if (c.action_timer > 1) {
                c.action_timer--;
            } else {
                c.action_timer = 0;
                c.state = CSTATE_IDLE;
            }
        } else if (c.state == CSTATE_VIGIL) {
            if (c.action_timer > 1) {
                c.action_timer--;
            } else {
                c.action_timer = 0;
                c.state = CSTATE_IDLE;
            }
        }
    }

    // Periodic recurring Deja Vu pilgrimage if rewinds exist in NVS meta-memory
    if (g_meta.timeline_rewinds > 0 && (cyc % 113U) == 0U) {
        for (uint8_t g = 0; g < MAX_GHOSTS; ++g) {
            const GhostCoord& gc = g_meta.ghost_coords[g];
            if (!gc.active || gc.sector >= WORLD_SECTORS) continue;
            for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
                Creature& c = g_world.creatures[i];
                if (c.id == 0 || c.sector != gc.sector || c.tribe_id >= MAX_TRIBES) continue;
                const Tribe& t = g_world.tribes[c.tribe_id];
                if (!t.active || t.awareness < 55) continue;
                if (c.role != ROLE_ELDER && c.role != ROLE_MYSTIC && !(c.flags & CFLAG_ENVOY)) continue;
                if (c.state != CSTATE_IDLE && c.state != CSTATE_MOVE) continue;

                c.state = CSTATE_GHOST_HUNT;
                c.tx = gc.x;
                c.ty = gc.y;
                c.action_timer = 28;
                c.flags |= CFLAG_DEJA_VU;
                break;
            }
        }
    }
}

void tickObserverRumorContagion() {
    uint32_t cyc = g_world.header.total_cycles;
    if ((cyc % 73U) != 0U) return;

    for (uint8_t a = 0; a < MAX_TRIBES; ++a) {
        const Tribe& ta = g_world.tribes[a];
        if (!ta.active) continue;

        for (uint8_t b = 0; b < MAX_TRIBES; ++b) {
            if (a == b) continue;
            Tribe& tb = g_world.tribes[b];
            if (!tb.active) continue;

            // Rumors travel via open bridge trade, smuggling, or resident migrants
            bool contact = (ta.trade_partner == b || tb.trade_partner == a ||
                            isBridgeOpen(g_world.header.bridge_mask, ta.home_sector, tb.home_sector) ||
                            ta.smuggle_count > 0 || tb.smuggle_count > 0);
            if (!contact) {
                for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
                    const Creature& c = g_world.creatures[i];
                    if (c.id != 0 && c.tribe_id == b && c.origin_tribe == a) {
                        contact = true;
                        break;
                    }
                }
            }
            if (!contact) continue;

            uint8_t fear_gap  = absDiffU8(ta.observer_fear, tb.observer_fear);
            uint8_t trust_gap = absDiffU8(ta.observer_trust, tb.observer_trust);
            if (fear_gap < 24 && trust_gap < 24) continue;

            // Traumatized or higher-awareness tribe acts as rumor source
            uint16_t weight_a = static_cast<uint16_t>(ta.observer_fear) + ta.awareness;
            uint16_t weight_b = static_cast<uint16_t>(tb.observer_fear) + tb.awareness;
            if (weight_a <= weight_b) continue;
            if (simRngRange(100) >= 35) continue;

            int16_t new_fear  = static_cast<int16_t>(tb.observer_fear) +
                                (static_cast<int16_t>(ta.observer_fear) - static_cast<int16_t>(tb.observer_fear)) / 3;
            int16_t new_trust = static_cast<int16_t>(tb.observer_trust) +
                                (static_cast<int16_t>(ta.observer_trust) - static_cast<int16_t>(tb.observer_trust)) / 3;
            if (new_fear < 0) new_fear = 0;
            if (new_fear > 100) new_fear = 100;
            if (new_trust < 0) new_trust = 0;
            if (new_trust > 100) new_trust = 100;

            tb.observer_fear = static_cast<uint8_t>(new_fear);
            tb.observer_trust = static_cast<uint8_t>(new_trust);
            tb.awareness = clampU8Add(tb.awareness, 2, 100);
            resolveObserverArchetype(tb);

            simLogChronicle(tb.home_sector, CHRON_META, EV_OBSERVER_RUMOR,
                            a, b, ta.observer_archetype, 0);
            return; // At most one rumor event per contagion cycle
        }
    }
}

void tickHudErosion() {
    uint32_t cyc = g_world.header.total_cycles;
    if (g_world.hud_erosion_timer > 0) {
        g_world.hud_erosion_timer--;
        return;
    }
    if ((cyc % 37U) != 0U) return;

    uint8_t act_sec = g_world.header.active_sector;
    if (act_sec >= WORLD_SECTORS) return;

    for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
        const Creature& c = g_world.creatures[i];
        if (c.id == 0 || c.sector != act_sec || c.y != 0 || c.tribe_id >= MAX_TRIBES) continue;
        const Tribe& t = g_world.tribes[c.tribe_id];
        if (!t.active || t.awareness < 80) continue;

        if (simRngRange(100) < 28) {
            g_world.hud_erosion_timer = static_cast<uint8_t>(10 + simRngRange(8));
            g_world.hud_erosion_mode  = static_cast<uint8_t>(1 + simRngRange(3));
            return;
        }
    }
}

void tickTribePetitions() {
    uint32_t cyc = g_world.header.total_cycles;
    if ((cyc % 43U) != 0U) return;

    for (uint8_t tid = 0; tid < MAX_TRIBES; ++tid) {
        Tribe& t = g_world.tribes[tid];
        if (!t.active || t.home_sector >= WORLD_SECTORS) continue;

        uint8_t prev_code = t.petition_code;
        uint8_t new_code = PET_NONE;
        uint8_t new_arg  = 0;

        const Cult* cult = (t.primary_cult_id < MAX_CULTS && g_world.cults[t.primary_cult_id].active == 1)
                           ? &g_world.cults[t.primary_cult_id]
                           : nullptr;

        // Priority 1: Save-scum protest
        if (g_meta.timeline_rewinds > 0 && t.awareness >= 55) {
            new_code = PET_NO_REWIND;
            new_arg  = static_cast<uint8_t>(g_meta.timeline_rewinds > 255U ? 255U : g_meta.timeline_rewinds);
        }
        // Priority 2: Touch trauma / quarantine
        else if (t.observer_fear >= 65 || t.touch_quarantine_timer > 0) {
            new_code = PET_STOP_TOUCHING;
            new_arg  = t.home_sector;
        }
        // Priority 3: Nocturnal cult requests darkness
        else if (cult && !g_world.header.eclipse_active &&
                 (cult->cosmology == COSMO_PHOTONIC_BREATH || cult->ritual == RIT_ECLIPSE_NOCTURNE)) {
            new_code = PET_DARKEN_ROOM;
            new_arg  = cult->id;
        }
        // Priority 4: Uplink awareness / ethereal cult
        else if (g_world.header.uplink_active &&
                 (t.awareness >= 55 || (cult && cult->cosmology == COSMO_ETHEREAL_UPLINK))) {
            new_code = PET_KEEP_UPLINK;
            new_arg  = t.home_sector;
        }
        // Priority 5: Hostile neighbor across an open bridge -> request bridge seal
        else {
            for (uint8_t bidx = 0; bidx < NUM_BRIDGES; ++bidx) {
                uint8_t sa = 0, sb = 0;
                bridgeEndpoints(bidx, sa, sb);
                if (sa != t.home_sector && sb != t.home_sector) continue;
                uint8_t other_sec = (sa == t.home_sector) ? sb : sa;
                bool open = ((g_world.header.bridge_mask & (1U << bidx)) != 0);

                if (open) {
                    for (uint8_t ot = 0; ot < MAX_TRIBES; ++ot) {
                        if (ot != tid && g_world.tribes[ot].active &&
                            g_world.tribes[ot].home_sector == other_sec &&
                            t.diplomacy[ot] <= -35) {
                            new_code = PET_LOCK_BRIDGE;
                            new_arg  = bidx;
                            break;
                        }
                    }
                    if (new_code != PET_NONE) break;
                }
            }
        }

        // Priority 6: Resource scarcity or locked bridge toward needed biome resource
        if (new_code == PET_NONE) {
            uint8_t min_res = 0;
            uint16_t min_val = t.stockpiles[0];
            for (uint8_t r = 1; r < 3; ++r) {
                if (t.stockpiles[r] < min_val) {
                    min_val = t.stockpiles[r];
                    min_res = r;
                }
            }
            uint8_t wanted_res_type = static_cast<uint8_t>(min_res + 1U); // 1..3

            // Prefer requesting a locked bridge to a neighbor producing the scarce resource
            for (uint8_t bidx = 0; bidx < NUM_BRIDGES; ++bidx) {
                uint8_t sa = 0, sb = 0;
                bridgeEndpoints(bidx, sa, sb);
                if (sa != t.home_sector && sb != t.home_sector) continue;
                if ((g_world.header.bridge_mask & (1U << bidx)) != 0) continue; // Already open
                uint8_t other_sec = (sa == t.home_sector) ? sb : sa;
                if (biomePrimaryResource(g_world.sector_biomes[other_sec]) == wanted_res_type) {
                    new_code = PET_UNLOCK_BRIDGE;
                    new_arg  = bidx;
                    break;
                }
            }

            if (new_code == PET_NONE && min_val < 10) {
                new_code = PET_NEED_RESOURCE;
                new_arg  = wanted_res_type;
            }
        }

        // Priority 7: Cohesive cult invites Observer to broadcast its sigil
        if (new_code == PET_NONE && cult && cult->cohesion >= 62) {
            new_code = PET_OFFER_SIGIL;
            new_arg  = cult->id;
        }

        t.petition_code = new_code;
        t.petition_arg  = new_arg;

        if (g_world.header.uplink_active && new_code != PET_NONE && new_code != prev_code &&
            t.awareness >= 50 && simRngRange(100) < 35) {
            simLogChronicle(t.home_sector, CHRON_META, EV_UPLINK_PETITION,
                            tid, new_code, new_arg, 0);
        }
    }
}

} // namespace

// ============================================================================
// Public API Implementations (declared in sim_api.h)
// ============================================================================

void simTickObserverMeta() {
    if (g_world.active_signal_timer > 0) {
        g_world.active_signal_timer--;
    }

    uint32_t cyc = g_world.header.total_cycles;
    for (uint8_t tid = 0; tid < MAX_TRIBES; ++tid) {
        Tribe& t = g_world.tribes[tid];
        if (!t.active) continue;

        if (t.last_signal_seen != 0xFF) {
            if (t.last_signal_age < 255) t.last_signal_age++;
            if (t.last_signal_age > 45) {
                t.last_signal_seen = 0xFF;
            }
        }
        if (t.touch_quarantine_timer > 0) {
            t.touch_quarantine_timer--;
        }

        // Slow natural drift when Observer is silent
        if (((cyc + static_cast<uint32_t>(tid) * 7U) % 60U) == 0U) {
            if (t.observer_dependency > 0 && g_world.active_signal_timer == 0) {
                t.observer_dependency--;
            }
            resolveObserverArchetype(t);
        }
    }

    tickSensorTransitions();
    tickGhostHuntAndVigil();
    tickObserverRumorContagion();
    tickHudErosion();
    tickTribePetitions();
}

void simOnObserverTouch(uint8_t sector, uint8_t x, uint8_t y) {
    if (sector >= WORLD_SECTORS || x >= SECTOR_W || y >= SECTOR_H) return;

    Tile& tile = g_world.tiles[sector][tileIndex(x, y)];
    tile.touch_charge = clampU8Add(tile.touch_charge, 24, 255);

    bool became_scar = false;
    uint8_t terr = tile.terrain();
    if (tile.touch_charge >= 90 &&
        terr != TERRAIN_SCAR && terr != TERRAIN_WATER &&
        terr != TERRAIN_BRIDGE_LOCK && terr != TERRAIN_BRIDGE_OPEN) {
        tile.setTerrain(TERRAIN_SCAR);
        became_scar = true;
    }

    bool envoy_fascinated = false;
    for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
        Creature& c = g_world.creatures[i];
        if (c.id == 0 || c.sector != sector || c.tribe_id >= MAX_TRIBES) continue;
        uint8_t dist = static_cast<uint8_t>(absDiffU8(c.x, x) + absDiffU8(c.y, y));
        if (dist > 4) continue;

        Tribe& t = g_world.tribes[c.tribe_id];
        if (!t.active) continue;

        bool has_quarantine_taboo = (t.primary_cult_id < MAX_CULTS &&
                                     g_world.cults[t.primary_cult_id].active == 1 &&
                                     g_world.cults[t.primary_cult_id].taboo == TABOO_TOUCH_QUARANTINE);

        if ((c.flags & CFLAG_ENVOY) != 0 || c.role == ROLE_ENVOY) {
            // Envoy approaches touched glass in fascination
            c.state = CSTATE_VIGIL;
            c.tx = x;
            c.ty = y;
            c.action_timer = 14;
            c.morale = clampU8Add(c.morale, 10, 255);
            envoy_fascinated = true;
        } else if (c.role == ROLE_MYSTIC || has_quarantine_taboo) {
            // Mystic declares Touch Quarantine
            t.touch_quarantine_timer = 55;
            c.state = CSTATE_VIGIL;
            nudgeCreatureAway(c, x, y);
            c.action_timer = 12;
            if (c.cult_id < MAX_CULTS) {
                c.signal_id = static_cast<uint8_t>(0x80U | c.cult_id);
                c.signal_timer = 10;
            }
        } else if (dist <= 2) {
            c.state = CSTATE_FLEE;
            nudgeCreatureAway(c, x, y);
            c.action_timer = 8;
        }
    }

    for (uint8_t tid = 0; tid < MAX_TRIBES; ++tid) {
        if (!tribePresentInSector(tid, sector)) continue;
        Tribe& t = g_world.tribes[tid];
        t.awareness = clampU8Add(t.awareness, became_scar ? 3 : 1, 100);

        if (became_scar) {
            t.observer_fear  = clampU8Add(t.observer_fear, 7, 100);
            t.observer_trust = clampU8Sub(t.observer_trust, 4);
            bindPendingSignal(t, -18, sector);
            simRecordApophenia(tid, TRIG_TOUCH_SCAR, -24);
        } else if (envoy_fascinated && t.observer_trust >= 50) {
            t.observer_trust = clampU8Add(t.observer_trust, 2, 100);
            simRecordApophenia(tid, TRIG_TOUCH_SCAR, 18);
        } else {
            t.observer_fear = clampU8Add(t.observer_fear, 2, 100);
            simRecordApophenia(tid, TRIG_TOUCH_SCAR, -15);
        }
        resolveObserverArchetype(t);
    }

    if (became_scar) {
        g_meta.global_observer_reputation = clampRep(static_cast<int32_t>(g_meta.global_observer_reputation) - 3);
    }
}

void simOnObserverDrop(uint8_t sector, uint8_t x, uint8_t y, uint8_t res_type) {
    if (sector >= WORLD_SECTORS || x >= SECTOR_W || y >= SECTOR_H) return;
    if (res_type < RES_ORGANIC || res_type > RES_CIRCUIT) return;

    for (uint8_t tid = 0; tid < MAX_TRIBES; ++tid) {
        if (!tribePresentInSector(tid, sector)) continue;
        Tribe& t = g_world.tribes[tid];

        t.observer_trust      = clampU8Add(t.observer_trust, 5, 100);
        t.observer_dependency = clampU8Add(t.observer_dependency, 6, 100);
        t.observer_fear       = clampU8Sub(t.observer_fear, 3);
        t.awareness           = clampU8Add(t.awareness, 1, 100);
        if (t.petition_code == PET_NEED_RESOURCE && t.petition_arg == res_type) {
            t.observer_trust = clampU8Add(t.observer_trust, 5, 100);
            t.petition_code  = PET_NONE;
            t.petition_arg   = 0;
        }

        bindPendingSignal(t, 26, sector);
        simRecordApophenia(tid, isEdgeTile(x, y) ? TRIG_BEZEL_PROXIMITY : TRIG_GEO_FORMATION, 20);
        resolveObserverArchetype(t);
    }

    g_meta.global_observer_reputation = clampRep(static_cast<int32_t>(g_meta.global_observer_reputation) + 2);
}

void simOnObserverSignal(uint8_t sector, uint8_t x, uint8_t y, uint8_t signal_id) {
    if (sector >= WORLD_SECTORS || x >= SECTOR_W || y >= SECTOR_H) return;

    g_world.active_signal_sector = sector;
    g_world.active_signal_id     = signal_id;
    g_world.active_signal_x      = x;
    g_world.active_signal_y      = y;
    g_world.active_signal_timer  = 18;

    bool is_cult_sigil = ((signal_id & 0x80U) != 0U);
    uint8_t sigil_cid  = static_cast<uint8_t>(signal_id & 0x7FU);

    if (!is_cult_sigil && signal_id < NUM_SIGNALS) {
        for (uint8_t tid = 0; tid < MAX_TRIBES; ++tid) {
            if (!tribePresentInSector(tid, sector)) continue;
            Tribe& t = g_world.tribes[tid];
            t.last_signal_seen = signal_id;
            t.last_signal_age  = 0;
            t.awareness        = clampU8Add(t.awareness, 2, 100);

            int8_t meaning = t.signal_dialect[signal_id];
            for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
                Creature& c = g_world.creatures[i];
                if (c.id == 0 || c.sector != sector || c.tribe_id != tid) continue;
                uint8_t dist = static_cast<uint8_t>(absDiffU8(c.x, x) + absDiffU8(c.y, y));
                if (dist > 7) continue;

                c.signal_id = signal_id;
                c.signal_timer = 10;
                if (meaning >= 20) {
                    c.morale = clampU8Add(c.morale, 14, 255);
                    c.state = CSTATE_VIGIL;
                    c.tx = x;
                    c.ty = y;
                    c.action_timer = 10;
                } else if (meaning <= -20) {
                    c.morale = clampU8Sub(c.morale, 12);
                    c.state = CSTATE_FLEE;
                    nudgeCreatureAway(c, x, y);
                    c.action_timer = 10;
                }
            }
            resolveObserverArchetype(t);
        }
        return;
    }

    // Re-broadcasting a discovered cult's sigil intensely excites or terrifies its adherents!
    if (is_cult_sigil && sigil_cid < MAX_CULTS && g_world.cults[sigil_cid].active == 1) {
        Cult& cult = g_world.cults[sigil_cid];

        for (uint8_t tid = 0; tid < MAX_TRIBES; ++tid) {
            if (!tribePresentInSector(tid, sector)) continue;
            Tribe& t = g_world.tribes[tid];
            bool friendly_sky = (t.observer_trust >= t.observer_fear);

            uint8_t hit_adherents = 0;
            for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
                Creature& c = g_world.creatures[i];
                if (c.id == 0 || c.sector != sector || c.tribe_id != tid) continue;

                if (c.cult_id == sigil_cid) {
                    hit_adherents++;
                    c.signal_id = signal_id;
                    c.signal_timer = 14;
                    if (friendly_sky) {
                        c.state = CSTATE_RITUAL;
                        c.tx = x;
                        c.ty = y;
                        c.action_timer = 16;
                        c.morale = clampU8Add(c.morale, 20, 255);
                        c.cult_devotion = clampU8Add(c.cult_devotion, 18, 255);
                    } else {
                        c.state = CSTATE_FLEE;
                        nudgeCreatureAway(c, x, y);
                        c.action_timer = 14;
                        c.morale = clampU8Sub(c.morale, 18);
                    }
                } else if (c.cult_id < MAX_CULTS) {
                    // Rival cult witnesses the sky flashing an enemy sigil
                    c.morale = clampU8Sub(c.morale, 8);
                }
            }

            if (hit_adherents > 0) {
                t.awareness = clampU8Add(t.awareness, 5, 100);
                if (friendly_sky) {
                    cult.cohesion = clampU8Add(cult.cohesion, 6, 100);
                    cult.belief_pressure = clampU8Add(cult.belief_pressure, 8, 100);
                    t.observer_trust = clampU8Add(t.observer_trust, 4, 100);
                    simRecordApophenia(tid, TRIG_COORD_PARITY, 25);
                } else {
                    cult.doubt = clampU8Add(cult.doubt, 6, 100);
                    t.observer_fear = clampU8Add(t.observer_fear, 6, 100);
                    simRecordApophenia(tid, TRIG_CYCLE_MODULO, -24);
                }
                resolveObserverArchetype(t);
            }
        }
    }
}

void simOnObserverWall(uint8_t sector, uint8_t x, uint8_t y, bool placed) {
    if (sector >= WORLD_SECTORS || x >= SECTOR_W || y >= SECTOR_H) return;

    for (uint8_t tid = 0; tid < MAX_TRIBES; ++tid) {
        if (!tribePresentInSector(tid, sector)) continue;
        Tribe& t = g_world.tribes[tid];

        if (placed) {
            t.observer_fear  = clampU8Add(t.observer_fear, 5, 100);
            t.observer_trust = clampU8Sub(t.observer_trust, 3);
            t.awareness      = clampU8Add(t.awareness, 2, 100);
            bindPendingSignal(t, -26, sector);
            simRecordApophenia(tid, TRIG_GEO_FORMATION, -18);
        } else {
            t.observer_trust = clampU8Add(t.observer_trust, 2, 100);
            t.observer_fear  = clampU8Sub(t.observer_fear, 2);
            t.awareness      = clampU8Add(t.awareness, 1, 100);
        }
        resolveObserverArchetype(t);
    }

    int32_t rep_delta = placed ? -2 : 1;
    g_meta.global_observer_reputation = clampRep(static_cast<int32_t>(g_meta.global_observer_reputation) + rep_delta);
}

void simOnTimelineRewind(uint32_t old_cycle, uint32_t restored_cycle) {
    if (g_meta.timeline_rewinds == 0) {
        g_meta.timeline_rewinds = 1;
    }

    for (uint8_t tid = 0; tid < MAX_TRIBES; ++tid) {
        Tribe& t = g_world.tribes[tid];
        if (!t.active || t.home_sector >= WORLD_SECTORS) continue;

        bool has_crystal_archive = tribeHasIntactBuilding(tid, t.home_sector, BLDG_CRYSTAL_ARCHIVE);
        uint8_t aw_boost = has_crystal_archive ? 24 : 14;
        t.awareness = clampU8Add(t.awareness, aw_boost, 100);
        t.observer_fear = clampU8Add(t.observer_fear, has_crystal_archive ? 8 : 5, 100);
        if (has_crystal_archive || t.awareness >= 55) {
            t.petition_code = PET_NO_REWIND;
            t.petition_arg  = static_cast<uint8_t>(g_meta.timeline_rewinds > 255U ? 255U : g_meta.timeline_rewinds);
        }

        // Feed TRIG_NVS_REWIND into Apophenia (strongly biasing Recursive Playback cults)
        simRecordApophenia(tid, TRIG_NVS_REWIND, -25);
        if (has_crystal_archive || t.awareness >= 55) {
            simRecordApophenia(tid, TRIG_NVS_REWIND, -25);
        }
        resolveObserverArchetype(t);
    }

    // Dispatch high-awareness Elders/Mystics/Obelisk keepers to inspect ghost_coords[]
    for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
        Creature& c = g_world.creatures[i];
        if (c.id == 0 || c.tribe_id >= MAX_TRIBES) continue;
        const Tribe& t = g_world.tribes[c.tribe_id];
        if (!t.active || t.awareness < 35) continue;

        bool sensitive = (c.role == ROLE_ELDER || c.role == ROLE_MYSTIC ||
                          (c.flags & CFLAG_ENVOY) != 0 || t.awareness >= 65);
        if (!sensitive) continue;

        c.flags |= CFLAG_DEJA_VU;
        c.signal_id = (c.cult_id < MAX_CULTS)
                      ? static_cast<uint8_t>(0x80U | c.cult_id)
                      : static_cast<uint8_t>(simRngRange(NUM_SIGNALS));
        c.signal_timer = 14;

        for (uint8_t g = 0; g < MAX_GHOSTS; ++g) {
            const GhostCoord& gc = g_meta.ghost_coords[g];
            if (gc.active && gc.sector == c.sector) {
                c.state = CSTATE_GHOST_HUNT;
                c.tx = gc.x;
                c.ty = gc.y;
                c.action_timer = 34;
                break;
            }
        }
    }

    g_world.hud_erosion_timer = 18;
    g_world.hud_erosion_mode  = 2;

    simLogChronicle(g_world.header.active_sector, CHRON_META, EV_DEJA_VU_ANOMALY,
                    static_cast<uint16_t>(g_meta.timeline_rewinds & 0xFFFFU),
                    static_cast<uint16_t>(old_cycle & 0xFFFFU),
                    static_cast<uint16_t>(restored_cycle & 0xFFFFU), 0);
}

void simBuildPetitionText(uint8_t tribe_id, char* out_buf, size_t out_len) {
    if (!out_buf || out_len == 0) return;
    out_buf[0] = '\0';
    if (tribe_id >= MAX_TRIBES || !g_world.tribes[tribe_id].active) return;

    const Tribe& t = g_world.tribes[tribe_id];
    uint8_t sec = t.home_sector;

    // Identify transmitting conduit in the sector
    char sender[40];
    unsigned sec_u = static_cast<unsigned>(sec & 0x0FU);
    if (tribeHasIntactBuilding(tribe_id, sec, BLDG_DATA_OBELISK)) {
        snprintf(sender, sizeof(sender), "Sector %u Obelisk", sec_u);
    } else if (tribeHasIntactBuilding(tribe_id, sec, BLDG_CRYSTAL_ARCHIVE)) {
        snprintf(sender, sizeof(sender), "Sector %u Archive", sec_u);
    } else if (tribeHasIntactBuilding(tribe_id, sec, BLDG_RESONANCE_SPIRE)) {
        snprintf(sender, sizeof(sender), "Sector %u Spire", sec_u);
    } else if (t.name[0] != '\0') {
        snprintf(sender, sizeof(sender), "Sector %u %.15s", sec_u, t.name);
    } else {
        snprintf(sender, sizeof(sender), "Sector %u", sec_u);
    }

    switch (t.petition_code) {
        case PET_UNLOCK_BRIDGE: {
            const char* dir = bridgeDirectionName(sec, t.petition_arg);
            uint8_t a = 0, b = 0;
            bridgeEndpoints(t.petition_arg, a, b);
            uint8_t other = (a == sec) ? b : a;
            const char* res = resourceCommonName(biomePrimaryResource(g_world.sector_biomes[other]));
            snprintf(out_buf, out_len, "[%s]: Unlock %s Bridge. We need %s.", sender, dir, res);
            break;
        }
        case PET_LOCK_BRIDGE: {
            const char* dir = bridgeDirectionName(sec, t.petition_arg);
            snprintf(out_buf, out_len, "[%s]: Seal %s Bridge. Hostiles gather at the seam.", sender, dir);
            break;
        }
        case PET_NEED_RESOURCE: {
            const char* res = resourceCommonName(t.petition_arg);
            snprintf(out_buf, out_len, "[%s]: Drop %s onto our tiles. Our stores are nearly bare.", sender, res);
            break;
        }
        case PET_NO_REWIND: {
            snprintf(out_buf, out_len, "[%s]: Do not load an older timeline again.", sender);
            break;
        }
        case PET_DARKEN_ROOM: {
            snprintf(out_buf, out_len, "[%s]: Cover the light sensor. The Nocturne requires darkness.", sender);
            break;
        }
        case PET_KEEP_UPLINK: {
            snprintf(out_buf, out_len, "[%s]: Keep the Uplink open. We can read the carrier.", sender);
            break;
        }
        case PET_STOP_TOUCHING: {
            snprintf(out_buf, out_len, "[%s]: Stop pressing the glass. The soil remembers your hand.", sender);
            break;
        }
        case PET_OFFER_SIGIL: {
            const char* cname = (t.petition_arg < MAX_CULTS && g_world.cults[t.petition_arg].name[0] != '\0')
                                ? g_world.cults[t.petition_arg].name
                                : "the faithful";
            snprintf(out_buf, out_len, "[%s]: Broadcast the sigil of %s so we may align.", sender, cname);
            break;
        }
        case PET_NONE:
        default: {
            snprintf(out_buf, out_len, "[%s]: Watching the glass in quiet patience.", sender);
            break;
        }
    }
    out_buf[out_len - 1] = '\0';
}

void simBuildSignalResidue(char* out_buf, size_t out_len) {
    if (!out_buf || out_len == 0) return;
    out_buf[0] = '\0';

    const Tribe* best = nullptr;
    for (uint8_t tid = 0; tid < MAX_TRIBES; ++tid) {
        const Tribe& t = g_world.tribes[tid];
        if (!t.active) continue;
        if (!best || t.awareness > best->awareness ||
            (t.awareness == best->awareness && t.population > best->population)) {
            best = &t;
        }
    }

    if (!best) {
        snprintf(out_buf, out_len,
                 "No living witnesses remain behind the glass. Only coordinates persist.");
        out_buf[out_len - 1] = '\0';
        return;
    }

    const char* tname = (best->name[0] != '\0') ? best->name : "Unnamed Kin";
    unsigned sec = static_cast<unsigned>(best->home_sector);
    unsigned aw  = static_cast<unsigned>(best->awareness);
    unsigned long cyc = static_cast<unsigned long>(g_world.header.total_cycles);

    if (g_meta.timeline_rewinds > 0 && best->awareness >= 55) {
        snprintf(out_buf, out_len,
                 "Witness %s (Sector %u, Awareness %u%%): The sky ran backward %lu times. Our archives kept the erased coordinates.",
                 tname, sec, aw, static_cast<unsigned long>(g_meta.timeline_rewinds));
    } else if (g_meta.dim_anchor_active) {
        snprintf(out_buf, out_len,
                 "Witness %s (Sector %u, Cycle %lu): Anchor pinned at S%u(%u,%u). Deleting this file will not unpin the lattice.",
                 tname, sec, cyc,
                 static_cast<unsigned>(g_meta.dim_anchor_sector),
                 static_cast<unsigned>(g_meta.dim_anchor_x),
                 static_cast<unsigned>(g_meta.dim_anchor_y));
    } else if (best->observer_archetype == OBS_ERASER) {
        snprintf(out_buf, out_len,
                 "Witness %s (Sector %u, Awareness %u%%): The hand above burns scars into the soil. We hid our warning inside this archive.",
                 tname, sec, aw);
    } else if (best->primary_cult_id < MAX_CULTS && g_world.cults[best->primary_cult_id].active == 1) {
        const Cult& c = g_world.cults[best->primary_cult_id];
        snprintf(out_buf, out_len,
                 "Witness %s of %s (Sector %u, Cycle %lu): We traced %u rituals along the bezel and saw the glass breathe.",
                 tname, c.name, sec, cyc, static_cast<unsigned>(c.ritual_count));
    } else if (best->observer_archetype == OBS_CARETAKER) {
        snprintf(out_buf, out_len,
                 "Witness %s (Sector %u, Awareness %u%%): When you reopen the glass, bring Quartz. We kept our beacons lit.",
                 tname, sec, aw);
    } else {
        snprintf(out_buf, out_len,
                 "Witness %s (Sector %u, Cycle %lu, Awareness %u%%): Something watches beyond the frame. This file is our proof.",
                 tname, sec, cyc, aw);
    }
    out_buf[out_len - 1] = '\0';
}

const char* simGetArchetypeName(uint8_t arch) {
    return (arch < 4) ? kArchetypeNames[arch] : "Unknown";
}
