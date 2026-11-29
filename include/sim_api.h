#pragma once
// NULLGARDEN - Thread-Safe Simulation Command API & Inter-Module Contract
// Core 1 (Touch UI) and Core 0 (Wi-Fi Uplink) mutate world state strictly
// via SimCommand messages dispatched on Core 0 under g_world_mutex.

#include <stdint.h>
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include "world_types.h"
#include "board_config.h"

// ============================================================================
// Thread-Safe SimCommand Queue Protocol
// ============================================================================
enum SimCmdType : uint8_t {
    CMD_NONE = 0,
    CMD_SELECT_SECTOR,        // arg0 = sector (0..8)
    CMD_TOUCH_TILE,           // sector, x, y (increments touch_charge & reacts)
    CMD_DROP_RESOURCE,        // sector, x, y, arg0 = ResourceType (1..3)
    CMD_EMIT_SIGNAL,          // sector, x, y, arg0 = signal_id (0..5) or 0x80|cult_id
    CMD_TOGGLE_WALL,          // sector, x, y
    CMD_TOGGLE_BRIDGE,        // arg0 = bridge_idx (0..11)
    CMD_SET_ENVOY,            // arg16 = creature_id
    CMD_RELOCATE_CREATURE,    // arg16 = creature_id, sector = dest_sector, x, y
    CMD_SPAWN_FAUNA,          // sector, x, y, arg0 = FaunaSpecies
    CMD_TRIGGER_WEATHER,      // sector, arg0 = WeatherType
    CMD_SET_TIME_SCALE,       // arg0 = 0, 1, 4, 10
    CMD_TOGGLE_UPLINK,        // arg0 = 0(off), 1(on), 2(toggle)
    CMD_FORCE_SLEEP,          // arg0 = 0(wake), 1(sleep), 2(toggle)
    CMD_QUICK_SAVE,           // arg0 = slot (0=auto, 1..3=quick)
    CMD_QUICK_LOAD,           // arg0 = slot (0..3)
    CMD_NAMED_SAVE,           // text = slot name
    CMD_NAMED_LOAD,           // text = slot name
    CMD_NAMED_DELETE,         // text = slot name
    CMD_SOFT_RESET,           // preserves NVS meta-memory
    CMD_HARD_WIPE,            // clears world + saves + NVS meta-memory
    CMD_START_CALIBRATION,    // Core 1 interactive 4-corner touch cal
    CMD_APPLY_CONFIG,         // reloads config / Wi-Fi STA settings
    CMD_SMITE,                // sector, x, y, arg0 = SmiteMode, arg16 = optional creature_id
    CMD_SET_DIPLOMACY         // arg0 = tribeA, arg1 = tribeB, x = 1(declare war) / 0(force peace)
};

struct SimCommand {
    SimCmdType type;
    uint8_t    sector;
    uint8_t    x;
    uint8_t    y;
    uint8_t    arg0;
    uint8_t    arg1;
    uint16_t   arg16;
    char       text[24];
};

// ============================================================================
// Shared Global Singletons (defined in src/main.cpp)
// ============================================================================
extern WorldState            g_world;
extern NvsMetaState          g_meta;
extern DeviceConfig          g_config;
extern TouchCalData          g_touch_cal;
extern AbsenceSummary        g_absence;
extern UplinkStatus          g_uplink;
extern CustomPaletteOverride g_custom_palettes;

extern SemaphoreHandle_t     g_world_mutex;
extern QueueHandle_t         g_sim_cmd_queue;

// Thread-safe helper to enqueue a command from either core
bool simEnqueueCommand(const SimCommand& cmd, TickType_t wait_ticks = 0);

// ============================================================================
// Agent 1: Hardware I/O & Power Management (src/io/hardware_io.cpp)
// ============================================================================
struct TouchPoint {
    bool    pressed;
    int16_t x;
    int16_t y;
    uint16_t raw_x;
    uint16_t raw_y;
};

void     hwInit();
void     hwSetBacklight(uint8_t level);      // 0..255
uint8_t  hwGetBacklight();
void     hwSetScreenSleep(bool sleep_now);
bool     hwIsScreenSleeping();
void     hwRegisterActivity();               // resets idle sleep timer
uint32_t hwGetIdleSeconds();

void     hwUpdateLDR();                      // updates moving average + g_world.header.ambient_light / eclipse
uint8_t  hwGetAmbientLight();                // 0..255 (0=dark, 255=bright)
bool     hwIsDarkRoom();

void     hwSetRgbLed(uint8_t r, uint8_t g, uint8_t b); // handles Active-LOW inversion
void     hwUpdateRgbSemaphore(const WorldState& w, bool screen_sleeping, uint32_t now_ms);

bool     hwReadRawTouch(uint16_t& raw_x, uint16_t& raw_y);
TouchPoint hwPollTouch();                    // calibrated + debounced 320x240 coords
void     hwRunTouchCalibration(NullGardenLGFX& tft); // 4-corner interactive routine + NVS save

// ============================================================================
// Agent 2: Procedural Sigil Engine & Strip DMA Renderer
// ============================================================================
// BIT-IDENTICAL CONTRACT (src/gfx/sigil_gen.cpp AND data/index.html JS):
// - Pure uint32_t bitwise operations, no floating point.
// - out_bitmap[11]: 9x9 bitmap packed as 9 rows in indices 0..8 (bits 0..8 = cols 0..8,
//   note uint8_t holds cols 0..7? WAIT -> use uint16_t or pack 9x9 into 11 bytes!).
//   EXACT PACKING in out_bitmap[11] (88 bits >= 81 pixels):
//   Pixel (x, y) for x in 0..8, y in 0..8 has bit index b = y * 9 + x (0..80):
//   byte_idx = b >> 3 (0..10), bit_idx = b & 7.
//   Total 81 bits fit cleanly in out_bitmap[0..10] (11 bytes, 7 spare bits in out_bitmap[10] bits 1..7)!
//   Helper inline functions sigilGetPixel / sigilSetPixel below guarantee zero ambiguity!
//
// EXACT ALGORITHM (must be mirrored bit-for-bit in data/index.html JS):
//   1. sym_class   = seed & 0x03;        // 0=VertMirror, 1=4WayRadial, 2=180RotChiral, 3=AsymBroken
//   2. anchor_frame= (seed >> 2) & 0x07; // 0=None,1=Diamond,2=Ring,3=VSpine,4=HHorizon,5=Brackets,6=InvTri,7=CrossAxis
//   3. path_bits   = (seed >> 5) & 0xFFFF;
//   4. diacritics  = (seed >> 21) & 0x1F;
//   5. mod_hint    = ((seed >> 26) % 7) + 3; // 3..9 orbital hint
//   6. Helper plotSym(x, y): plots (x,y) plus symmetry mirrors on 9x9 grid:
//      sym 0: (x,y), (8-x,y)
//      sym 1: (x,y), (8-x,y), (x,8-y), (8-x,8-y), (y,x), (8-y,x), (y,8-x), (8-y,8-x)
//      sym 2: (x,y), (8-x,8-y)
//      sym 3: (x,y) only (plus deterministic broken-circuit tick at (x^1, y) if (x+y)&2)
//   7. Draw Anchor Frame (before paths):
//      0: none
//      1: Hollow Diamond (|x-4| + |y-4| == 4)
//      2: Outer Ring (box x in 1..7, y in 1..7 perimeter without corners)
//      3: Vertical Spine (x==4, y=0..8)
//      4: Horizontal Horizon (y==4, x=0..8)
//      5: Corner Brackets ((0,0),(1,0),(0,1) mirrored 4 ways)
//      6: Inverted Triangle (y==1 x=1..7, diagonals to (4,7))
//      7: Crossed Axis (x==4 y=1..7 and y==4 x=1..7)
//   8. Kamea Path Tracing:
//      Extract N = 4 + ((path_bits >> 14) & 0x03) vertices (4..6 vertices? clamp to 4..6: 4 + (val % 3)):
//      State s = (seed ^ 0x9E3779B9U) | 1U;
//      For each vertex i = 0..N-1:
//        s ^= (s << 13); s ^= (s >> 17); s ^= (s << 5);
//        px = (sym_class == 1) ? (s % 5) : ((sym_class == 0) ? (s % 5) : (s % 9));
//        py = ((s >> 4) % 9);
//        if (sym_class == 1 && py > 4) py = 8 - py;
//      Connect v[i] -> v[i+1] using standard integer Bresenham calling plotSym(x,y).
//   9. Diacritics (from diacritics 5 bits, OR from (seed_b >> 21) & 0x1F when seed_b != 0):
//      bit 0: hollow center eye (clear (4,4), set (3,4),(5,4),(4,3),(4,5))
//      bit 1: terminal hooks at (1,1),(7,1) or (1,7),(7,7)
//      bit 2: orbital dots (count = mod_hint%4 + 2 placed around perimeter)
//      bit 3: crown dots at (3,0),(5,0)
//      bit 4: base plinth at (2,8),(4,8),(6,8)
//  10. Syncretic Fusion (if seed_b != 0):
//      OR core paths of seed with diacritics & anchor accents of seed_b before density clamp.
//  11. Heretical Inversion (if invert_heresy):
//      Flip Y (row y <-> row 8-y), clear center (4,4), draw diagonal slash (i,i) for i=1..7.
//  12. Legibility Constraint (strict 25%..55% fill -> 21..44 pixels out of 81):
//      Let count = popcount(81 pixels).
//      While count < 21: deterministically add symmetric pixel from xorshift(s).
//      While count > 44: deterministically clear non-essential pixel (preferring even/outer coords) via xorshift(s).
inline bool sigilGetPixel(const uint8_t bitmap[11], uint8_t x, uint8_t y) {
    if (x >= 9 || y >= 9) return false;
    uint8_t idx = static_cast<uint8_t>(y * 9 + x);
    return (bitmap[idx >> 3] & (1U << (idx & 7))) != 0;
}

inline void sigilSetPixel(uint8_t bitmap[11], uint8_t x, uint8_t y, bool on) {
    if (x >= 9 || y >= 9) return;
    uint8_t idx = static_cast<uint8_t>(y * 9 + x);
    if (on) bitmap[idx >> 3] |= static_cast<uint8_t>(1U << (idx & 7));
    else    bitmap[idx >> 3] &= static_cast<uint8_t>(~(1U << (idx & 7)));
}

void generateSigil(uint32_t seed, uint8_t out_bitmap[11],
                   bool invert_heresy = false, uint32_t seed_b = 0);

// Scaled 15x15 ground-etched terrain diagram (15 rows of uint16_t bitmasks, bits 0..14)
void generateGroundSigil15x15(uint32_t seed, uint16_t out_rows[15],
                              bool invert_heresy = false, uint32_t seed_b = 0);

// Renderer & On-Device UI (src/gfx/renderer.cpp)
void gfxInit(NullGardenLGFX& tft);
void gfxRenderFrame(NullGardenLGFX& tft);
void gfxHandleTouch(const TouchPoint& pt);
void gfxShowToast(const char* msg, uint16_t duration_ms = 2200);
void gfxSpawnVisualFx(uint8_t sector, uint8_t x, uint8_t y, VisualFxKind kind);
void gfxTriggerCalibrationRequest();
bool gfxConsumeCalibrationRequest();
DockTool gfxGetSelectedTool();

// ============================================================================
// Agent 3: Ecology, World Core, Politics & Economy
// ============================================================================
// src/sim/world_core.cpp
void simInitNewWorld(uint32_t seed, bool preserve_meta = true);
void simTickWorld();                         // Fixed-timestep tick across all 9 sectors
void simProcessCommand(const SimCommand& cmd);
void simLogChronicle(uint8_t sector, ChronicleCategory cat, ChronicleEventCode code,
                     uint16_t arg1 = 0, uint16_t arg2 = 0, uint16_t arg3 = 0, uint16_t arg4 = 0);
void simFormatChronicleLine(const ChronicleEvent& ev, char* out_buf, size_t out_len);
uint32_t simRngNext();                       // Deterministic xorshift32
uint32_t simRngRange(uint32_t max_exclusive);
int16_t  simFindFreeCreatureSlot();
void     simTryTriggerBridgeBreach(uint8_t tribe_id, uint8_t sector_from);

// src/sim/politics_economy.cpp
void simTickPoliticsAndEconomy();
void simHandleTribeCollapse(uint8_t tribe_id);
void simSpreadDiplomacyAndTrade(uint8_t tribe_a, uint8_t tribe_b);

// ============================================================================
// Agent 4: Science, Culture, Cyber-Occultism & Observer Meta Layer
// ============================================================================
// src/sim/science_culture.cpp
void simInitAlchemyTable(uint32_t seed);
void simTickScienceAndCulture();
const char* simGetAlchemyName(uint8_t formula_idx);
const char* simGetGovernanceName(uint8_t gov);
const char* simGetBiomeName(uint8_t biome);
void simErectMonument(uint8_t sector, uint8_t x, uint8_t y, uint8_t type,
                      uint8_t tribe_id, uint8_t subspecies, uint16_t seed);

// src/sim/occult_engine.cpp
void simRecordApophenia(uint8_t tribe_id, ApopheniaTrigger trigger, int8_t outcome);
void simTickOccultEngine();
void simTryReviveDeadCult(uint8_t tribe_id, uint8_t sector, uint8_t x, uint8_t y);
bool simIsSacredCoord(const Cult& cult, uint8_t x, uint8_t y);
const char* simGetCosmologyName(uint8_t idx);
const char* simGetRitualName(uint8_t idx);
const char* simGetTabooName(uint8_t idx);
const char* simGetPracticeName(uint8_t idx);
const char* simGetEschatologyName(uint8_t idx);
const char* simGetTriggerName(uint8_t idx);

// src/sim/observer_meta.cpp
void simTickObserverMeta();
void simOnObserverTouch(uint8_t sector, uint8_t x, uint8_t y);
void simOnObserverDrop(uint8_t sector, uint8_t x, uint8_t y, uint8_t res_type);
void simOnObserverSignal(uint8_t sector, uint8_t x, uint8_t y, uint8_t signal_id);
void simOnObserverWall(uint8_t sector, uint8_t x, uint8_t y, bool placed);
void simOnTimelineRewind(uint32_t old_cycle, uint32_t restored_cycle);
void simBuildSignalResidue(char* out_buf, size_t out_len);
void simBuildPetitionText(uint8_t tribe_id, char* out_buf, size_t out_len);
const char* simGetArchetypeName(uint8_t arch);

// ============================================================================
// Agent 5: Persistence (LittleFS / SD / NVS) & Wi-Fi Uplink Server
// ============================================================================
// src/io/storage.cpp
void storageInit();
bool storageIsSdPresent();

// NVS Meta-Memory & Config
void storageLoadMeta();
void storageSaveMeta();
void storageWipeMeta();
void storageLoadConfig();
void storageSaveConfig();
void storageLoadTouchCal();
void storageSaveTouchCal();

// Binary World Saves (LittleFS + MicroSD)
bool storageSaveAutosave();
bool storageLoadAutosave();
bool storageSaveSlot(const char* slot_name, bool prefer_sd = true);
bool storageLoadSlot(const char* slot_name); // Triggers NVS Save-Scum Deja Vu if cycle < current!
bool storageRenameSlot(const char* old_name, const char* new_name);
bool storageDeleteSlot(const char* slot_name);
void storageAppendChronicleToSd(const ChronicleEvent& ev);
void storageDailySnapshotCheck();

// JSON Export/Import & Slot Listing (for Web Portal)
bool storageExportWorldJson(String& out_json);
bool storageImportWorldJson(const String& in_json);
void storageListSlotsJson(String& out_json);
bool storageApplyCustomPaletteJson(const String& in_json);
void storageExportChroniclesTxt(String& out_txt);

// src/net/uplink_server.cpp
void uplinkInit();
void uplinkSetEnabled(bool enable);
bool uplinkIsEnabled();
void uplinkLoop(); // Called periodically on Core 0 (NTP check, WebSocket broadcast, STA fallback)

// ============================================================================
// REST & WebSocket API Contract (Agent 5 <-> Agent 6 data/index.html)
// ============================================================================
// WebSocket endpoint: ws://<host>/ws
//   Pushed JSON snapshot every ~1000ms (plus immediate push after command):
//   {
//     "t":"snap",
//     "hdr": { "seed", "cyc", "up", "gen", "pwr", "br", "spd", "act", "era", "ldr", "ecl",
//              "rew", "ext", "tepoch", "rep", "sd", "heap" },
//     "sec": [ { "id", "bio", "wx", "pop", "bldg", "tr", "gov", "alc", "cult", "sig",
//                "sig_inv", "sig_b", "arch", "aw", "ovl", "trd" } x 9 ],
//     "act_sec": {
//       "id", "tiles": [260 uint32 packed],
//       "cr": [ { "id","tr","or","x","y","en","age","rl","st","g":[6],"ct","ca","fm","ci","cd","fl","ss","mo" } ],
//       "fn": [ { "sp","x","y","st","tr","en" } ],
//       "ov": { "es":[], "ll":[], "mn":[], "cv":[] }
//     },
//     "tr": [ { "id","nm","sec","era","gov","urb","fm","fs","alc","lost","nec","cid",
//               "dip":[9],"ot","of","od","aw","arch","sig":[6],"stk":[3],"tp","ovl",
//               "pop","col","qt","qy","qn","pet" } ],
//     "cu": [ { "id","act","pid","pbid","seed","seedb","cyc","sec","x","y","cos","rit",
//               "tab","gm","gr","gk","pr","esc","trig","out","eff","coh","bp","dbt",
//               "ep","adh","mf","nm" } ],
//     "ch": [ { "cyc","sec","cat","txt" } ],
//     "pets": [ { "tr","sec","txt" } ]
//   }
//
// REST Endpoints:
//   GET  /                     -> LittleFS /index.html
//   GET  /api/state            -> full JSON snapshot (same shape as WS snap)
//   POST /api/cmd              -> JSON command { "cmd", "sec", "x", "y", "a0", "a1", "a16", "txt" }
//   GET  /api/slots            -> JSON array of save slots { "slots": [ { "name","src","size","cycle" } ] }
//   POST /api/slots/save       -> { "name": "slot1" }
//   POST /api/slots/load       -> { "name": "slot1" }
//   POST /api/slots/rename     -> { "old": "a", "new": "b" }
//   POST /api/slots/delete     -> { "name": "slot1" }
//   GET  /api/export           -> application/json download (includes "_signal_residue")
//   POST /api/import           -> raw JSON body to import timeline
//   GET  /api/chronicles.txt   -> text/plain chronicle archive download
//   POST /api/palette          -> JSON { "biome": 0..4, "colors": ["#RRGGBB" x 16] }
//   GET  /api/config           -> { "ssid", "idle", "bright" }
//   POST /api/config           -> { "ssid", "pass", "idle", "bright" }
//   POST /api/reset            -> { "mode": "soft" | "hard" }
