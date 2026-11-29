#pragma once
// NULLGARDEN - Locked Core Data Contracts & Fixed-Size Simulation Structures
// Zero dynamic allocation inside the simulation loop; total WorldState < 20 KB.

#include <stdint.h>
#include <stddef.h>

// ============================================================================
// Global Universe Dimensions & Pool Capacities
// ============================================================================
constexpr uint32_t WORLD_MAGIC           = 0x4E475244UL; // "NGRD"
constexpr uint16_t WORLD_FORMAT_VERSION  = 1;

constexpr uint8_t  WORLD_GRID_DIM        = 3;
constexpr uint8_t  WORLD_SECTORS         = 9;
constexpr uint8_t  SECTOR_W              = 20;
constexpr uint8_t  SECTOR_H              = 13;
constexpr uint16_t SECTOR_TILES          = SECTOR_W * SECTOR_H; // 260

constexpr uint8_t  MAX_CREATURES         = 144;
constexpr uint8_t  MAX_FAUNA             = 36;
constexpr uint8_t  MAX_TRIBES            = 9;
constexpr uint8_t  MAX_CULTS             = 12;
constexpr uint8_t  MAX_CHRONICLES        = 48;
constexpr uint8_t  MAX_GHOSTS            = 4;
constexpr uint8_t  NUM_ALCHEMY_FORMULAS  = 16;
constexpr uint8_t  NUM_SIGNALS           = 6;
constexpr uint8_t  NUM_BRIDGES           = 12;
constexpr uint8_t  APOPHENIA_BUF_LEN     = 12;

// ============================================================================
// Enumerations
// ============================================================================
enum BiomeType : uint8_t {
    BIOME_MEADOW  = 0,  // Center Start: Organic
    BIOME_CIRCUIT = 1,  // Ancient Silicon & Scrap
    BIOME_CRYSTAL = 2,  // Resonant Quartz & Stone
    BIOME_ARID    = 3,  // Scarce Mineral & Ash
    BIOME_FUNGAL  = 4,  // Bioluminescent Spores (LDR dark-thriving)
    BIOME_COUNT   = 5
};

enum TerrainType : uint8_t {
    TERRAIN_SOIL        = 0,
    TERRAIN_GRASS       = 1,
    TERRAIN_WATER       = 2,
    TERRAIN_STONE       = 3,
    TERRAIN_SAND        = 4,
    TERRAIN_MYCELIUM    = 5,
    TERRAIN_CIRCUIT_PAD = 6,
    TERRAIN_PATH        = 7,  // Autotiled paved path
    TERRAIN_WALL        = 8,  // Autotiled quarantine wall
    TERRAIN_BRIDGE_LOCK = 9,  // Locked border barrier
    TERRAIN_BRIDGE_OPEN = 10, // Unlocked sector bridge
    TERRAIN_SCAR        = 11, // Autotiled mutated touch-scar soil
    TERRAIN_BLIGHT      = 12, // Failed alchemy soil blight
    TERRAIN_ANOMALY     = 13, // Hyperstition reality-bleed iridescent tile
    TERRAIN_RUIN_FLOOR  = 14, // Autotiled ruined foundation
    TERRAIN_VOID        = 15  // Null tile
};

enum ResourceType : uint8_t {
    RES_NONE    = 0,
    RES_ORGANIC = 1, // Berries, Timber, Spores
    RES_CRYSTAL = 2, // Resonant Quartz & Stone
    RES_CIRCUIT = 3  // Ancient Silicon, Scrap, Ash/Mineral
};

enum BuildingId : uint8_t {
    BLDG_NONE            = 0,
    // Organic Line
    BLDG_SPORE_NEST      = 1,
    BLDG_VERT_PLANTER    = 2, // 16x24 tall
    BLDG_SYMBIONT_PEN    = 3,
    BLDG_COMMUNAL_BASIN  = 4,
    // Crystal Line
    BLDG_MEMORY_CAIRN    = 5,
    BLDG_RESONANCE_SPIRE = 6, // 16x24 tall
    BLDG_QUORUM_PLAZA    = 7,
    // Circuit Line
    BLDG_ALCHEMY_BENCH   = 8,
    BLDG_LOGIC_TOTEM     = 9,
    BLDG_DATA_OBELISK    = 10, // 16x24 tall
    BLDG_EDGE_OBSERVATORY= 11, // Built strictly along screen edge
    // Necro-Architecture (Hybrid Archaeo-Tech)
    BLDG_BIO_ANTENNA     = 12, // Organic + Circuit ruins (16x24 tall)
    BLDG_CRYSTAL_ARCHIVE = 13, // Crystal + Circuit ruins (16x24 tall)
    BLDG_ALCHEMY_CRUCIBLE= 14, // Fungal + Crystal ruins
    // Living Monuments & Mosaics
    BLDG_MEMORIAL_STATUE = 15, // 16x24 tall
    BLDG_MOSAIC_TILE     = 16,
    BLDG_COUNT           = 17
};

enum BuildingState : uint8_t {
    BSTATE_NORMAL    = 0,
    BSTATE_DAMAGED   = 1,
    BSTATE_RUIN      = 2, // Cracked, mossy ruins enabling Necro-Tech discovery
    BSTATE_EMPOWERED = 3  // Enhanced by Alchemy or Ley-Line
};

enum CreatureRole : uint8_t {
    ROLE_FORAGER    = 0,
    ROLE_BUILDER    = 1,
    ROLE_TINKERER   = 2,
    ROLE_SENTINEL   = 3,
    ROLE_MYSTIC     = 4,
    ROLE_ENVOY      = 5,
    ROLE_TRADER     = 6,
    ROLE_INFILTRATOR= 7,
    ROLE_ALPHA      = 8,
    ROLE_ELDER      = 9
};

enum CreatureState : uint8_t {
    CSTATE_IDLE       = 0,
    CSTATE_MOVE       = 1,
    CSTATE_FORAGE     = 2,
    CSTATE_BUILD      = 3,
    CSTATE_EXPERIMENT = 4,
    CSTATE_RITUAL     = 5,
    CSTATE_VOTE_YES   = 6,
    CSTATE_VOTE_NO    = 7,
    CSTATE_SMUGGLE    = 8,
    CSTATE_MIMIC      = 9,
    CSTATE_VIGIL      = 10,
    CSTATE_STASIS     = 11,
    CSTATE_FLEE       = 12,
    CSTATE_FIGHT      = 13,
    CSTATE_TRIBUTE    = 14,
    CSTATE_GHOST_HUNT = 15,
    CSTATE_SLEEP      = 16, // Resting inside a shelter/hut at night
    CSTATE_RAID       = 17, // Marching warband conquering enemy territory
    CSTATE_PLAGUE     = 18  // Infected by blight/plague contagion
};

enum SubSpecies : uint8_t {
    SUB_MEADOW  = 0, // Round bouncy silhouette
    SUB_ARID    = 1, // Faceted armored shell
    SUB_FUNGAL  = 2, // Elongated translucent silhouette
    SUB_CIRCUIT = 3, // Geometric core
    SUB_CRYSTAL = 4  // Prismatic faceted variant
};

enum FaunaSpecies : uint8_t {
    FAUNA_SPORE_MITE     = 0, // Meadow
    FAUNA_STATIC_WISP    = 1, // Circuit
    FAUNA_CRYSTAL_BEETLE = 2, // Crystal
    FAUNA_SAND_SCAVENGER = 3, // Arid
    FAUNA_SHADOW_SLUG    = 4  // Fungal
};

enum FaunaStance : uint8_t {
    STANCE_DOMESTICATE = 0,
    STANCE_HUNT        = 1,
    STANCE_REVERE      = 2
};

enum GovernanceType : uint8_t {
    GOV_MYCELIAL_CONSENSUS  = 0,
    GOV_PULSE_HEGEMONY      = 1,
    GOV_ALGORITHMIC_QUORUM  = 2,
    GOV_CASTE_LATTICE       = 3,
    GOV_TRIBUTARY_HEGEMONY  = 4,
    GOV_NOMADIC_PACKS       = 5
};

enum UrbanStyle : uint8_t {
    URBAN_ORGANIC_SPIRAL  = 0,
    URBAN_ORTHOGONAL_GRID = 1,
    URBAN_RING_FORTRESS   = 2,
    URBAN_HERMIT_NODES    = 3
};

enum FashionMeme : uint8_t {
    FASHION_NONE        = 0,
    FASHION_FUNGAL_CAP  = 1,
    FASHION_QUARTZ_CHIP = 2,
    FASHION_DOUBLE_HOP  = 3,
    FASHION_BORDER_DOTS = 4,
    FASHION_ANTENNA_FIN = 5,
    FASHION_CREST_PLUME = 6,
    FASHION_HALO_MOTE   = 7
};

enum ObserverArchetype : uint8_t {
    OBS_CARETAKER  = 0,
    OBS_ABSENT_SKY = 1,
    OBS_ERASER     = 2,
    OBS_ARCHITECT  = 3
};

// Pillar 6: 6-Axis Emergent Cyber-Occultism
enum ApopheniaTrigger : uint8_t {
    TRIG_NONE            = 0,
    TRIG_LDR_SHIFT       = 1,
    TRIG_GEO_FORMATION   = 2,
    TRIG_COORD_PARITY    = 3,
    TRIG_RUIN_PROXIMITY  = 4,
    TRIG_BEZEL_PROXIMITY = 5,
    TRIG_PRIME_POP       = 6,
    TRIG_TOUCH_SCAR      = 7,
    TRIG_UPLINK_ACTIVE   = 8,
    TRIG_NVS_REWIND      = 9,
    TRIG_CYCLE_MODULO    = 10
};

enum CosmologyType : uint8_t {
    COSMO_ORTHOGONAL_LATTICE   = 0,
    COSMO_PHOTONIC_BREATH      = 1,
    COSMO_HOLLOW_BEZEL         = 2,
    COSMO_ENTROPIC_ALCHEMY     = 3,
    COSMO_RECURSIVE_PLAYBACK   = 4,
    COSMO_SYMPATHETIC_RESONANCE= 5,
    COSMO_NECRO_SUBSTRATE      = 6,
    COSMO_NULL_MYSTICISM       = 7,
    COSMO_WOUND_GNOSTICISM     = 8,
    COSMO_CHROMATIC_ESCHATOLOGY= 9,
    COSMO_SWARM_MANIFOLD       = 10,
    COSMO_ETHEREAL_UPLINK      = 11
};

enum RitualType : uint8_t {
    RIT_TRIADIC_CIRCUIT   = 0,
    RIT_COUNTER_ORBIT     = 1,
    RIT_BEZEL_VIGIL       = 2,
    RIT_SIGIL_PROCESSION  = 3,
    RIT_SYNC_STASIS       = 4,
    RIT_BINARY_OSC        = 5,
    RIT_ENTROPIC_OFFERING = 6,
    RIT_ECLIPSE_NOCTURNE  = 7,
    RIT_RUIN_ENCIRCLEMENT = 8,
    RIT_VECTOR_CONVERGE   = 9
};

enum TabooType : uint8_t {
    TABOO_DIAGONAL_BAN     = 0,
    TABOO_TOUCH_QUARANTINE = 1,
    TABOO_ANTI_ACCUMULATE  = 2,
    TABOO_SOLAR_FAST       = 3,
    TABOO_KINETIC_VOW      = 4,
    TABOO_RUIN_INVIOLABLE  = 5,
    TABOO_VESSEL_REJECT    = 6,
    TABOO_XENOPHOBIA       = 7,
    TABOO_BORDER_SILENCE   = 8,
    TABOO_GEMATRIA_BUILD   = 9
};

enum GematriaRule : uint8_t {
    GEM_SUM_MOD   = 0, // (x + y) % M == K
    GEM_PROD_MOD  = 1, // (x * y) % M == K
    GEM_PRIME_XY  = 2, // x or y prime & (x + y) prime
    GEM_PARITY    = 3  // (x ^ y) & 1 == (K & 1)
};

enum OccultPractice : uint8_t {
    PRAC_LEY_TRIANGULATION = 0,
    PRAC_TERRAIN_ETCHING   = 1,
    PRAC_RGB_SEMAPHORE     = 2,
    PRAC_HUD_HARVEST       = 3,
    PRAC_TELEPATHY_SPIRE   = 4,
    PRAC_NECRO_RESURRECT   = 5,
    PRAC_UPLINK_CHANNEL    = 6,
    PRAC_DIMENSIONAL_ANCHOR= 7
};

enum EschatologyType : uint8_t {
    ESCH_BREACH_GLASS      = 0,
    ESCH_GREAT_ETCHING     = 1,
    ESCH_ABSOLUTE_SYNCHRONY= 2,
    ESCH_QUIET_ZERO        = 3,
    ESCH_PAN_CONVERSION    = 4,
    ESCH_UPLOAD_RIVER      = 5,
    ESCH_ETERNAL_RUIN      = 6,
    ESCH_BREAK_LOOP        = 7
};

enum WeatherType : uint8_t {
    WEATHER_CLEAR   = 0,
    WEATHER_BLOOM   = 1,
    WEATHER_DROUGHT = 2,
    WEATHER_SURGE   = 3,
    WEATHER_ECLIPSE = 4
};

enum ChronicleCategory : uint8_t {
    CHRON_GENERAL  = 0,
    CHRON_SCIENCE  = 1,
    CHRON_POLITICS = 2,
    CHRON_TRADE    = 3,
    CHRON_BIOLOGY  = 4,
    CHRON_OCCULT   = 5,
    CHRON_META     = 6
};

enum ChronicleEventCode : uint16_t {
    EV_WORLD_GENESIS       = 1,
    EV_ALCHEMY_DISCOVERED  = 2,
    EV_ALCHEMY_BLIGHT      = 3,
    EV_ALCHEMY_LOST        = 4,
    EV_NECRO_UNLOCKED      = 5,
    EV_GOV_SHIFT           = 6,
    EV_ALPHA_SUCCESSION    = 7,
    EV_QUORUM_VOTE         = 8,
    EV_CARAVAN_ROUTE       = 9,
    EV_BORDER_SMUGGLE      = 10,
    EV_MIMIC_DETECTED      = 11,
    EV_TRIBUTE_VASSAL      = 12,
    EV_VASSAL_REBEL        = 13,
    EV_EXILE_COLONY        = 14,
    EV_SPECIATION_DRIFT    = 15,
    EV_FAUNA_STANCE        = 16,
    EV_CULT_FOUNDED        = 17,
    EV_CULT_SCHISM         = 18,
    EV_CULT_SYNCRETISM     = 19,
    EV_CULT_REVIVED        = 20,
    EV_LEY_LINE_MANIFEST   = 21,
    EV_REALITY_BLEED       = 22,
    EV_MONUMENT_ERECTED    = 23,
    EV_FASHION_VIRAL       = 24,
    EV_OBSERVER_RUMOR      = 25,
    EV_SIGNAL_BOUND        = 26,
    EV_ECLIPSE_RITUAL      = 27,
    EV_DEJA_VU_ANOMALY     = 28,
    EV_BRIDGE_BREACH       = 29,
    EV_TRIBE_COLLAPSE      = 30,
    EV_UPLINK_PETITION     = 31,
    EV_ESCHATOLOGY_REACHED = 32
};

enum PetitionCode : uint8_t {
    PET_NONE          = 0,
    PET_UNLOCK_BRIDGE = 1,
    PET_LOCK_BRIDGE   = 2,
    PET_NEED_RESOURCE = 3,
    PET_NO_REWIND     = 4,
    PET_DARKEN_ROOM   = 5,
    PET_KEEP_UPLINK   = 6,
    PET_STOP_TOUCHING = 7,
    PET_OFFER_SIGIL   = 8
};

enum DockTool : uint8_t {
    TOOL_EYE   = 0, // Inspect & Quick Entity Controls
    TOOL_DROP  = 1, // Bless / Care / Drop / Heal / Spawn Settler
    TOOL_SMITE = 2, // Smite / Kill Modes (Lightning, Plague, Meteor, Void Erase, War)
    TOOL_EDIT  = 3, // Build/Clear Walls, Toggle Bridges, Broadcast Signal
    TOOL_MAP   = 4, // Zoom Cycle (1x -> 2x Close-Up -> 3x3 World Map)
    TOOL_SYS   = 5  // Uplink Wi-Fi, Speed, Save, Calibrate, Display, Sleep
};

// Keep TOOL_SIG alias for backward compatibility where referenced
constexpr DockTool TOOL_SIG = TOOL_SMITE;

enum SmiteMode : uint8_t {
    SMITE_LIGHTNING     = 0, // Instant bolt + touch-scar crater
    SMITE_PLAGUE        = 1, // Contagious blight infection
    SMITE_METEOR        = 2, // 3x3 blast turning buildings into ruins
    SMITE_ERASE         = 3, // Simulation-theory silent entity/tile deletion
    SMITE_PROVOKE_WAR   = 4, // Ignite border war between active sector & neighbor
    SMITE_HEAL_BLESS    = 5, // Heal, cure plague, restore energy & morale
    SMITE_SPAWN_SETTLER = 6, // Spawn a new citizen of sector's tribe
    SMITE_FORCE_PEACE   = 7  // Broker truce & open diplomacy
};

enum VisualFxKind : uint8_t {
    VFX_NONE      = 0,
    VFX_LIGHTNING = 1,
    VFX_PLAGUE    = 2,
    VFX_METEOR    = 3,
    VFX_ERASE     = 4,
    VFX_BLESS     = 5,
    VFX_CLASH     = 6,
    VFX_DEATH     = 7,
    VFX_CONQUER   = 8
};

enum CreatureFlagBits : uint8_t {
    CFLAG_ENVOY        = 1 << 0,
    CFLAG_ALPHA        = 1 << 1,
    CFLAG_MIMIC        = 1 << 2,
    CFLAG_MUTATED      = 1 << 3,
    CFLAG_FACING_LEFT  = 1 << 4,
    CFLAG_DOUBLE_HOP   = 1 << 5,
    CFLAG_BLINKING     = 1 << 6,
    CFLAG_DEJA_VU      = 1 << 7
};

enum NecroTechBits : uint8_t {
    NECRO_BIO_ANTENNA     = 1 << 0,
    NECRO_CRYSTAL_ARCHIVE = 1 << 1,
    NECRO_ALCHEMY_CRUCIBLE= 1 << 2
};

// ============================================================================
// Fixed-Size Core Simulation Structures (Strict Memory Budget < 20 KB)
// ============================================================================

struct WorldHeader {
    uint32_t magic;
    uint16_t version;
    uint16_t flags;
    uint32_t world_seed;
    uint32_t total_cycles;
    uint64_t active_uptime_sec;   // Web-only Universe Chronometer (strictly hidden on CYD)
    uint32_t genesis_epoch_utc;   // 0 = OFFLINE EPOCH until one-shot NTP sync
    uint32_t power_cycles;
    uint16_t bridge_mask;         // 12 bits for 3x3 internal bridges
    uint8_t  time_scale;          // 0=Pause, 1=1x, 4=4x, 10=10x
    uint8_t  active_sector;       // 0..8 (center start = 4)
    uint8_t  global_era;          // 0..3
    uint8_t  ambient_light;       // 0..255 (0 = pitch dark, 255 = bright)
    uint8_t  eclipse_active;      // 1 if dark room / covered LDR
    uint8_t  uplink_active;       // 1 if Wi-Fi Uplink currently ON
    uint32_t last_save_cycle;
    uint8_t  day_phase;           // 0..255 (0..47 Dawn, 48..165 Day, 166..203 Dusk, 204..255 Night)
    uint8_t  reserved[19];
};
static_assert(sizeof(WorldHeader) == 64, "WorldHeader must be 64 bytes");

struct Tile {
    uint8_t terrain_res;  // [3:0]=terrain (0..15), [5:4]=res_type (0..3), [7:6]=res_amt (0..3)
    uint8_t bldg_meta;    // [5:0]=bldg_id (0..63), [7:6]=bldg_state (0..3)
    uint8_t touch_charge; // 0..255 Touch Scar accumulation
    uint8_t variant_owner;// [3:0]=variant (0..15), [7:4]=owner_tribe (0..8, 15=none)

    inline uint8_t terrain() const { return terrain_res & 0x0F; }
    inline void setTerrain(uint8_t t) { terrain_res = (terrain_res & 0xF0) | (t & 0x0F); }

    inline uint8_t resType() const { return (terrain_res >> 4) & 0x03; }
    inline void setResType(uint8_t r) { terrain_res = (terrain_res & 0xCF) | ((r & 0x03) << 4); }

    inline uint8_t resAmt() const { return (terrain_res >> 6) & 0x03; }
    inline void setResAmt(uint8_t a) { terrain_res = (terrain_res & 0x3F) | ((a & 0x03) << 6); }

    inline uint8_t bldgId() const { return bldg_meta & 0x3F; }
    inline void setBldgId(uint8_t b) { bldg_meta = (bldg_meta & 0xC0) | (b & 0x3F); }

    inline uint8_t bldgState() const { return (bldg_meta >> 6) & 0x03; }
    inline void setBldgState(uint8_t s) { bldg_meta = (bldg_meta & 0x3F) | ((s & 0x03) << 6); }

    inline uint8_t variant() const { return variant_owner & 0x0F; }
    inline void setVariant(uint8_t v) { variant_owner = (variant_owner & 0xF0) | (v & 0x0F); }

    inline uint8_t ownerTribe() const { return (variant_owner >> 4) & 0x0F; }
    inline void setOwnerTribe(uint8_t o) { variant_owner = (variant_owner & 0x0F) | ((o & 0x0F) << 4); }
};
static_assert(sizeof(Tile) == 4, "Tile must be 4 bytes");

struct Creature {
    uint16_t id;             // 0 = inactive slot
    uint8_t  sector;         // 0..8
    uint8_t  tribe_id;       // 0..8
    uint8_t  origin_tribe;   // 0..8 (differs for migrants/mimics)
    uint8_t  x;              // 0..19
    uint8_t  y;              // 0..12
    uint8_t  tx;             // target x
    uint8_t  ty;             // target y
    uint8_t  energy;         // 0..255
    uint16_t age;            // cycles lived
    uint8_t  role;           // CreatureRole
    uint8_t  state;          // CreatureState
    // Compact 6-gene genome: [0]=metabolism, [1]=speed, [2]=curiosity, [3]=light_affinity, [4]=resilience, [5]=mutation_bias
    uint8_t  genes[6];
    uint8_t  carry_type;     // 0=none, 1=org, 2=crys, 3=circ, 4=compound, 5=tribute
    uint8_t  carry_amt;      // amount or compound id
    uint8_t  fashion_meme;   // FashionMeme
    uint8_t  cult_id;        // 0xFF = none, 0..11
    uint8_t  cult_devotion;  // 0..255
    uint8_t  flags;          // CreatureFlagBits
    uint8_t  signal_timer;   // ticks remaining for bubble
    uint8_t  signal_id;      // 0..5 neutral signal or 0x80|cult_id
    uint8_t  subspecies;     // SubSpecies
    uint8_t  morale;         // 0..255
    uint8_t  anim_offset;    // visual phase / move cooldown
    uint8_t  action_timer;   // ticks remaining for ritual/experiment/vote
};
static_assert(sizeof(Creature) == 32, "Creature must be 32 bytes");

struct MicroFauna {
    uint8_t active;
    uint8_t sector;
    uint8_t species;        // FaunaSpecies
    uint8_t x;
    uint8_t y;
    uint8_t tx;
    uint8_t ty;
    uint8_t state;          // 0=Roam, 1=TamedInPen, 2=Flee, 3=Revered
    uint8_t tamed_tribe_id; // 0xFF = wild
    uint8_t energy;
    uint8_t anim_phase;
    uint8_t cooldown;
};
static_assert(sizeof(MicroFauna) == 12, "MicroFauna must be 12 bytes");

struct Tribe {
    uint8_t  active;
    uint8_t  id;
    uint8_t  home_sector;
    uint8_t  era;                  // 0..3
    uint8_t  governance;           // GovernanceType
    uint8_t  urban_style;          // UrbanStyle
    uint8_t  fashion_meme;         // FashionMeme
    uint8_t  fauna_stance;         // FaunaStance
    uint16_t alpha_id;             // Creature id of Pulse-Hegemony Alpha
    uint16_t alchemy_mask;         // 16 bits of known compounds
    uint16_t failed_alchemy_mask;  // Learned bad combinations
    uint16_t lost_alchemy_mask;    // Compounds lost when Elders & Archives died
    uint8_t  necro_mask;           // NecroTechBits
    uint8_t  primary_cult_id;      // 0xFF = none, 0..11
    int8_t   diplomacy[MAX_TRIBES];// -100 Hostile .. +100 Allied
    uint8_t  observer_trust;       // 0..100
    uint8_t  observer_fear;        // 0..100
    uint8_t  observer_dependency;  // 0..100
    uint8_t  awareness;            // 0..100
    uint8_t  observer_archetype;   // ObserverArchetype
    int8_t   signal_dialect[NUM_SIGNALS]; // -100..+100 learned meaning
    uint16_t stockpiles[3];        // [0]=Organic, [1]=Crystal, [2]=Circuit
    uint8_t  trade_partner;        // 0xFF = none
    uint8_t  overlord_tribe;       // 0xFF = independent
    uint8_t  quorum_topic;         // 0=none, 1=bridge, 2=war, 3=exile, 4=schism
    uint8_t  quorum_timer;         // 40-tick voting countdown
    uint8_t  quorum_yes;
    uint8_t  quorum_no;
    uint8_t  population;
    uint8_t  color_idx;            // Accent tint 0..8
    uint32_t name_seed;
    char     name[16];             // Null-terminated English tribe name
    uint8_t  petition_code;        // PetitionCode
    uint8_t  petition_arg;
    uint8_t  apophenia_head;       // 0..11 ring buffer write index
    uint8_t  apophenia_triggers[APOPHENIA_BUF_LEN];
    int8_t   apophenia_outcomes[APOPHENIA_BUF_LEN];
    uint8_t  last_signal_seen;     // 0xFF = none
    uint8_t  last_signal_age;
    uint8_t  rebellion_meter;
    uint8_t  morale_avg;
    uint8_t  touch_quarantine_timer;
    uint16_t births_total;
    uint16_t deaths_total;
    uint16_t monuments_built;
    uint8_t  ritual_sync_count;
    uint8_t  smuggle_count;
    uint8_t  schism_cooldown;
    uint8_t  reserved[31];
};
static_assert(sizeof(Tribe) == 144, "Tribe must be 144 bytes");

struct Cult {
    uint8_t  active;              // 0=empty, 1=active, 2=extinct (revivable)
    uint8_t  id;
    uint8_t  parent_id;           // 0xFF = root
    uint8_t  parent_b_id;         // 0xFF = none (set on Syncretic Fusion)
    uint32_t sigil_seed;
    uint32_t sigil_seed_b;        // Parent B seed for syncretic fusion rendering
    uint32_t founded_cycle;
    uint8_t  origin_sector;
    uint8_t  origin_tribe;
    uint8_t  origin_x;
    uint8_t  origin_y;
    uint8_t  cosmology;           // Axis A (0..11)
    uint8_t  ritual;              // Axis B (0..9)
    uint8_t  taboo;               // Axis C (0..9)
    uint8_t  gematria_mod;        // Axis D: M = 3..9
    uint8_t  gematria_rule;       // Axis D: GematriaRule (0..3)
    uint8_t  gematria_k;          // Axis D: K = 0..M-1
    uint8_t  practice;            // Axis E (0..7)
    uint8_t  eschatology;         // Axis F (0..7)
    uint8_t  origin_trigger;      // ApopheniaTrigger
    int8_t   origin_outcome;      // Coinciding outcome score
    int8_t   efficacy;            // -100..+100
    uint8_t  cohesion;            // 0..100
    uint8_t  belief_pressure;     // 0..100
    uint8_t  doubt;               // 0..100
    uint8_t  eschatology_progress;// 0..100
    uint8_t  adherent_count;
    uint8_t  mutation_flags;      // bit0=heretical_inv, bit1=syncretic, bit2=revived
    uint8_t  anchor_sector;
    uint8_t  anchor_x;
    uint8_t  anchor_y;
    uint16_t ritual_count;
    char     name[36];            // Procedural esoteric sect name
    uint8_t  reserved[34];
};
static_assert(sizeof(Cult) == 112, "Cult must be 112 bytes");

struct EtchedSigil {
    uint8_t  active;
    uint8_t  x;
    uint8_t  y;
    uint8_t  cult_id;
    uint32_t sigil_seed;
};
static_assert(sizeof(EtchedSigil) == 8, "EtchedSigil must be 8 bytes");

struct LeyLine {
    uint8_t active;
    uint8_t x1;
    uint8_t y1;
    uint8_t x2;
    uint8_t y2;
    uint8_t cult_id;
};
static_assert(sizeof(LeyLine) == 6, "LeyLine must be 6 bytes");

struct Monument {
    uint8_t  active;
    uint8_t  x;
    uint8_t  y;
    uint8_t  type;          // 0=Mosaic, 1=FounderStatue, 2=EnvoyStatue, 3=AlchemistStatue
    uint8_t  tribe_id;
    uint8_t  subspecies;
    uint16_t memorial_seed;
};
static_assert(sizeof(Monument) == 8, "Monument must be 8 bytes");

struct CaravanMarker {
    uint8_t active;
    uint8_t x;
    uint8_t y;
    uint8_t kind;           // 0=Barter, 1=Tribute, 2=Smuggle
};
static_assert(sizeof(CaravanMarker) == 4, "CaravanMarker must be 4 bytes");

struct SectorOverlay {
    EtchedSigil   etched[4];    // 32 B
    LeyLine       ley_lines[4]; // 24 B
    Monument      monuments[4]; // 32 B
    CaravanMarker caravans[2];  //  8 B
};
static_assert(sizeof(SectorOverlay) == 96, "SectorOverlay must be 96 bytes");

struct ChronicleEvent {
    uint32_t cycle;
    uint8_t  sector;
    uint8_t  category;      // ChronicleCategory
    uint16_t event_code;    // ChronicleEventCode
    uint16_t arg1;
    uint16_t arg2;
    uint16_t arg3;
    uint16_t arg4;
};
static_assert(sizeof(ChronicleEvent) == 16, "ChronicleEvent must be 16 bytes");

struct WorldState {
    WorldHeader    header;
    Tile           tiles[WORLD_SECTORS][SECTOR_TILES];
    Creature       creatures[MAX_CREATURES];
    MicroFauna     fauna[MAX_FAUNA];
    Tribe          tribes[MAX_TRIBES];
    Cult           cults[MAX_CULTS];
    SectorOverlay  overlays[WORLD_SECTORS];
    ChronicleEvent chronicles[MAX_CHRONICLES];
    uint8_t        chronicle_head;
    uint8_t        chronicle_count;
    uint8_t        sector_biomes[WORLD_SECTORS];
    uint8_t        sector_weather[WORLD_SECTORS];
    uint8_t        weather_timer[WORLD_SECTORS];
    uint8_t        alchemy_recipe_map[NUM_ALCHEMY_FORMULAS]; // Shuffled per world_seed
    uint8_t        hud_erosion_timer;
    uint8_t        hud_erosion_mode;
    uint8_t        active_signal_sector;
    uint8_t        active_signal_id;
    uint8_t        active_signal_x;
    uint8_t        active_signal_y;
    uint8_t        active_signal_timer;
    uint8_t        reserved[12];
};
static_assert(sizeof(WorldState) <= 20000, "WorldState exceeds 20 KB static RAM budget");

// ============================================================================
// Hidden NVS Meta-Memory & Hardware Config (Strictly Isolated from Save Files)
// ============================================================================
struct GhostCoord {
    uint8_t  active;
    uint8_t  sector;
    uint8_t  x;
    uint8_t  y;
    uint8_t  bldg_id;
    uint8_t  tribe_id;
    uint16_t lost_cycle;
};

struct NvsMetaState {
    uint32_t   timeline_rewinds;
    uint32_t   total_extinctions;
    GhostCoord ghost_coords[MAX_GHOSTS];
    uint64_t   true_device_epoch_sec;
    int16_t    global_observer_reputation;
    uint8_t    dim_anchor_active;
    uint8_t    dim_anchor_sector;
    uint8_t    dim_anchor_x;
    uint8_t    dim_anchor_y;
};

struct TouchCalData {
    uint16_t x_min;
    uint16_t x_max;
    uint16_t y_min;
    uint16_t y_max;
    uint8_t  swap_xy;
    uint8_t  valid;
};

struct DeviceConfig {
    char     wifi_ssid[33];
    char     wifi_pass[65];
    uint16_t idle_timeout_sec;
    uint8_t  brightness;        // 16..255
    uint8_t  invert_colors;     // runtime override (0=normal, 1=invert)
    uint8_t  display_profile;   // 0=AUTO, 1=ST7789, 2=ST7789_INV, 3=ILI9341, 4=ILI9341_2
};

struct AbsenceSummary {
    bool     pending;
    uint32_t real_seconds_away;
    uint32_t cycles_passed;
    uint8_t  new_discoveries;
    uint8_t  new_cults;
    uint8_t  wars_or_crises;
    char     headline[48];
};

struct UplinkStatus {
    bool     enabled;
    bool     sta_connected;
    bool     ap_active;
    bool     ntp_synced;
    bool     sd_present;
    uint8_t  ws_clients;
    char     ip_str[20];
    char     ssid_str[33];
};

struct CustomPaletteOverride {
    bool     active[BIOME_COUNT];
    uint16_t colors[BIOME_COUNT][16]; // RGB565
};

// ============================================================================
// Inline 3x3 Bridge & Coordinate Helpers
// ============================================================================
// Horizontal bridges (0..5): (0-1),(1-2),(3-4),(4-5),(6-7),(7-8)
// Vertical bridges (6..11):  (0-3),(1-4),(2-5),(3-6),(4-7),(5-8)
inline void bridgeEndpoints(uint8_t idx, uint8_t& a, uint8_t& b) {
    static constexpr uint8_t kA[NUM_BRIDGES] = {0,1, 3,4, 6,7,  0,1,2, 3,4,5};
    static constexpr uint8_t kB[NUM_BRIDGES] = {1,2, 4,5, 7,8,  3,4,5, 6,7,8};
    if (idx < NUM_BRIDGES) { a = kA[idx]; b = kB[idx]; }
    else { a = 0; b = 0; }
}

inline int8_t bridgeIndexBetween(uint8_t sA, uint8_t sB) {
    if (sA > sB) { uint8_t t = sA; sA = sB; sB = t; }
    for (uint8_t i = 0; i < NUM_BRIDGES; ++i) {
        uint8_t a, b;
        bridgeEndpoints(i, a, b);
        if (a == sA && b == sB) return static_cast<int8_t>(i);
    }
    return -1;
}

inline bool isBridgeOpen(uint16_t mask, uint8_t sA, uint8_t sB) {
    int8_t idx = bridgeIndexBetween(sA, sB);
    return (idx >= 0) && ((mask & (1U << idx)) != 0);
}

inline uint16_t tileIndex(uint8_t x, uint8_t y) {
    return static_cast<uint16_t>(y) * SECTOR_W + x;
}

inline bool isEdgeTile(uint8_t x, uint8_t y) {
    return (x == 0 || x == SECTOR_W - 1 || y == 0 || y == SECTOR_H - 1);
}
