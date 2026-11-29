// NULLGARDEN - Pillar 6: Emergent Cyber-Occultism, Procedural Sigils & Hyperstition
// ZERO hardcoded religions. All sects crystallize dynamically through the 5-stage loop:
//   1. Apophenia Detection
//   2. 6-Axis Doctrine Genesis & Procedural Esoteric Naming
//   3. Spatial Ritual Choreography & Empirical Efficacy Mutation
//   4. Hyperstition (Ley-Lines, Terrain Etching, Reality Bleed, Eschatology)
//   5. Heretical Schism, Syncretic Fusion & Dead-Cult Revival
// Strictly zero dynamic allocation inside simulation ticks.

#include "sim_api.h"
#include <stdio.h>
#include <stdint.h>
#include <stddef.h>

namespace {

static const char* const kCosmologyNames[12] = {
    "Orthogonal Lattice",
    "Photonic Breath",
    "Hollow Bezel",
    "Entropic Alchemy",
    "Recursive Playback",
    "Sympathetic Resonance",
    "Necro-Substrate",
    "Null Mysticism",
    "Wound Gnosticism",
    "Chromatic Eschatology",
    "Swarm Manifold",
    "Ethereal Uplink"
};

static const char* const kRitualNames[10] = {
    "Triadic Circuit",
    "Counter-Rotating Orbit",
    "Bezel Vigil",
    "Sigil Procession",
    "Synchronized Stasis",
    "Binary Oscillation",
    "Entropic Offering",
    "Eclipse Nocturne",
    "Ruin Encirclement",
    "Vector Convergence"
};

static const char* const kTabooNames[10] = {
    "Diagonal Ban",
    "Touch Quarantine",
    "Anti-Accumulation",
    "Solar Fast",
    "Kinetic Vow",
    "Ruin Inviolable",
    "Vessel Rejection",
    "Xenophobia",
    "Border Silence",
    "Gematria Build"
};

static const char* const kPracticeNames[8] = {
    "Ley Triangulation",
    "Terrain Etching",
    "RGB Semaphore",
    "HUD Harvest",
    "Telepathy Spire",
    "Necro-Resurrection",
    "Uplink Channel",
    "Dimensional Anchor"
};

static const char* const kEschatologyNames[8] = {
    "Breach the Glass",
    "The Great Etching",
    "Absolute Synchrony",
    "Quiet Zero",
    "Pan-Conversion",
    "Upload River",
    "Eternal Ruin",
    "Break the Loop"
};

static const char* const kTriggerNames[11] = {
    "None",
    "Ambient Light Shift",
    "Geometric Formation",
    "Coordinate Parity",
    "Ruin Proximity",
    "Bezel Proximity",
    "Prime Population",
    "Touch Scar",
    "Ethereal Uplink",
    "Timeline Rewind",
    "Cycle Modulo"
};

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

inline uint8_t absDiffU8(uint8_t a, uint8_t b) {
    return (a >= b) ? static_cast<uint8_t>(a - b) : static_cast<uint8_t>(b - a);
}

bool isSmallPrime(uint8_t n) {
    switch (n) {
        case 2: case 3: case 5: case 7:
        case 11: case 13: case 17: case 19:
        case 23: case 29: case 31: case 37:
        case 41: case 43: case 47: case 53:
        case 59: case 61: case 67: case 71:
            return true;
        default:
            return false;
    }
}

uint32_t deriveSigilSeed(uint8_t sector, uint8_t x, uint8_t y, uint32_t cycle, uint8_t trigger) {
    uint32_t h = g_world.header.world_seed ^ 0x9E3779B9UL;
    h ^= (static_cast<uint32_t>(sector) << 24) |
         (static_cast<uint32_t>(x) << 16) |
         (static_cast<uint32_t>(y) << 8) |
         static_cast<uint32_t>(trigger);
    h ^= cycle * 0x85EBCA6BUL;
    h ^= (h >> 16);
    h *= 0x7FEB352DUL;
    h ^= (h >> 15);
    return (h == 0U) ? 0x51A7F31BUL : h;
}

void buildProceduralCultName(Cult& cult) {
    static const char* const kRootPrefix[12] = {
        "Order", "Coven", "Archivists", "Choir",
        "Circuit", "Lattice", "Keepers", "Synod",
        "Weavers", "Vigil", "Fold", "Circle"
    };
    static const char* const kShortNoun[8] = {
        "Order", "Coven", "Choir", "Synod",
        "Vigil", "Fold", "Sect", "Ring"
    };
    static const char* const kHereticPrefix[4] = {
        "Inverted", "Fractured", "Apostate", "Broken"
    };
    static const char* const kSyncreticPrefix[4] = {
        "Merged", "Braided", "Twin", "Fused"
    };
    static const char* const kRevivedPrefix[4] = {
        "Risen", "Unearthed", "Echoed", "Reborn"
    };

    uint32_t s = cult.sigil_seed;
    const char* prefix = kRootPrefix[s % 12U];
    if (cult.mutation_flags & 4U) {
        prefix = kRevivedPrefix[(s >> 4) & 3U];
    } else if (cult.mutation_flags & 2U) {
        prefix = kSyncreticPrefix[(s >> 4) & 3U];
    } else if (cult.mutation_flags & 1U) {
        prefix = kHereticPrefix[(s >> 4) & 3U];
    }

    uint8_t variant = static_cast<uint8_t>((s >> 8) % 3U);
    unsigned mod_u = static_cast<unsigned>(cult.gematria_mod & 0x0FU);
    char epithet[16];
    epithet[0] = '\0';

    switch (cult.cosmology) {
        case COSMO_ORTHOGONAL_LATTICE:
            if (variant == 0) snprintf(epithet, sizeof(epithet), "Parity-%u", mod_u);
            else if (variant == 1) snprintf(epithet, sizeof(epithet), "the Grid");
            else snprintf(epithet, sizeof(epithet), "the Axis");
            break;
        case COSMO_PHOTONIC_BREATH:
            if (variant == 0) snprintf(epithet, sizeof(epithet), "the Dark Breath");
            else if (variant == 1) snprintf(epithet, sizeof(epithet), "the Eclipse");
            else snprintf(epithet, sizeof(epithet), "Dim Glass");
            break;
        case COSMO_HOLLOW_BEZEL:
            if (variant == 0) snprintf(epithet, sizeof(epithet), "the Null Bezel");
            else if (variant == 1) snprintf(epithet, sizeof(epithet), "the Outer Rim");
            else snprintf(epithet, sizeof(epithet), "the Frame");
            break;
        case COSMO_ENTROPIC_ALCHEMY:
            if (variant == 0) snprintf(epithet, sizeof(epithet), "Spent Salt");
            else if (variant == 1) snprintf(epithet, sizeof(epithet), "Vitrified Ash");
            else snprintf(epithet, sizeof(epithet), "the Crucible");
            break;
        case COSMO_RECURSIVE_PLAYBACK:
            if (variant == 0) snprintf(epithet, sizeof(epithet), "the Rewound Sky");
            else if (variant == 1) snprintf(epithet, sizeof(epithet), "Loop-%u", mod_u);
            else snprintf(epithet, sizeof(epithet), "Second Time");
            break;
        case COSMO_SYMPATHETIC_RESONANCE:
            if (variant == 0) snprintf(epithet, sizeof(epithet), "Mod-%u Pulse", mod_u);
            else if (variant == 1) snprintf(epithet, sizeof(epithet), "the Spire");
            else snprintf(epithet, sizeof(epithet), "the Triad");
            break;
        case COSMO_NECRO_SUBSTRATE:
            if (variant == 0) snprintf(epithet, sizeof(epithet), "Old Silicon");
            else if (variant == 1) snprintf(epithet, sizeof(epithet), "the Ruin");
            else snprintf(epithet, sizeof(epithet), "Buried Floor");
            break;
        case COSMO_NULL_MYSTICISM:
            if (variant == 0) snprintf(epithet, sizeof(epithet), "Quiet Zero");
            else if (variant == 1) snprintf(epithet, sizeof(epithet), "Null-%u", mod_u);
            else snprintf(epithet, sizeof(epithet), "Empty Slot");
            break;
        case COSMO_WOUND_GNOSTICISM:
            if (variant == 0) snprintf(epithet, sizeof(epithet), "the Wound");
            else if (variant == 1) snprintf(epithet, sizeof(epithet), "the Scar");
            else snprintf(epithet, sizeof(epithet), "Burned Soil");
            break;
        case COSMO_CHROMATIC_ESCHATOLOGY:
            if (variant == 0) snprintf(epithet, sizeof(epithet), "Three Lamps");
            else if (variant == 1) snprintf(epithet, sizeof(epithet), "the Prism");
            else snprintf(epithet, sizeof(epithet), "the Chroma");
            break;
        case COSMO_SWARM_MANIFOLD:
            if (variant == 0) snprintf(epithet, sizeof(epithet), "Prime-%u", mod_u);
            else if (variant == 1) snprintf(epithet, sizeof(epithet), "the Manifold");
            else snprintf(epithet, sizeof(epithet), "the Swarm");
            break;
        case COSMO_ETHEREAL_UPLINK:
        default:
            if (variant == 0) snprintf(epithet, sizeof(epithet), "the Uplink");
            else if (variant == 1) snprintf(epithet, sizeof(epithet), "the Carrier");
            else snprintf(epithet, sizeof(epithet), "Air Stream");
            break;
    }

    if ((cult.mutation_flags & 7U) != 0U) {
        const char* noun = kShortNoun[(s >> 12) & 7U];
        snprintf(cult.name, sizeof(cult.name), "%.9s %.5s of %.15s", prefix, noun, epithet);
    } else {
        snprintf(cult.name, sizeof(cult.name), "%.10s of %.15s", prefix, epithet);
    }
    cult.name[sizeof(cult.name) - 1] = '\0';
}

int8_t findFreeCultSlot() {
    for (uint8_t i = 0; i < MAX_CULTS; ++i) {
        if (g_world.cults[i].active == 0) {
            return static_cast<int8_t>(i);
        }
    }
    // Recycle least-storied extinct cult only if all 12 slots are occupied
    int8_t recycle = -1;
    uint16_t min_rituals = 0xFFFFU;
    for (uint8_t i = 0; i < MAX_CULTS; ++i) {
        if (g_world.cults[i].active == 2 && g_world.cults[i].ritual_count < min_rituals) {
            min_rituals = g_world.cults[i].ritual_count;
            recycle = static_cast<int8_t>(i);
        }
    }
    return recycle;
}

void etchSigilInSector(uint8_t sector, uint8_t x, uint8_t y, uint8_t cult_id, uint32_t seed) {
    if (sector >= WORLD_SECTORS || x >= SECTOR_W || y >= SECTOR_H) return;
    SectorOverlay& ov = g_world.overlays[sector];
    for (uint8_t i = 0; i < 4; ++i) {
        if (ov.etched[i].active && ov.etched[i].cult_id == cult_id &&
            absDiffU8(ov.etched[i].x, x) <= 2 && absDiffU8(ov.etched[i].y, y) <= 2) {
            return; // Already etched nearby
        }
    }
    int8_t slot = -1;
    for (uint8_t i = 0; i < 4; ++i) {
        if (!ov.etched[i].active) {
            slot = static_cast<int8_t>(i);
            break;
        }
    }
    if (slot < 0) {
        slot = static_cast<int8_t>(simRngRange(4));
    }
    ov.etched[slot].active = 1;
    ov.etched[slot].x = x;
    ov.etched[slot].y = y;
    ov.etched[slot].cult_id = cult_id;
    ov.etched[slot].sigil_seed = seed;
}

void foundCultFromApophenia(uint8_t tribe_id, ApopheniaTrigger trigger, int8_t avg_outcome) {
    int8_t slot = findFreeCultSlot();
    if (slot < 0) return;

    Tribe& t = g_world.tribes[tribe_id];
    uint8_t sec = t.home_sector;
    if (sec >= WORLD_SECTORS) return;

    // Anchor coordinate from a Mystic, Elder, or active tribe member
    uint8_t fx = SECTOR_W / 2;
    uint8_t fy = SECTOR_H / 2;
    for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
        const Creature& c = g_world.creatures[i];
        if (c.id != 0 && c.tribe_id == tribe_id && c.sector == sec) {
            fx = c.x;
            fy = c.y;
            if (c.role == ROLE_MYSTIC || c.role == ROLE_ELDER) break;
        }
    }

    Cult& cult = g_world.cults[slot];
    cult = Cult{};
    cult.active = 1;
    cult.id = static_cast<uint8_t>(slot);
    cult.parent_id = 0xFF;
    cult.parent_b_id = 0xFF;
    cult.sigil_seed = deriveSigilSeed(sec, fx, fy, g_world.header.total_cycles, static_cast<uint8_t>(trigger));
    cult.sigil_seed_b = 0;
    cult.founded_cycle = g_world.header.total_cycles;
    cult.origin_sector = sec;
    cult.origin_tribe = tribe_id;
    cult.origin_x = fx;
    cult.origin_y = fy;
    cult.origin_trigger = static_cast<uint8_t>(trigger);
    cult.origin_outcome = avg_outcome;

    // Baseline random axes before applying trigger-organic bias
    cult.cosmology     = static_cast<uint8_t>(simRngRange(12));
    cult.ritual        = static_cast<uint8_t>(simRngRange(10));
    cult.taboo         = static_cast<uint8_t>(simRngRange(10));
    cult.gematria_mod  = static_cast<uint8_t>(3 + simRngRange(7)); // 3..9
    cult.gematria_rule = static_cast<uint8_t>(simRngRange(4));
    cult.gematria_k    = static_cast<uint8_t>(simRngRange(cult.gematria_mod));
    cult.practice      = static_cast<uint8_t>(simRngRange(8));
    cult.eschatology   = static_cast<uint8_t>(simRngRange(8));

    bool apply_bias = (simRngRange(100) < 82);
    if (apply_bias) {
        switch (trigger) {
            case TRIG_NVS_REWIND:
                cult.cosmology   = COSMO_RECURSIVE_PLAYBACK;
                cult.eschatology = ESCH_BREAK_LOOP;
                cult.ritual      = (simRngNext() & 1U) ? RIT_SYNC_STASIS : RIT_SIGIL_PROCESSION;
                cult.practice    = (simRngNext() & 1U) ? PRAC_DIMENSIONAL_ANCHOR : PRAC_HUD_HARVEST;
                break;
            case TRIG_LDR_SHIFT:
                cult.cosmology   = COSMO_PHOTONIC_BREATH;
                cult.ritual      = RIT_ECLIPSE_NOCTURNE;
                cult.taboo       = TABOO_SOLAR_FAST;
                cult.practice    = PRAC_RGB_SEMAPHORE;
                break;
            case TRIG_BEZEL_PROXIMITY:
                cult.cosmology   = COSMO_HOLLOW_BEZEL;
                cult.ritual      = RIT_BEZEL_VIGIL;
                cult.taboo       = (simRngNext() & 1U) ? TABOO_BORDER_SILENCE : TABOO_DIAGONAL_BAN;
                cult.practice    = PRAC_HUD_HARVEST;
                cult.eschatology = ESCH_BREACH_GLASS;
                break;
            case TRIG_TOUCH_SCAR:
                cult.cosmology   = COSMO_WOUND_GNOSTICISM;
                cult.taboo       = TABOO_TOUCH_QUARANTINE;
                cult.ritual      = (simRngNext() & 1U) ? RIT_VECTOR_CONVERGE : RIT_ENTROPIC_OFFERING;
                cult.practice    = PRAC_TERRAIN_ETCHING;
                cult.eschatology = ESCH_GREAT_ETCHING;
                break;
            case TRIG_UPLINK_ACTIVE:
                cult.cosmology   = COSMO_ETHEREAL_UPLINK;
                cult.eschatology = ESCH_UPLOAD_RIVER;
                cult.ritual      = RIT_BINARY_OSC;
                cult.practice    = (simRngNext() & 1U) ? PRAC_UPLINK_CHANNEL : PRAC_TELEPATHY_SPIRE;
                break;
            case TRIG_RUIN_PROXIMITY:
                cult.cosmology   = COSMO_NECRO_SUBSTRATE;
                cult.ritual      = RIT_RUIN_ENCIRCLEMENT;
                cult.taboo       = TABOO_RUIN_INVIOLABLE;
                cult.practice    = PRAC_NECRO_RESURRECT;
                cult.eschatology = ESCH_ETERNAL_RUIN;
                break;
            case TRIG_GEO_FORMATION:
                cult.cosmology   = (simRngNext() & 1U) ? COSMO_ORTHOGONAL_LATTICE : COSMO_SYMPATHETIC_RESONANCE;
                cult.ritual      = RIT_TRIADIC_CIRCUIT;
                cult.taboo       = TABOO_DIAGONAL_BAN;
                cult.practice    = PRAC_LEY_TRIANGULATION;
                break;
            case TRIG_COORD_PARITY:
                cult.cosmology     = COSMO_ORTHOGONAL_LATTICE;
                cult.gematria_rule = (simRngNext() & 1U) ? GEM_PARITY : GEM_SUM_MOD;
                cult.taboo         = TABOO_GEMATRIA_BUILD;
                cult.ritual        = RIT_SIGIL_PROCESSION;
                break;
            case TRIG_PRIME_POP:
                cult.cosmology     = COSMO_SWARM_MANIFOLD;
                cult.gematria_rule = GEM_PRIME_XY;
                cult.ritual        = RIT_COUNTER_ORBIT;
                cult.eschatology   = ESCH_ABSOLUTE_SYNCHRONY;
                break;
            case TRIG_CYCLE_MODULO:
                cult.cosmology   = (simRngNext() & 1U) ? COSMO_NULL_MYSTICISM : COSMO_CHROMATIC_ESCHATOLOGY;
                cult.ritual      = RIT_SYNC_STASIS;
                cult.eschatology = ESCH_QUIET_ZERO;
                break;
            default:
                break;
        }
    }

    if (avg_outcome < 0 && simRngRange(100) < 40) {
        if (cult.taboo == TABOO_KINETIC_VOW) {
            cult.taboo = TABOO_ANTI_ACCUMULATE;
        }
        if (cult.cosmology == COSMO_SWARM_MANIFOLD) {
            cult.cosmology = COSMO_ENTROPIC_ALCHEMY;
        }
    }

    cult.efficacy = (avg_outcome >= 0) ? 14 : 6;
    cult.cohesion = 56;
    cult.belief_pressure = 8;
    cult.doubt = 12;
    cult.eschatology_progress = 0;
    cult.adherent_count = 0;
    cult.mutation_flags = 0;
    cult.anchor_sector = sec;
    cult.anchor_x = fx;
    cult.anchor_y = fy;
    cult.ritual_count = 0;

    buildProceduralCultName(cult);

    // Assign as tribe's primary cult if tribe lacks an active one
    bool had_active_cult = (t.primary_cult_id < MAX_CULTS && g_world.cults[t.primary_cult_id].active == 1);
    if (!had_active_cult) {
        t.primary_cult_id = cult.id;
    }
    t.schism_cooldown = 70;
    t.ritual_sync_count = 0;

    // Initial flock conversion
    for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
        Creature& c = g_world.creatures[i];
        if (c.id == 0 || c.tribe_id != tribe_id) continue;
        bool eager = (c.role == ROLE_MYSTIC || c.role == ROLE_ELDER || !had_active_cult);
        if (eager && simRngRange(100) < (had_active_cult ? 40 : 68)) {
            c.cult_id = cult.id;
            c.cult_devotion = static_cast<uint8_t>(120 + simRngRange(70));
            c.signal_id = static_cast<uint8_t>(0x80U | cult.id);
            c.signal_timer = 12;
            cult.adherent_count++;
        }
    }

    // Clear triggering entries from ring buffer so genesis doesn't re-fire immediately
    for (uint8_t k = 0; k < APOPHENIA_BUF_LEN; ++k) {
        if (t.apophenia_triggers[k] == static_cast<uint8_t>(trigger)) {
            t.apophenia_triggers[k] = TRIG_NONE;
            t.apophenia_outcomes[k] = 0;
        }
    }

    simLogChronicle(sec, CHRON_OCCULT, EV_CULT_FOUNDED,
                    cult.id, tribe_id, static_cast<uint16_t>(trigger), cult.cosmology);
}

void observeSpontaneousApophenia() {
    uint32_t cyc = g_world.header.total_cycles;
    for (uint8_t tid = 0; tid < MAX_TRIBES; ++tid) {
        Tribe& t = g_world.tribes[tid];
        if (!t.active || t.population < 3 || t.home_sector >= WORLD_SECTORS) continue;
        if (((cyc + static_cast<uint32_t>(tid) * 13U) % 47U) != 0U) continue;

        uint8_t sec = t.home_sector;
        int8_t mood_outcome = (t.morale_avg >= 135) ? 20 : ((t.morale_avg <= 95) ? -20 : 16);

        // Prime population coincidence
        if (t.population >= 5 && isSmallPrime(t.population) && simRngRange(100) < 35) {
            simRecordApophenia(tid, TRIG_PRIME_POP, mood_outcome);
            continue;
        }

        // Uplink active coincidence
        if (g_world.header.uplink_active && simRngRange(100) < 40) {
            simRecordApophenia(tid, TRIG_UPLINK_ACTIVE, 20);
            continue;
        }

        // Scan tribe's creatures in home_sector for spatial anomalies
        uint8_t bezel_cnt = 0;
        uint8_t ruin_cnt = 0;
        uint8_t scar_cnt = 0;
        uint8_t aligned_cnt = 0;
        uint8_t ref_x = 0xFF;

        for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
            const Creature& c = g_world.creatures[i];
            if (c.id == 0 || c.tribe_id != tid || c.sector != sec) continue;

            if (isEdgeTile(c.x, c.y)) bezel_cnt++;
            const Tile& tile = g_world.tiles[sec][tileIndex(c.x, c.y)];
            if (tile.terrain() == TERRAIN_RUIN_FLOOR || tile.bldgState() == BSTATE_RUIN) ruin_cnt++;
            if (tile.terrain() == TERRAIN_SCAR || tile.touch_charge >= 40) scar_cnt++;
            if (ref_x == 0xFF) ref_x = c.x;
            else if (c.x == ref_x) aligned_cnt++;

            // Opportunistic dead-cult revival when walking over old etched sigils
            if (t.primary_cult_id >= MAX_CULTS || g_world.cults[t.primary_cult_id].active != 1) {
                simTryReviveDeadCult(tid, sec, c.x, c.y);
            }
        }

        if (scar_cnt >= 1) {
            simRecordApophenia(tid, TRIG_TOUCH_SCAR, -20);
        } else if (ruin_cnt >= 1) {
            simRecordApophenia(tid, TRIG_RUIN_PROXIMITY, mood_outcome);
        } else if (bezel_cnt >= 2) {
            simRecordApophenia(tid, TRIG_BEZEL_PROXIMITY, mood_outcome);
        } else if (aligned_cnt >= 2) {
            simRecordApophenia(tid, TRIG_GEO_FORMATION, mood_outcome);
        } else if ((cyc % 111U) < 47U && simRngRange(100) < 28) {
            simRecordApophenia(tid, TRIG_CYCLE_MODULO, mood_outcome);
        }
    }
}

void assignRitualTarget(const Cult& cult, uint8_t slot_idx, Creature& c) {
    uint8_t ax = cult.anchor_x;
    uint8_t ay = cult.anchor_y;
    if (ax >= SECTOR_W) ax = SECTOR_W / 2;
    if (ay >= SECTOR_H) ay = SECTOR_H / 2;

    int16_t tx = ax;
    int16_t ty = ay;

    switch (cult.ritual) {
        case RIT_TRIADIC_CIRCUIT: {
            static constexpr int8_t kTriX[3] = {0, -2, 2};
            static constexpr int8_t kTriY[3] = {-2, 1, 1};
            tx = static_cast<int16_t>(ax) + kTriX[slot_idx % 3];
            ty = static_cast<int16_t>(ay) + kTriY[slot_idx % 3];
            break;
        }
        case RIT_COUNTER_ORBIT: {
            static constexpr int8_t kOrbX[8] = {2, 2, 0, -2, -2, -2, 0, 2};
            static constexpr int8_t kOrbY[8] = {0, 2, 2, 2, 0, -2, -2, -2};
            uint8_t phase = static_cast<uint8_t>((g_world.header.total_cycles / 3U) & 7U);
            uint8_t idx = (slot_idx & 1U) ? static_cast<uint8_t>((phase + slot_idx) & 7U)
                                          : static_cast<uint8_t>((8U - phase + slot_idx) & 7U);
            tx = static_cast<int16_t>(ax) + kOrbX[idx];
            ty = static_cast<int16_t>(ay) + kOrbY[idx];
            break;
        }
        case RIT_BEZEL_VIGIL: {
            uint8_t edge = static_cast<uint8_t>(slot_idx % 3U);
            if (edge == 0) { tx = static_cast<int16_t>(4 + (slot_idx * 3) % 12); ty = 0; }
            else if (edge == 1) { tx = 0; ty = static_cast<int16_t>(2 + (slot_idx * 2) % 9); }
            else { tx = SECTOR_W - 1; ty = static_cast<int16_t>(2 + (slot_idx * 2) % 9); }
            break;
        }
        case RIT_SIGIL_PROCESSION: {
            // Find nearest sacred coordinate near anchor
            bool found = false;
            for (int8_t dy = -2; dy <= 2 && !found; ++dy) {
                for (int8_t dx = -2; dx <= 2 && !found; ++dx) {
                    int16_t nx = static_cast<int16_t>(ax) + dx + static_cast<int16_t>(slot_idx % 3) - 1;
                    int16_t ny = static_cast<int16_t>(ay) + dy;
                    if (nx >= 0 && nx < SECTOR_W && ny >= 0 && ny < SECTOR_H &&
                        simIsSacredCoord(cult, static_cast<uint8_t>(nx), static_cast<uint8_t>(ny))) {
                        tx = nx;
                        ty = ny;
                        found = true;
                    }
                }
            }
            break;
        }
        case RIT_SYNC_STASIS: {
            tx = c.x;
            ty = c.y;
            break;
        }
        case RIT_BINARY_OSC: {
            int8_t shift = ((g_world.header.total_cycles & 1U) == (slot_idx & 1U)) ? -1 : 1;
            tx = static_cast<int16_t>(ax) + shift * 2;
            ty = static_cast<int16_t>(ay) + static_cast<int16_t>(slot_idx % 3) - 1;
            break;
        }
        case RIT_ENTROPIC_OFFERING: {
            tx = ax;
            ty = ay;
            break;
        }
        case RIT_ECLIPSE_NOCTURNE: {
            tx = static_cast<int16_t>(SECTOR_W / 2) + static_cast<int16_t>(slot_idx % 3) - 1;
            ty = static_cast<int16_t>(SECTOR_H / 2) + static_cast<int16_t>(slot_idx / 3) - 1;
            break;
        }
        case RIT_RUIN_ENCIRCLEMENT: {
            uint8_t rx = ax, ry = ay;
            bool found = false;
            for (uint8_t y = 1; y < SECTOR_H - 1 && !found; ++y) {
                for (uint8_t x = 1; x < SECTOR_W - 1 && !found; ++x) {
                    const Tile& tl = g_world.tiles[c.sector][tileIndex(x, y)];
                    if (tl.bldgState() == BSTATE_RUIN || tl.terrain() == TERRAIN_RUIN_FLOOR) {
                        rx = x;
                        ry = y;
                        found = true;
                    }
                }
            }
            static constexpr int8_t kCardX[4] = {0, 1, 0, -1};
            static constexpr int8_t kCardY[4] = {-1, 0, 1, 0};
            tx = static_cast<int16_t>(rx) + kCardX[slot_idx & 3U];
            ty = static_cast<int16_t>(ry) + kCardY[slot_idx & 3U];
            break;
        }
        case RIT_VECTOR_CONVERGE:
        default: {
            tx = static_cast<int16_t>(ax) + static_cast<int16_t>(slot_idx) - 2;
            ty = ay;
            break;
        }
    }

    if (tx < 0) tx = 0;
    if (tx >= SECTOR_W) tx = SECTOR_W - 1;
    if (ty < 0) ty = 0;
    if (ty >= SECTOR_H) ty = SECTOR_H - 1;
    c.tx = static_cast<uint8_t>(tx);
    c.ty = static_cast<uint8_t>(ty);
}

void tickRitualsAndEfficacy() {
    uint32_t cyc = g_world.header.total_cycles;

    // 1. Recount living adherents per cult & check extinction
    uint8_t counts[MAX_CULTS] = {0};
    for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
        const Creature& c = g_world.creatures[i];
        if (c.id != 0 && c.cult_id < MAX_CULTS) {
            counts[c.cult_id]++;
        }
    }

    for (uint8_t cid = 0; cid < MAX_CULTS; ++cid) {
        Cult& cult = g_world.cults[cid];
        if (cult.active != 1) continue;
        cult.adherent_count = counts[cid];

        if (cult.adherent_count == 0 && cyc > cult.founded_cycle + 35U) {
            // Cult goes extinct -> becomes revivable (active == 2) & leaves ground-etched sigil!
            cult.active = 2;
            etchSigilInSector(cult.anchor_sector, cult.anchor_x, cult.anchor_y, cult.id, cult.sigil_seed);
            for (uint8_t tid = 0; tid < MAX_TRIBES; ++tid) {
                if (g_world.tribes[tid].primary_cult_id == cid) {
                    g_world.tribes[tid].primary_cult_id = 0xFF;
                }
            }
        }
    }

    // 2. Step creatures currently in CSTATE_RITUAL
    uint8_t sync_by_cult[MAX_CULTS] = {0};
    for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
        Creature& c = g_world.creatures[i];
        if (c.id == 0 || c.state != CSTATE_RITUAL) continue;
        if (c.cult_id >= MAX_CULTS || g_world.cults[c.cult_id].active != 1) {
            c.state = CSTATE_IDLE;
            c.action_timer = 0;
            continue;
        }
        const Cult& cult = g_world.cults[c.cult_id];

        // Dynamic choreography update for orbiting / oscillating rituals
        if (cult.ritual == RIT_COUNTER_ORBIT || cult.ritual == RIT_BINARY_OSC) {
            assignRitualTarget(cult, static_cast<uint8_t>(i & 7U), c);
        }

        // Movement toward (c.tx, c.ty) is handled smoothly by world_core.cpp;
        // only flash an occasional ritual sigil bubble instead of spamming every tick.
        if (((cyc + static_cast<uint32_t>(i) * 13UL) % 48UL) == 0UL) {
            c.signal_id = static_cast<uint8_t>(0x80U | cult.id);
            c.signal_timer = 6;
        }
        sync_by_cult[cult.id]++;

        if (c.action_timer > 1) {
            c.action_timer--;
        } else {
            c.action_timer = 0;
            c.state = CSTATE_IDLE;
        }
    }

    // Credit ritual synchronization when >= 3 adherents perform simultaneously
    if ((cyc % 6U) == 0U) {
        for (uint8_t cid = 0; cid < MAX_CULTS; ++cid) {
            Cult& cult = g_world.cults[cid];
            if (cult.active != 1 || sync_by_cult[cid] < 3) continue;
            if (cult.ritual_count < 65000U) cult.ritual_count++;
            if (cult.origin_tribe < MAX_TRIBES && g_world.tribes[cult.origin_tribe].active) {
                Tribe& t = g_world.tribes[cult.origin_tribe];
                if (t.ritual_sync_count < 255) t.ritual_sync_count++;
                if (cult.ritual == RIT_ENTROPIC_OFFERING) {
                    for (uint8_t r = 0; r < 3; ++r) {
                        if (t.stockpiles[r] > 2) {
                            t.stockpiles[r]--;
                            break;
                        }
                    }
                }
            }
        }
    }

    // 3. Periodically convene new rituals
    for (uint8_t cid = 0; cid < MAX_CULTS; ++cid) {
        Cult& cult = g_world.cults[cid];
        if (cult.active != 1 || cult.adherent_count < 2) continue;

        uint32_t cadence = (cult.ritual == RIT_ECLIPSE_NOCTURNE && g_world.header.eclipse_active) ? 14U : 28U;
        if (((cyc + static_cast<uint32_t>(cid) * 5U) % cadence) != 0U) continue;

        uint8_t convened = 0;
        for (uint8_t i = 0; i < MAX_CREATURES && convened < 5; ++i) {
            Creature& c = g_world.creatures[i];
            if (c.id == 0 || c.cult_id != cid || c.sector != cult.anchor_sector) continue;
            if (c.state != CSTATE_IDLE && c.state != CSTATE_MOVE) continue;
            if (c.energy < 40) continue;

            c.state = CSTATE_RITUAL;
            c.action_timer = 14;
            assignRitualTarget(cult, convened, c);
            convened++;
        }
    }

    // 4. Evaluate empirical efficacy & mutate doctrine under high doubt
    for (uint8_t cid = 0; cid < MAX_CULTS; ++cid) {
        Cult& cult = g_world.cults[cid];
        if (cult.active != 1) continue;
        if (((cyc + static_cast<uint32_t>(cid) * 11U) % 59U) != 0U) continue;

        uint32_t morale_sum = 0;
        uint32_t energy_sum = 0;
        uint8_t cnt = 0;
        for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
            const Creature& c = g_world.creatures[i];
            if (c.id != 0 && c.cult_id == cid) {
                morale_sum += c.morale;
                energy_sum += c.energy;
                cnt++;
            }
        }
        if (cnt == 0) continue;

        int16_t avg_morale = static_cast<int16_t>(morale_sum / cnt);
        int16_t avg_energy = static_cast<int16_t>(energy_sum / cnt);
        int16_t delta = 0;

        if (avg_morale >= 135 && avg_energy >= 115) delta += 10;
        else if (avg_morale < 95 || avg_energy < 80) delta -= 12;
        else delta += (simRngNext() & 1U) ? 4 : -4;

        // Contextual resonance bonuses
        if (cult.ritual == RIT_ECLIPSE_NOCTURNE && g_world.header.eclipse_active) delta += 10;
        if (cult.practice == PRAC_UPLINK_CHANNEL && g_world.header.uplink_active) delta += 8;
        if (cult.taboo == TABOO_ANTI_ACCUMULATE && cult.origin_tribe < MAX_TRIBES) {
            const Tribe& t = g_world.tribes[cult.origin_tribe];
            if (t.stockpiles[0] + t.stockpiles[1] + t.stockpiles[2] > 75) delta -= 8;
        }

        cult.efficacy = clampI8(static_cast<int16_t>(cult.efficacy) + delta);

        if (delta > 0) {
            cult.cohesion = clampU8Add(cult.cohesion, 4, 100);
            cult.doubt = clampU8Sub(cult.doubt, 3);
        } else {
            cult.cohesion = clampU8Sub(cult.cohesion, 5);
            cult.doubt = clampU8Add(cult.doubt, 7, 100);
        }

        // Empirical Doctrine Reform: high doubt + negative efficacy mutates 1 axis
        if (cult.doubt >= 55 && cult.efficacy < 0) {
            uint8_t axis = static_cast<uint8_t>(simRngRange(4));
            if (axis == 0) cult.ritual = static_cast<uint8_t>(simRngRange(10));
            else if (axis == 1) cult.taboo = static_cast<uint8_t>(simRngRange(10));
            else if (axis == 2) cult.practice = static_cast<uint8_t>(simRngRange(8));
            else cult.gematria_k = static_cast<uint8_t>(simRngRange(cult.gematria_mod));
            cult.doubt = static_cast<uint8_t>(cult.doubt / 2U);
        }
    }
}

void manifestLeyLine(const Cult& cult) {
    uint8_t sec = cult.anchor_sector;
    if (sec >= WORLD_SECTORS) return;
    SectorOverlay& ov = g_world.overlays[sec];

    // Look for 2 node tiles (buildings or sacred anchor) separated by >= 3 tiles
    uint8_t x1 = cult.anchor_x, y1 = cult.anchor_y;
    uint8_t x2 = 0xFF, y2 = 0xFF;

    for (uint8_t attempt = 0; attempt < 24; ++attempt) {
        uint8_t rx = static_cast<uint8_t>(1 + simRngRange(SECTOR_W - 2));
        uint8_t ry = static_cast<uint8_t>(1 + simRngRange(SECTOR_H - 2));
        uint8_t dist = static_cast<uint8_t>(absDiffU8(rx, x1) + absDiffU8(ry, y1));
        if (dist < 4) continue;
        const Tile& tl = g_world.tiles[sec][tileIndex(rx, ry)];
        if (tl.bldgId() != BLDG_NONE || simIsSacredCoord(cult, rx, ry)) {
            x2 = rx;
            y2 = ry;
            break;
        }
    }
    if (x2 == 0xFF) return;

    // Avoid duplicate ley lines for the same cult on nearly identical endpoints
    for (uint8_t i = 0; i < 4; ++i) {
        if (ov.ley_lines[i].active && ov.ley_lines[i].cult_id == cult.id &&
            absDiffU8(ov.ley_lines[i].x2, x2) <= 1 && absDiffU8(ov.ley_lines[i].y2, y2) <= 1) {
            return;
        }
    }

    int8_t slot = -1;
    for (uint8_t i = 0; i < 4; ++i) {
        if (!ov.ley_lines[i].active) {
            slot = static_cast<int8_t>(i);
            break;
        }
    }
    if (slot < 0) return; // Cap at 4 active ley lines per sector

    ov.ley_lines[slot].active = 1;
    ov.ley_lines[slot].x1 = x1;
    ov.ley_lines[slot].y1 = y1;
    ov.ley_lines[slot].x2 = x2;
    ov.ley_lines[slot].y2 = y2;
    ov.ley_lines[slot].cult_id = cult.id;

    simLogChronicle(sec, CHRON_OCCULT, EV_LEY_LINE_MANIFEST, cult.id, x1, y1, x2);
}

void applyLeyLinePhysics() {
    uint32_t cyc = g_world.header.total_cycles;
    if ((cyc % 23U) != 0U) return;

    uint8_t sec = static_cast<uint8_t>((cyc / 23U) % WORLD_SECTORS);
    const SectorOverlay& ov = g_world.overlays[sec];

    for (uint8_t l = 0; l < 4; ++l) {
        const LeyLine& ll = ov.ley_lines[l];
        if (!ll.active) continue;

        // Integer Bresenham walk across the Ley Line
        int16_t x0 = ll.x1;
        int16_t y0 = ll.y1;
        int16_t x1 = ll.x2;
        int16_t y1 = ll.y2;
        int16_t dx = (x1 > x0) ? (x1 - x0) : (x0 - x1);
        int16_t sx = (x0 < x1) ? 1 : -1;
        int16_t dy = -((y1 > y0) ? (y1 - y0) : (y0 - y1));
        int16_t sy = (y0 < y1) ? 1 : -1;
        int16_t err = dx + dy;

        for (uint8_t step = 0; step < 32; ++step) {
            if (x0 >= 0 && x0 < SECTOR_W && y0 >= 0 && y0 < SECTOR_H) {
                Tile& tile = g_world.tiles[sec][tileIndex(static_cast<uint8_t>(x0), static_cast<uint8_t>(y0))];
                // Spontaneous crystal/spore growth along crossed tiles
                if (tile.bldgId() == BLDG_NONE && tile.terrain() != TERRAIN_WATER &&
                    tile.terrain() != TERRAIN_WALL && simRngRange(100) < 12) {
                    if (tile.resType() == RES_NONE) {
                        uint8_t bio = g_world.sector_biomes[sec];
                        tile.setResType((bio == BIOME_CRYSTAL) ? RES_CRYSTAL : RES_ORGANIC);
                        tile.setResAmt(1);
                    } else if (tile.resAmt() < 3) {
                        tile.setResAmt(static_cast<uint8_t>(tile.resAmt() + 1));
                    }
                } else if (tile.bldgId() != BLDG_NONE && tile.bldgState() == BSTATE_NORMAL &&
                           simRngRange(100) < 15) {
                    tile.setBldgState(BSTATE_EMPOWERED);
                }
            }
            if (x0 == x1 && y0 == y1) break;
            int16_t e2 = static_cast<int16_t>(2 * err);
            if (e2 >= dy) { err += dy; x0 += sx; }
            if (e2 <= dx) { err += dx; y0 += sy; }
        }

        // Accelerate mutation on creatures standing near Ley Line endpoints/midpoint
        uint8_t mx = static_cast<uint8_t>((ll.x1 + ll.x2) / 2U);
        uint8_t my = static_cast<uint8_t>((ll.y1 + ll.y2) / 2U);
        for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
            Creature& c = g_world.creatures[i];
            if (c.id == 0 || c.sector != sec) continue;
            if (absDiffU8(c.x, mx) <= 1 && absDiffU8(c.y, my) <= 1 && simRngRange(100) < 18) {
                c.flags |= CFLAG_MUTATED;
                uint8_t g = static_cast<uint8_t>(simRngRange(6));
                c.genes[g] = clampU8Add(c.genes[g], 6, 255);
            }
        }
    }
}

bool sectorHasSpire(uint8_t sec) {
    for (uint16_t idx = 0; idx < SECTOR_TILES; ++idx) {
        const Tile& tl = g_world.tiles[sec][idx];
        if (tl.bldgId() == BLDG_RESONANCE_SPIRE && tl.bldgState() != BSTATE_RUIN) {
            return true;
        }
    }
    return false;
}

void tickHyperstition() {
    uint32_t cyc = g_world.header.total_cycles;
    applyLeyLinePhysics();

    for (uint8_t cid = 0; cid < MAX_CULTS; ++cid) {
        Cult& cult = g_world.cults[cid];
        if (cult.active != 1) continue;
        if (((cyc + static_cast<uint32_t>(cid) * 7U) % 41U) != 0U) continue;

        uint8_t sync_cnt = 0;
        if (cult.origin_tribe < MAX_TRIBES && g_world.tribes[cult.origin_tribe].active) {
            sync_cnt = g_world.tribes[cult.origin_tribe].ritual_sync_count;
        }

        // Build or decay belief pressure
        if (cult.cohesion >= 70 && (sync_cnt >= 5 || cult.ritual_count >= 5)) {
            uint8_t gain = (cult.practice == PRAC_UPLINK_CHANNEL && g_world.header.uplink_active) ? 6 : 4;
            cult.belief_pressure = clampU8Add(cult.belief_pressure, gain, 100);
        } else if (cult.cohesion < 45) {
            cult.belief_pressure = clampU8Sub(cult.belief_pressure, 2);
        }

        if (cult.belief_pressure < 30) continue;

        uint8_t sec = cult.anchor_sector;
        if (sec >= WORLD_SECTORS) continue;

        // 1. Manifest luminous Ley-Lines
        if ((cult.practice == PRAC_LEY_TRIANGULATION || cult.belief_pressure >= 42) &&
            simRngRange(100) < 35) {
            manifestLeyLine(cult);
        }

        // 2. Ground-Etched 15x15 Sigils
        if (cult.practice == PRAC_TERRAIN_ETCHING || cult.belief_pressure >= 65) {
            etchSigilInSector(sec, cult.anchor_x, cult.anchor_y, cult.id, cult.sigil_seed);
        }

        // 3. Dimensional Anchor NVS Persistence
        if (cult.practice == PRAC_DIMENSIONAL_ANCHOR && cult.belief_pressure >= 50) {
            g_meta.dim_anchor_active = 1;
            g_meta.dim_anchor_sector = sec;
            g_meta.dim_anchor_x = cult.anchor_x;
            g_meta.dim_anchor_y = cult.anchor_y;
        }

        // 4. Telepathy Spire cross-sector cult transmission
        if (cult.practice == PRAC_TELEPATHY_SPIRE && cult.belief_pressure >= 45 &&
            sectorHasSpire(sec) && simRngRange(100) < 28) {
            uint8_t target_sec = static_cast<uint8_t>(simRngRange(WORLD_SECTORS));
            if (target_sec != sec && sectorHasSpire(target_sec)) {
                for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
                    Creature& c = g_world.creatures[i];
                    if (c.id != 0 && c.sector == target_sec && c.cult_id != cid) {
                        c.cult_id = cid;
                        c.cult_devotion = 135;
                        c.signal_id = static_cast<uint8_t>(0x80U | cid);
                        c.signal_timer = 10;
                        break;
                    }
                }
            }
        }

        // 5. HUD Harvest subtle flicker
        if (cult.practice == PRAC_HUD_HARVEST && cult.belief_pressure >= 65 &&
            sec == g_world.header.active_sector && g_world.hud_erosion_timer == 0 &&
            simRngRange(100) < 25) {
            g_world.hud_erosion_timer = 10;
            g_world.hud_erosion_mode = 3;
        }

        // 6. Reality Bleed -> TERRAIN_ANOMALY mutation
        if (cult.belief_pressure >= 58 && simRngRange(100) < 24) {
            int16_t ax = static_cast<int16_t>(cult.anchor_x) + static_cast<int16_t>(simRngRange(3)) - 1;
            int16_t ay = static_cast<int16_t>(cult.anchor_y) + static_cast<int16_t>(simRngRange(3)) - 1;
            if (ax >= 1 && ax < SECTOR_W - 1 && ay >= 1 && ay < SECTOR_H - 1) {
                Tile& tl = g_world.tiles[sec][tileIndex(static_cast<uint8_t>(ax), static_cast<uint8_t>(ay))];
                uint8_t tr = tl.terrain();
                if (tr != TERRAIN_ANOMALY && tr != TERRAIN_WATER && tr != TERRAIN_WALL &&
                    tr != TERRAIN_BRIDGE_LOCK && tr != TERRAIN_BRIDGE_OPEN) {
                    tl.setTerrain(TERRAIN_ANOMALY);
                    simLogChronicle(sec, CHRON_OCCULT, EV_REALITY_BLEED,
                                    cult.id, static_cast<uint16_t>(ax), static_cast<uint16_t>(ay), 0);
                }
            }
        }

        // 7. Eschatology Progress & Climax
        if (cult.belief_pressure >= 50 && cult.eschatology_progress < 100) {
            uint8_t step = 3;
            if (cult.eschatology == ESCH_UPLOAD_RIVER && g_world.header.uplink_active) step = 7;
            else if (cult.eschatology == ESCH_BREAK_LOOP && g_meta.timeline_rewinds > 0) step = 8;
            else if (cult.eschatology == ESCH_PAN_CONVERSION && cult.adherent_count >= 10) step = 6;
            else if (cult.eschatology == ESCH_ABSOLUTE_SYNCHRONY && sync_cnt >= 8) step = 6;

            uint8_t prev = cult.eschatology_progress;
            cult.eschatology_progress = clampU8Add(cult.eschatology_progress, step, 100);

            if (prev < 100 && cult.eschatology_progress == 100) {
                simLogChronicle(sec, CHRON_OCCULT, EV_ESCHATOLOGY_REACHED,
                                cult.id, cult.eschatology, cult.origin_tribe, 0);
                if (cult.origin_tribe < MAX_TRIBES && g_world.tribes[cult.origin_tribe].active) {
                    Tribe& t = g_world.tribes[cult.origin_tribe];
                    t.awareness = clampU8Add(t.awareness, 12, 100);
                    if (cult.eschatology == ESCH_BREACH_GLASS) {
                        simTryTriggerBridgeBreach(t.id, sec);
                    }
                }
                if (sec == g_world.header.active_sector) {
                    g_world.hud_erosion_timer = 16;
                    g_world.hud_erosion_mode = 1;
                }
            }
        }
    }
}

void tickSchismAndSyncretism() {
    uint32_t cyc = g_world.header.total_cycles;

    // Decrement tribe schism cooldowns
    if ((cyc % 5U) == 0U) {
        for (uint8_t tid = 0; tid < MAX_TRIBES; ++tid) {
            if (g_world.tribes[tid].schism_cooldown > 0) {
                g_world.tribes[tid].schism_cooldown--;
            }
        }
    }

    // 1. Heretical Schism: low cohesion (< 40) in large tribe (pop > 14)
    if ((cyc % 37U) == 0U) {
        for (uint8_t tid = 0; tid < MAX_TRIBES; ++tid) {
            Tribe& t = g_world.tribes[tid];
            if (!t.active || t.population <= 14 || t.schism_cooldown > 0) continue;
            if (t.primary_cult_id >= MAX_CULTS) continue;
            Cult& parent = g_world.cults[t.primary_cult_id];
            if (parent.active != 1 || parent.cohesion >= 40) continue;

            int8_t slot = findFreeCultSlot();
            if (slot < 0) continue;

            Cult& heresy = g_world.cults[slot];
            heresy = parent; // Clone genome
            heresy.active = 1;
            heresy.id = static_cast<uint8_t>(slot);
            heresy.parent_id = parent.id;
            heresy.parent_b_id = 0xFF;
            // Preserve parent sigil_seed while setting bit 0 so renderer displays inverted + slashed heresy sigil
            heresy.sigil_seed = parent.sigil_seed;
            heresy.sigil_seed_b = 0;
            heresy.founded_cycle = cyc;
            heresy.origin_tribe = tid;
            heresy.mutation_flags = static_cast<uint8_t>(parent.mutation_flags | 1U); // Heretical Inversion

            // Flip 1-2 axes
            heresy.taboo = static_cast<uint8_t>((parent.taboo + 1 + simRngRange(9)) % 10);
            if (simRngNext() & 1U) {
                heresy.ritual = static_cast<uint8_t>((parent.ritual + 1 + simRngRange(9)) % 10);
            } else {
                heresy.eschatology = static_cast<uint8_t>((parent.eschatology + 1 + simRngRange(7)) % 8);
            }

            heresy.cohesion = 62;
            heresy.doubt = 10;
            heresy.belief_pressure = 12;
            heresy.eschatology_progress = 0;
            heresy.adherent_count = 0;
            heresy.ritual_count = 0;
            buildProceduralCultName(heresy);

            // Split adherents between orthodoxy and heresy
            for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
                Creature& c = g_world.creatures[i];
                if (c.id != 0 && c.tribe_id == tid && c.cult_id == parent.id) {
                    if (simRngRange(100) < 42) {
                        c.cult_id = heresy.id;
                        c.cult_devotion = 150;
                        c.signal_id = static_cast<uint8_t>(0x80U | heresy.id);
                        c.signal_timer = 12;
                        heresy.adherent_count++;
                    }
                }
            }

            parent.cohesion = 52; // Remaining loyalists consolidate
            t.schism_cooldown = 140;

            simLogChronicle(t.home_sector, CHRON_OCCULT, EV_CULT_SCHISM,
                            heresy.id, parent.id, tid, 0);
            break;
        }
    }

    // 2. Syncretic Fusion: peaceful inter-tribe contact (diplomacy > 40) between two different cults
    if ((cyc % 83U) == 0U) {
        for (uint8_t a = 0; a < MAX_TRIBES; ++a) {
            Tribe& ta = g_world.tribes[a];
            if (!ta.active || ta.primary_cult_id >= MAX_CULTS) continue;
            Cult& ca = g_world.cults[ta.primary_cult_id];
            if (ca.active != 1 || (ca.mutation_flags & 2U) != 0U) continue;

            for (uint8_t b = static_cast<uint8_t>(a + 1); b < MAX_TRIBES; ++b) {
                Tribe& tb = g_world.tribes[b];
                if (!tb.active || tb.primary_cult_id >= MAX_CULTS) continue;
                if (ta.primary_cult_id == tb.primary_cult_id) continue;
                if (ta.diplomacy[b] <= 40 || tb.diplomacy[a] <= 40) continue;
                if (!isBridgeOpen(g_world.header.bridge_mask, ta.home_sector, tb.home_sector)) continue;

                Cult& cb = g_world.cults[tb.primary_cult_id];
                if (cb.active != 1 || (cb.mutation_flags & 2U) != 0U) continue;
                if (simRngRange(100) >= 22) continue;

                int8_t slot = findFreeCultSlot();
                if (slot < 0) return;

                Cult& syn = g_world.cults[slot];
                syn = Cult{};
                syn.active = 1;
                syn.id = static_cast<uint8_t>(slot);
                syn.parent_id = ca.id;
                syn.parent_b_id = cb.id;
                syn.sigil_seed = ca.sigil_seed;
                syn.sigil_seed_b = cb.sigil_seed;
                syn.founded_cycle = cyc;
                syn.origin_sector = ta.home_sector;
                syn.origin_tribe = a;
                syn.origin_x = ca.anchor_x;
                syn.origin_y = ca.anchor_y;

                // Fuse 6 axes across parent A and parent B
                syn.cosmology     = ca.cosmology;
                syn.ritual        = cb.ritual;
                syn.taboo         = (ca.cohesion >= cb.cohesion) ? ca.taboo : cb.taboo;
                syn.gematria_mod  = ca.gematria_mod;
                syn.gematria_rule = cb.gematria_rule;
                syn.gematria_k    = static_cast<uint8_t>(ca.gematria_k % syn.gematria_mod);
                syn.practice      = cb.practice;
                syn.eschatology   = ca.eschatology;
                syn.origin_trigger= ca.origin_trigger;
                syn.origin_outcome= 25;
                syn.efficacy      = 24;
                syn.cohesion      = 68;
                syn.belief_pressure = 18;
                syn.doubt         = 8;
                syn.mutation_flags = 2U; // Syncretic Fusion
                syn.anchor_sector = ta.home_sector;
                syn.anchor_x      = ca.anchor_x;
                syn.anchor_y      = ca.anchor_y;
                buildProceduralCultName(syn);

                // Adopt into both tribes
                ta.primary_cult_id = syn.id;
                tb.primary_cult_id = syn.id;
                for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
                    Creature& c = g_world.creatures[i];
                    if (c.id != 0 && (c.tribe_id == a || c.tribe_id == b) && simRngRange(100) < 55) {
                        c.cult_id = syn.id;
                        c.cult_devotion = 155;
                        c.signal_id = static_cast<uint8_t>(0x80U | syn.id);
                        c.signal_timer = 10;
                        syn.adherent_count++;
                    }
                }

                simLogChronicle(ta.home_sector, CHRON_OCCULT, EV_CULT_SYNCRETISM,
                                syn.id, ca.id, cb.id, 0);
                return;
            }
        }
    }
}

} // namespace

// ============================================================================
// Public API Implementations (declared in sim_api.h)
// ============================================================================

void simRecordApophenia(uint8_t tribe_id, ApopheniaTrigger trigger, int8_t outcome) {
    if (tribe_id >= MAX_TRIBES || trigger == TRIG_NONE) return;
    Tribe& t = g_world.tribes[tribe_id];
    if (!t.active) return;

    uint8_t h = static_cast<uint8_t>(t.apophenia_head % APOPHENIA_BUF_LEN);
    t.apophenia_triggers[h] = static_cast<uint8_t>(trigger);
    t.apophenia_outcomes[h] = outcome;
    t.apophenia_head = static_cast<uint8_t>((h + 1U) % APOPHENIA_BUF_LEN);

    // Check if this trigger coincides with a strong outcome (|outcome| >= 15) >= 2 times in the ring buffer
    uint8_t strong_matches = 0;
    int16_t outcome_sum = 0;
    for (uint8_t k = 0; k < APOPHENIA_BUF_LEN; ++k) {
        if (t.apophenia_triggers[k] == static_cast<uint8_t>(trigger)) {
            int8_t o = t.apophenia_outcomes[k];
            if (o >= 15 || o <= -15) {
                strong_matches++;
                outcome_sum += o;
            }
        }
    }

    if (strong_matches < 2) return;

    bool lacks_cult = (t.primary_cult_id >= MAX_CULTS ||
                       g_world.cults[t.primary_cult_id].active != 1);
    bool ripe_for_heresy = (!lacks_cult &&
                            g_world.cults[t.primary_cult_id].doubt >= 65 &&
                            t.schism_cooldown == 0);

    if (lacks_cult || ripe_for_heresy) {
        int8_t avg_out = clampI8(static_cast<int16_t>(outcome_sum / strong_matches));
        foundCultFromApophenia(tribe_id, trigger, avg_out);
    }
}

void simTickOccultEngine() {
    observeSpontaneousApophenia();
    tickRitualsAndEfficacy();
    tickHyperstition();
    tickSchismAndSyncretism();
}

void simTryReviveDeadCult(uint8_t tribe_id, uint8_t sector, uint8_t x, uint8_t y) {
    if (tribe_id >= MAX_TRIBES || sector >= WORLD_SECTORS || x >= SECTOR_W || y >= SECTOR_H) return;
    Tribe& t = g_world.tribes[tribe_id];
    if (!t.active) return;

    int8_t dead_cid = -1;
    const SectorOverlay& ov = g_world.overlays[sector];
    for (uint8_t i = 0; i < 4; ++i) {
        const EtchedSigil& es = ov.etched[i];
        if (!es.active || es.cult_id >= MAX_CULTS) continue;
        if (g_world.cults[es.cult_id].active != 2) continue;
        if (absDiffU8(es.x, x) <= 2 && absDiffU8(es.y, y) <= 2) {
            dead_cid = static_cast<int8_t>(es.cult_id);
            break;
        }
    }

    if (dead_cid < 0) {
        for (uint8_t cid = 0; cid < MAX_CULTS; ++cid) {
            const Cult& c = g_world.cults[cid];
            if (c.active == 2 && c.origin_sector == sector &&
                absDiffU8(c.origin_x, x) <= 2 && absDiffU8(c.origin_y, y) <= 2) {
                dead_cid = static_cast<int8_t>(cid);
                break;
            }
        }
    }

    if (dead_cid < 0) return;

    Cult& cult = g_world.cults[dead_cid];
    cult.active = 1;
    cult.mutation_flags |= 4U; // Revived
    cult.cohesion = 62;
    cult.doubt = 10;
    cult.belief_pressure = 18;
    cult.anchor_sector = sector;
    cult.anchor_x = x;
    cult.anchor_y = y;
    cult.origin_tribe = tribe_id;
    buildProceduralCultName(cult);

    if (t.primary_cult_id >= MAX_CULTS || g_world.cults[t.primary_cult_id].active != 1) {
        t.primary_cult_id = cult.id;
    }

    uint8_t converted = 0;
    for (uint8_t i = 0; i < MAX_CREATURES && converted < 5; ++i) {
        Creature& c = g_world.creatures[i];
        if (c.id != 0 && c.tribe_id == tribe_id && c.sector == sector) {
            c.cult_id = cult.id;
            c.cult_devotion = 150;
            c.signal_id = static_cast<uint8_t>(0x80U | cult.id);
            c.signal_timer = 12;
            converted++;
        }
    }
    cult.adherent_count = converted;

    simLogChronicle(sector, CHRON_OCCULT, EV_CULT_REVIVED, cult.id, tribe_id, sector, 0);
}

bool simIsSacredCoord(const Cult& cult, uint8_t x, uint8_t y) {
    uint8_t m = cult.gematria_mod;
    if (m < 3 || m > 9) m = 5;
    uint8_t k = static_cast<uint8_t>(cult.gematria_k % m);

    switch (cult.gematria_rule) {
        case GEM_SUM_MOD:
            return static_cast<uint8_t>((static_cast<uint16_t>(x) + y) % m) == k;
        case GEM_PROD_MOD:
            return static_cast<uint8_t>((static_cast<uint16_t>(x) * y) % m) == k;
        case GEM_PRIME_XY:
            return (isSmallPrime(x) || isSmallPrime(y)) &&
                   isSmallPrime(static_cast<uint8_t>(x + y));
        case GEM_PARITY:
            return (((x ^ y) & 1U) == (k & 1U));
        default:
            return static_cast<uint8_t>((static_cast<uint16_t>(x) + y) % m) == k;
    }
}

const char* simGetCosmologyName(uint8_t idx) {
    return (idx < 12) ? kCosmologyNames[idx] : "Unknown Cosmology";
}

const char* simGetRitualName(uint8_t idx) {
    return (idx < 10) ? kRitualNames[idx] : "Unknown Ritual";
}

const char* simGetTabooName(uint8_t idx) {
    return (idx < 10) ? kTabooNames[idx] : "Unknown Taboo";
}

const char* simGetPracticeName(uint8_t idx) {
    return (idx < 8) ? kPracticeNames[idx] : "Unknown Practice";
}

const char* simGetEschatologyName(uint8_t idx) {
    return (idx < 8) ? kEschatologyNames[idx] : "Unknown Eschatology";
}

const char* simGetTriggerName(uint8_t idx) {
    return (idx < 11) ? kTriggerNames[idx] : "Unknown Trigger";
}
