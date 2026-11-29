// NULLGARDEN - Three-Tier Persistence Layer (LittleFS, MicroSD VSPI, ESP32 NVS)
// Owns binary .ngw saves, Save-Scum Deja Vu hook, JSON export/import,
// daily SD snapshots, chronicle archival, and custom biome palettes.

#include "sim_api.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <SD.h>
#include <SPI.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>

namespace {

constexpr const char* kLfsSaveDir       = "/saves";
constexpr const char* kLfsPaletteDir    = "/palettes";
constexpr const char* kLfsAutosavePath  = "/saves/autosave.ngw";

constexpr const char* kSdRootDir        = "/nullgarden";
constexpr const char* kSdSaveDir        = "/nullgarden/saves";
constexpr const char* kSdAutosavePath   = "/nullgarden/saves/autosave.ngw";
constexpr const char* kSdDailyDir       = "/nullgarden/daily";
constexpr const char* kSdPaletteDir     = "/nullgarden/palettes";
constexpr const char* kSdChroniclePath  = "/nullgarden/chronicle.txt";

constexpr const char* kNvsMetaNs        = "ng_meta";
constexpr const char* kNvsCfgNs         = "ng_cfg";

constexpr uint32_t kNgwEndMagic         = 0x4452474EUL; // "DRGN"
constexpr size_t   kMaxSlotNameLen      = 20;
constexpr size_t   kMaxPaletteFileBytes = 2048;

struct NgwFileFooter {
    uint32_t crc32;
    uint32_t magic_end;
};

SPIClass s_sd_spi(VSPI);
bool     s_lfs_mounted    = false;
bool     s_sd_present     = false;
uint32_t s_last_daily_day = 0;

// Re-entrancy safe mutex guard: avoids deadlock if Core 0 caller already holds g_world_mutex.
class WorldLockGuard {
public:
    explicit WorldLockGuard(TickType_t wait_ticks = pdMS_TO_TICKS(300)) : locked_(false) {
        if (g_world_mutex == nullptr) return;
#ifdef xSemaphoreGetMutexHolder
        if (xSemaphoreGetMutexHolder(g_world_mutex) == xTaskGetCurrentTaskHandle()) {
            return;
        }
#endif
        if (xSemaphoreTake(g_world_mutex, wait_ticks) == pdTRUE) {
            locked_ = true;
        }
    }

    ~WorldLockGuard() {
        if (locked_ && g_world_mutex != nullptr) {
            xSemaphoreGive(g_world_mutex);
        }
    }

    WorldLockGuard(const WorldLockGuard&) = delete;
    WorldLockGuard& operator=(const WorldLockGuard&) = delete;

private:
    bool locked_;
};

uint32_t calcCrc32(const void* data, size_t len) {
    const uint8_t* p = static_cast<const uint8_t*>(data);
    uint32_t crc = 0xFFFFFFFFUL;
    for (size_t i = 0; i < len; ++i) {
        crc ^= static_cast<uint32_t>(p[i]);
        for (uint8_t b = 0; b < 8; ++b) {
            crc = (crc & 1UL) ? ((crc >> 1) ^ 0xEDB88320UL) : (crc >> 1);
        }
    }
    return ~crc;
}

bool sanitizeSlotName(const char* in, char* out, size_t out_len) {
    if (in == nullptr || out == nullptr || out_len < 2) return false;
    size_t len = strlen(in);
    if (len == 0 || len > kMaxSlotNameLen || len >= out_len) return false;
    for (size_t i = 0; i < len; ++i) {
        char c = in[i];
        bool ok = (c >= 'a' && c <= 'z') ||
                  (c >= 'A' && c <= 'Z') ||
                  (c >= '0' && c <= '9') ||
                  (c == '_') || (c == '-');
        if (!ok) return false;
        out[i] = c;
    }
    out[len] = '\0';
    return true;
}

bool endsWithIgnoreCase(const char* str, const char* suffix) {
    if (str == nullptr || suffix == nullptr) return false;
    size_t slen = strlen(str);
    size_t flen = strlen(suffix);
    if (slen <= flen) return false;
    const char* p = str + (slen - flen);
    for (size_t i = 0; i < flen; ++i) {
        if (tolower(static_cast<unsigned char>(p[i])) !=
            tolower(static_cast<unsigned char>(suffix[i]))) {
            return false;
        }
    }
    return true;
}

void ensureDir(fs::FS& fs_ref, const char* path) {
    if (!fs_ref.exists(path)) {
        fs_ref.mkdir(path);
    }
}

void appendJsonEscaped(String& out, const char* s) {
    out += '"';
    if (s != nullptr) {
        for (const unsigned char* p = reinterpret_cast<const unsigned char*>(s); *p != 0; ++p) {
            unsigned char c = *p;
            if (c == '"')       out += "\\\"";
            else if (c == '\\') out += "\\\\";
            else if (c == '\n') out += "\\n";
            else if (c == '\r') out += "\\r";
            else if (c == '\t') out += "\\t";
            else if (c < 0x20) {
                char u[8];
                snprintf(u, sizeof(u), "\\u%04x", static_cast<unsigned int>(c));
                out += u;
            } else {
                out += static_cast<char>(c);
            }
        }
    }
    out += '"';
}

bool isMajorGhostBuilding(uint8_t bid) {
    return bid == BLDG_DATA_OBELISK ||
           bid == BLDG_RESONANCE_SPIRE ||
           bid == BLDG_CRYSTAL_ARCHIVE ||
           bid == BLDG_MEMORIAL_STATUE ||
           bid == BLDG_BIO_ANTENNA ||
           bid == BLDG_SPORE_NEST;
}

uint8_t ghostBuildingPriority(uint8_t bid) {
    switch (bid) {
        case BLDG_DATA_OBELISK:    return 6;
        case BLDG_CRYSTAL_ARCHIVE: return 5;
        case BLDG_RESONANCE_SPIRE: return 4;
        case BLDG_MEMORIAL_STATUE: return 3;
        case BLDG_BIO_ANTENNA:     return 2;
        case BLDG_SPORE_NEST:      return 1;
        default:                   return 0;
    }
}

void captureGhostsFromCurrentWorld(uint32_t old_cycle) {
    struct Candidate {
        uint8_t sector;
        uint8_t x;
        uint8_t y;
        uint8_t bldg_id;
        uint8_t tribe_id;
        uint8_t score;
    };

    Candidate best[MAX_GHOSTS];
    uint8_t found = 0;

    for (uint8_t s = 0; s < WORLD_SECTORS; ++s) {
        for (uint8_t y = 0; y < SECTOR_H; ++y) {
            for (uint8_t x = 0; x < SECTOR_W; ++x) {
                const Tile& t = g_world.tiles[s][tileIndex(x, y)];
                uint8_t bid = t.bldgId();
                if (!isMajorGhostBuilding(bid)) continue;

                uint8_t score = static_cast<uint8_t>(ghostBuildingPriority(bid) * 2U +
                                                     (t.bldgState() != BSTATE_RUIN ? 1U : 0U));
                if (found < MAX_GHOSTS) {
                    best[found++] = {s, x, y, bid, t.ownerTribe(), score};
                } else {
                    uint8_t min_idx = 0;
                    for (uint8_t i = 1; i < MAX_GHOSTS; ++i) {
                        if (best[i].score < best[min_idx].score) min_idx = i;
                    }
                    if (score > best[min_idx].score) {
                        best[min_idx] = {s, x, y, bid, t.ownerTribe(), score};
                    }
                }
            }
        }
    }

    if (found == 0) return;

    // Shift older active ghosts to preserve remaining slots if fewer than MAX_GHOSTS found
    if (found < MAX_GHOSTS) {
        for (int i = static_cast<int>(MAX_GHOSTS) - 1; i >= static_cast<int>(found); --i) {
            g_meta.ghost_coords[i] = g_meta.ghost_coords[i - found];
        }
    }

    uint16_t lost_cyc = static_cast<uint16_t>(old_cycle & 0xFFFFU);
    for (uint8_t i = 0; i < found; ++i) {
        GhostCoord& gc = g_meta.ghost_coords[i];
        gc.active     = 1;
        gc.sector     = best[i].sector;
        gc.x          = best[i].x;
        gc.y          = best[i].y;
        gc.bldg_id    = best[i].bldg_id;
        gc.tribe_id   = best[i].tribe_id;
        gc.lost_cycle = lost_cyc;
    }
}

// Applies a validated WorldState into g_world, triggering the Save-Scum Deja Vu hook
// whenever the restored timeline is earlier than the current world cycle.
void commitLoadedWorld(const WorldState* loaded) {
    bool is_rewind = false;
    uint32_t old_cycle = 0;
    uint32_t new_cycle = loaded->header.total_cycles;

    {
        WorldLockGuard lock;

        old_cycle = g_world.header.total_cycles;
        is_rewind = (new_cycle < old_cycle);

        bool     has_crystal_archive[MAX_TRIBES] = {};
        uint16_t preserved_alchemy[MAX_TRIBES]   = {};
        uint8_t  preserved_awareness[MAX_TRIBES] = {};

        if (is_rewind) {
            captureGhostsFromCurrentWorld(old_cycle);

            // Detect tribes that currently hold an intact Crystal Archive
            for (uint8_t s = 0; s < WORLD_SECTORS; ++s) {
                for (uint16_t idx = 0; idx < SECTOR_TILES; ++idx) {
                    const Tile& t = g_world.tiles[s][idx];
                    if (t.bldgId() == BLDG_CRYSTAL_ARCHIVE && t.bldgState() != BSTATE_RUIN) {
                        uint8_t ot = t.ownerTribe();
                        if (ot < MAX_TRIBES && g_world.tribes[ot].active) {
                            has_crystal_archive[ot] = true;
                            preserved_alchemy[ot]   = g_world.tribes[ot].alchemy_mask;
                            preserved_awareness[ot] = g_world.tribes[ot].awareness;
                        }
                    }
                }
            }

            g_meta.timeline_rewinds++;
        }

        // Preserve live hardware state across timeline switches
        uint8_t cur_uplink = g_world.header.uplink_active;
        uint8_t cur_ldr    = g_world.header.ambient_light;
        uint8_t cur_ecl    = g_world.header.eclipse_active;

        memcpy(&g_world, loaded, sizeof(WorldState));

        g_world.header.magic          = WORLD_MAGIC;
        g_world.header.version        = WORLD_FORMAT_VERSION;
        g_world.header.uplink_active  = cur_uplink;
        g_world.header.ambient_light  = cur_ldr;
        g_world.header.eclipse_active = cur_ecl;
        if (g_world.header.active_sector >= WORLD_SECTORS) {
            g_world.header.active_sector = 4;
        }
        if (g_world.chronicle_count > MAX_CHRONICLES) {
            g_world.chronicle_count = MAX_CHRONICLES;
        }
        if (g_world.chronicle_head >= MAX_CHRONICLES) {
            g_world.chronicle_head = 0;
        }

        if (is_rewind) {
            // Crystal Archive continuity hint: tribes that shielded knowledge retain part of it
            for (uint8_t t = 0; t < MAX_TRIBES; ++t) {
                if (has_crystal_archive[t] && g_world.tribes[t].active) {
                    g_world.tribes[t].alchemy_mask |= preserved_alchemy[t];
                    uint16_t aw = static_cast<uint16_t>(g_world.tribes[t].awareness) + 12U;
                    if (preserved_awareness[t] > aw) aw = preserved_awareness[t];
                    g_world.tribes[t].awareness = static_cast<uint8_t>(aw > 100U ? 100U : aw);
                }
            }

            simOnTimelineRewind(old_cycle, new_cycle);
        }
    }

    if (is_rewind) {
        storageSaveMeta();
    }
}

bool writeWorldBinaryToFs(fs::FS& fs_ref, const char* path) {
    WorldState* snap = static_cast<WorldState*>(malloc(sizeof(WorldState)));
    if (snap == nullptr) return false;

    {
        WorldLockGuard lock;
        g_world.header.magic           = WORLD_MAGIC;
        g_world.header.version         = WORLD_FORMAT_VERSION;
        g_world.header.last_save_cycle = g_world.header.total_cycles;
        memcpy(snap, &g_world, sizeof(WorldState));
    }

    NgwFileFooter footer;
    footer.crc32     = calcCrc32(snap, sizeof(WorldState));
    footer.magic_end = kNgwEndMagic;

    char tmp_path[72];
    snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", path);

    if (fs_ref.exists(tmp_path)) {
        fs_ref.remove(tmp_path);
    }

    File f = fs_ref.open(tmp_path, FILE_WRITE);
    if (!f) {
        free(snap);
        return false;
    }

    size_t w1 = f.write(reinterpret_cast<const uint8_t*>(snap), sizeof(WorldState));
    size_t w2 = f.write(reinterpret_cast<const uint8_t*>(&footer), sizeof(NgwFileFooter));
    f.flush();
    f.close();
    free(snap);

    if (w1 != sizeof(WorldState) || w2 != sizeof(NgwFileFooter)) {
        fs_ref.remove(tmp_path);
        return false;
    }

    if (fs_ref.exists(path)) {
        fs_ref.remove(path);
    }
    if (!fs_ref.rename(tmp_path, path)) {
        fs_ref.remove(tmp_path);
        return false;
    }
    return true;
}

bool readWorldBinaryFromFs(fs::FS& fs_ref, const char* path) {
    if (!fs_ref.exists(path)) return false;

    File f = fs_ref.open(path, FILE_READ);
    if (!f) return false;

    size_t fsize = f.size();
    if (fsize < sizeof(WorldState)) {
        f.close();
        return false;
    }

    WorldState* loaded = static_cast<WorldState*>(malloc(sizeof(WorldState)));
    if (loaded == nullptr) {
        f.close();
        return false;
    }

    size_t r1 = f.read(reinterpret_cast<uint8_t*>(loaded), sizeof(WorldState));
    if (r1 != sizeof(WorldState)) {
        f.close();
        free(loaded);
        return false;
    }

    bool valid = (loaded->header.magic == WORLD_MAGIC) &&
                 (loaded->header.version == WORLD_FORMAT_VERSION);

    if (valid && fsize >= sizeof(WorldState) + sizeof(NgwFileFooter)) {
        NgwFileFooter footer{};
        size_t r2 = f.read(reinterpret_cast<uint8_t*>(&footer), sizeof(NgwFileFooter));
        if (r2 != sizeof(NgwFileFooter) ||
            footer.magic_end != kNgwEndMagic ||
            footer.crc32 != calcCrc32(loaded, sizeof(WorldState))) {
            valid = false;
        }
    }
    f.close();

    if (!valid) {
        free(loaded);
        return false;
    }

    commitLoadedWorld(loaded);
    free(loaded);
    return true;
}

bool parseHexColor565(const char* hex, uint16_t& out_565) {
    if (hex == nullptr) return false;
    if (hex[0] == '#') hex++;
    if (strlen(hex) != 6) return false;

    char* end_ptr = nullptr;
    unsigned long rgb = strtoul(hex, &end_ptr, 16);
    if (end_ptr == nullptr || *end_ptr != '\0') return false;

    uint8_t r = static_cast<uint8_t>((rgb >> 16) & 0xFFUL);
    uint8_t g = static_cast<uint8_t>((rgb >> 8) & 0xFFUL);
    uint8_t b = static_cast<uint8_t>(rgb & 0xFFUL);
    out_565 = static_cast<uint16_t>(((r & 0xF8U) << 8) | ((g & 0xFCU) << 3) | (b >> 3));
    return true;
}

bool applyCustomPaletteInternal(const String& in_json, bool persist_file) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, in_json);
    if (err) return false;

    if (!doc["biome"].is<int>()) return false;
    int biome = doc["biome"].as<int>();
    if (biome < 0 || biome >= BIOME_COUNT) return false;

    JsonArrayConst colors = doc["colors"].as<JsonArrayConst>();
    if (colors.isNull() || colors.size() < 16) return false;

    uint16_t parsed[16];
    for (uint8_t i = 0; i < 16; ++i) {
        const char* cs = colors[i].as<const char*>();
        if (!parseHexColor565(cs, parsed[i])) return false;
    }

    {
        WorldLockGuard lock;
        memcpy(g_custom_palettes.colors[biome], parsed, sizeof(parsed));
        g_custom_palettes.active[biome] = true;
    }

    if (persist_file) {
        char path[64];
        if (s_sd_present) {
            snprintf(path, sizeof(path), "%s/biome_%d.json", kSdPaletteDir, biome);
            File f = SD.open(path, FILE_WRITE);
            if (f) {
                f.print(in_json);
                f.close();
            }
        } else if (s_lfs_mounted) {
            ensureDir(LittleFS, kLfsPaletteDir);
            snprintf(path, sizeof(path), "%s/biome_%d.json", kLfsPaletteDir, biome);
            File f = LittleFS.open(path, FILE_WRITE);
            if (f) {
                f.print(in_json);
                f.close();
            }
        }
    }

    return true;
}

void loadPalettesFromDir(fs::FS& fs_ref, const char* dir_path) {
    if (!fs_ref.exists(dir_path)) return;
    File dir = fs_ref.open(dir_path);
    if (!dir || !dir.isDirectory()) return;

    for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
        if (!f.isDirectory()) {
            const char* raw_name = f.name();
            size_t fsize = f.size();
            if (endsWithIgnoreCase(raw_name, ".json") &&
                fsize > 16 && fsize <= kMaxPaletteFileBytes) {
                String content;
                content.reserve(fsize + 1);
                char buf[129];
                while (f.available()) {
                    size_t n = f.readBytes(buf, 128);
                    buf[n] = '\0';
                    content += buf;
                }
                applyCustomPaletteInternal(content, false);
            }
        }
        f.close();
    }
    dir.close();
}

void scanSlotsDir(fs::FS& fs_ref, const char* dir_path, const char* src_tag,
                  String& out_json, bool& first_entry) {
    if (!fs_ref.exists(dir_path)) return;
    File dir = fs_ref.open(dir_path);
    if (!dir || !dir.isDirectory()) return;

    for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
        if (!f.isDirectory()) {
            const char* raw_name = f.name();
            const char* slash = strrchr(raw_name, '/');
            const char* base = (slash != nullptr) ? (slash + 1) : raw_name;
            size_t blen = strlen(base);

            if (endsWithIgnoreCase(base, ".ngw")) {
                size_t name_len = blen - 4;
                if (name_len > 0 && name_len <= kMaxSlotNameLen) {
                    char slot_name[kMaxSlotNameLen + 1];
                    memcpy(slot_name, base, name_len);
                    slot_name[name_len] = '\0';

                    size_t fsize = f.size();
                    uint32_t cyc = 0;
                    if (fsize >= sizeof(WorldHeader)) {
                        WorldHeader hdr{};
                        if (f.read(reinterpret_cast<uint8_t*>(&hdr), sizeof(WorldHeader)) == sizeof(WorldHeader) &&
                            hdr.magic == WORLD_MAGIC) {
                            cyc = hdr.total_cycles;
                        }
                    }

                    if (!first_entry) out_json += ',';
                    first_entry = false;
                    out_json += "{\"name\":";
                    appendJsonEscaped(out_json, slot_name);
                    out_json += ",\"src\":\"";
                    out_json += src_tag;
                    out_json += "\",\"size\":";
                    out_json += String(static_cast<unsigned long>(fsize));
                    out_json += ",\"cycle\":";
                    out_json += String(static_cast<unsigned long>(cyc));
                    out_json += '}';
                }
            }
        }
        f.close();
    }
    dir.close();
}

inline uint32_t packTileU32(const Tile& t) {
    return static_cast<uint32_t>(t.terrain_res) |
           (static_cast<uint32_t>(t.bldg_meta) << 8) |
           (static_cast<uint32_t>(t.touch_charge) << 16) |
           (static_cast<uint32_t>(t.variant_owner) << 24);
}

inline void unpackTileU32(uint32_t v, Tile& t) {
    t.terrain_res   = static_cast<uint8_t>(v & 0xFFUL);
    t.bldg_meta     = static_cast<uint8_t>((v >> 8) & 0xFFUL);
    t.touch_charge  = static_cast<uint8_t>((v >> 16) & 0xFFUL);
    t.variant_owner = static_cast<uint8_t>((v >> 24) & 0xFFUL);
}

void appendSectorTilesRle(String& out, const Tile tiles[SECTOR_TILES]) {
    out += '"';
    uint16_t i = 0;
    char tok[20];
    while (i < SECTOR_TILES) {
        uint32_t val = packTileU32(tiles[i]);
        uint16_t run = 1;
        while ((i + run) < SECTOR_TILES && packTileU32(tiles[i + run]) == val) {
            run++;
        }
        if (i > 0) out += ',';
        if (run > 1) {
            snprintf(tok, sizeof(tok), "%08lX*%u",
                     static_cast<unsigned long>(val), static_cast<unsigned int>(run));
        } else {
            snprintf(tok, sizeof(tok), "%08lX", static_cast<unsigned long>(val));
        }
        out += tok;
        i = static_cast<uint16_t>(i + run);
    }
    out += '"';
}

bool decodeSectorTilesRle(const char* str, Tile tiles[SECTOR_TILES]) {
    if (str == nullptr) return false;
    uint16_t idx = 0;
    const char* p = str;

    while (*p != '\0' && idx < SECTOR_TILES) {
        char* end_hex = nullptr;
        unsigned long val = strtoul(p, &end_hex, 16);
        if (end_hex == p) return false;

        uint16_t run = 1;
        p = end_hex;
        if (*p == '*') {
            p++;
            char* end_run = nullptr;
            unsigned long r = strtoul(p, &end_run, 10);
            if (end_run == p || r == 0 || r > SECTOR_TILES) return false;
            run = static_cast<uint16_t>(r);
            p = end_run;
        }
        if (*p == ',') p++;

        Tile t{};
        unpackTileU32(static_cast<uint32_t>(val), t);
        for (uint16_t k = 0; k < run && idx < SECTOR_TILES; ++k) {
            tiles[idx++] = t;
        }
    }

    return idx == SECTOR_TILES;
}

} // namespace

// ============================================================================
// Public Persistence API Implementation
// ============================================================================

void storageInit() {
    memset(&g_custom_palettes, 0, sizeof(g_custom_palettes));

    // Tier 1: LittleFS (Guaranteed on-flash storage)
    s_lfs_mounted = LittleFS.begin(true);
    if (s_lfs_mounted) {
        ensureDir(LittleFS, kLfsSaveDir);
        ensureDir(LittleFS, kLfsPaletteDir);
        loadPalettesFromDir(LittleFS, kLfsPaletteDir);
    }

    // Tier 2: MicroSD (Auto-detected on dedicated VSPI bus)
    s_sd_spi.begin(PIN_SD_SCK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);
    if (SD.begin(PIN_SD_CS, s_sd_spi, 16000000) && SD.cardType() != CARD_NONE) {
        s_sd_present = true;
        ensureDir(SD, kSdRootDir);
        ensureDir(SD, kSdSaveDir);
        ensureDir(SD, kSdDailyDir);
        ensureDir(SD, kSdPaletteDir);
        loadPalettesFromDir(SD, kSdPaletteDir);
    } else {
        s_sd_present = false;
    }

    g_uplink.sd_present = s_sd_present;
}

bool storageIsSdPresent() {
    return s_sd_present;
}

// ============================================================================
// Tier 3: ESP32 NVS Meta-Memory & Hardware Config
// ============================================================================

void storageLoadMeta() {
    memset(&g_meta, 0, sizeof(g_meta));
    Preferences prefs;
    if (!prefs.begin(kNvsMetaNs, true)) return;
    if (prefs.getUChar("ver", 0) == 1 &&
        prefs.getBytesLength("blob") == sizeof(NvsMetaState)) {
        prefs.getBytes("blob", &g_meta, sizeof(NvsMetaState));
    }
    prefs.end();
}

void storageSaveMeta() {
    Preferences prefs;
    if (!prefs.begin(kNvsMetaNs, false)) return;
    prefs.putUChar("ver", 1);
    prefs.putBytes("blob", &g_meta, sizeof(NvsMetaState));
    prefs.end();
}

void storageWipeMeta() {
    memset(&g_meta, 0, sizeof(g_meta));
    Preferences prefs;
    if (!prefs.begin(kNvsMetaNs, false)) return;
    prefs.clear();
    prefs.end();
}

void storageLoadConfig() {
    memset(&g_config, 0, sizeof(g_config));
    g_config.idle_timeout_sec = DEFAULT_IDLE_SEC;
    g_config.brightness       = 210;
    g_config.invert_colors    = 0;
    g_config.display_profile  = DISP_PROF_AUTO;

    Preferences prefs;
    if (!prefs.begin(kNvsCfgNs, true)) return;
    if (prefs.getUChar("cfg_v", 0) == 2 &&
        prefs.getBytesLength("cfg") == sizeof(DeviceConfig)) {
        prefs.getBytes("cfg", &g_config, sizeof(DeviceConfig));
        g_config.wifi_ssid[sizeof(g_config.wifi_ssid) - 1] = '\0';
        g_config.wifi_pass[sizeof(g_config.wifi_pass) - 1] = '\0';
        if (g_config.brightness < 16) g_config.brightness = 16;
        if (g_config.idle_timeout_sec > 3600) g_config.idle_timeout_sec = 3600;
        if (g_config.display_profile >= DISP_PROF_COUNT) g_config.display_profile = DISP_PROF_AUTO;
    }
    prefs.end();
}

void storageSaveConfig() {
    g_config.wifi_ssid[sizeof(g_config.wifi_ssid) - 1] = '\0';
    g_config.wifi_pass[sizeof(g_config.wifi_pass) - 1] = '\0';
    if (g_config.brightness < 16) g_config.brightness = 16;
    if (g_config.display_profile >= DISP_PROF_COUNT) g_config.display_profile = DISP_PROF_AUTO;

    Preferences prefs;
    if (!prefs.begin(kNvsCfgNs, false)) return;
    prefs.putUChar("cfg_v", 2);
    prefs.putBytes("cfg", &g_config, sizeof(DeviceConfig));
    prefs.end();
}

void storageLoadTouchCal() {
    g_touch_cal.x_min   = 260;
    g_touch_cal.x_max   = 3850;
    g_touch_cal.y_min   = 280;
    g_touch_cal.y_max   = 3820;
    g_touch_cal.swap_xy = 0;
    g_touch_cal.valid   = 0;

    Preferences prefs;
    if (!prefs.begin(kNvsCfgNs, true)) return;
    if (prefs.getUChar("cal_v", 0) == 1 &&
        prefs.getBytesLength("cal") == sizeof(TouchCalData)) {
        prefs.getBytes("cal", &g_touch_cal, sizeof(TouchCalData));
    }
    prefs.end();
}

void storageSaveTouchCal() {
    Preferences prefs;
    if (!prefs.begin(kNvsCfgNs, false)) return;
    prefs.putUChar("cal_v", 1);
    prefs.putBytes("cal", &g_touch_cal, sizeof(TouchCalData));
    prefs.end();
}

// ============================================================================
// Binary World Save / Load / Rename / Delete
// ============================================================================

bool storageSaveAutosave() {
    bool ok_lfs = false;
    bool ok_sd  = false;
    if (s_lfs_mounted) {
        ok_lfs = writeWorldBinaryToFs(LittleFS, kLfsAutosavePath);
    }
    if (s_sd_present) {
        ensureDir(SD, kSdRootDir);
        ensureDir(SD, kSdSaveDir);
        ok_sd = writeWorldBinaryToFs(SD, kSdAutosavePath);
    }
    return ok_lfs || ok_sd;
}

bool storageLoadAutosave() {
    if (s_lfs_mounted && LittleFS.exists(kLfsAutosavePath)) {
        if (readWorldBinaryFromFs(LittleFS, kLfsAutosavePath)) {
            return true;
        }
    }
    if (s_sd_present && SD.exists(kSdAutosavePath)) {
        return readWorldBinaryFromFs(SD, kSdAutosavePath);
    }
    return false;
}

bool storageSaveSlot(const char* slot_name, bool prefer_sd) {
    char clean[kMaxSlotNameLen + 1];
    if (!sanitizeSlotName(slot_name, clean, sizeof(clean))) return false;

    char sd_path[64];
    char lfs_path[64];
    snprintf(sd_path, sizeof(sd_path), "%s/%s.ngw", kSdSaveDir, clean);
    snprintf(lfs_path, sizeof(lfs_path), "%s/%s.ngw", kLfsSaveDir, clean);

    if (prefer_sd && s_sd_present) {
        if (writeWorldBinaryToFs(SD, sd_path)) {
            if (s_lfs_mounted && LittleFS.exists(lfs_path)) {
                LittleFS.remove(lfs_path);
            }
            return true;
        }
    }

    if (s_lfs_mounted) {
        if (writeWorldBinaryToFs(LittleFS, lfs_path)) {
            if (s_sd_present && SD.exists(sd_path)) {
                SD.remove(sd_path);
            }
            return true;
        }
    }

    return false;
}

bool storageLoadSlot(const char* slot_name) {
    char clean[kMaxSlotNameLen + 1];
    if (!sanitizeSlotName(slot_name, clean, sizeof(clean))) return false;

    char sd_path[64];
    char lfs_path[64];
    snprintf(sd_path, sizeof(sd_path), "%s/%s.ngw", kSdSaveDir, clean);
    snprintf(lfs_path, sizeof(lfs_path), "%s/%s.ngw", kLfsSaveDir, clean);

    if (s_sd_present && SD.exists(sd_path)) {
        if (readWorldBinaryFromFs(SD, sd_path)) return true;
    }
    if (s_lfs_mounted && LittleFS.exists(lfs_path)) {
        if (readWorldBinaryFromFs(LittleFS, lfs_path)) return true;
    }
    return false;
}

bool storageRenameSlot(const char* old_name, const char* new_name) {
    char clean_old[kMaxSlotNameLen + 1];
    char clean_new[kMaxSlotNameLen + 1];
    if (!sanitizeSlotName(old_name, clean_old, sizeof(clean_old))) return false;
    if (!sanitizeSlotName(new_name, clean_new, sizeof(clean_new))) return false;
    if (strcmp(clean_old, clean_new) == 0) return false;

    char old_path[64];
    char new_path[64];

    if (s_sd_present) {
        snprintf(old_path, sizeof(old_path), "%s/%s.ngw", kSdSaveDir, clean_old);
        snprintf(new_path, sizeof(new_path), "%s/%s.ngw", kSdSaveDir, clean_new);
        if (SD.exists(old_path)) {
            if (SD.exists(new_path)) return false;
            return SD.rename(old_path, new_path);
        }
    }

    if (s_lfs_mounted) {
        snprintf(old_path, sizeof(old_path), "%s/%s.ngw", kLfsSaveDir, clean_old);
        snprintf(new_path, sizeof(new_path), "%s/%s.ngw", kLfsSaveDir, clean_new);
        if (LittleFS.exists(old_path)) {
            if (LittleFS.exists(new_path)) return false;
            return LittleFS.rename(old_path, new_path);
        }
    }

    return false;
}

bool storageDeleteSlot(const char* slot_name) {
    char clean[kMaxSlotNameLen + 1];
    if (!sanitizeSlotName(slot_name, clean, sizeof(clean))) return false;

    bool deleted = false;
    char path[64];

    if (s_sd_present) {
        snprintf(path, sizeof(path), "%s/%s.ngw", kSdSaveDir, clean);
        if (SD.exists(path) && SD.remove(path)) deleted = true;
    }
    if (s_lfs_mounted) {
        snprintf(path, sizeof(path), "%s/%s.ngw", kLfsSaveDir, clean);
        if (LittleFS.exists(path) && LittleFS.remove(path)) deleted = true;
    }

    return deleted;
}

void storageAppendChronicleToSd(const ChronicleEvent& ev) {
    if (!s_sd_present) return;

    char text_buf[128];
    simFormatChronicleLine(ev, text_buf, sizeof(text_buf));

    File f = SD.open(kSdChroniclePath, FILE_APPEND);
    if (!f) return;

    char line[168];
    snprintf(line, sizeof(line), "[C%lu S%u] %s\n",
             static_cast<unsigned long>(ev.cycle),
             static_cast<unsigned int>(ev.sector),
             text_buf);
    f.print(line);
    f.close();
}

void storageDailySnapshotCheck() {
    if (!s_sd_present) return;

    uint64_t uptime_sec = 0;
    {
        WorldLockGuard lock;
        uptime_sec = g_world.header.active_uptime_sec;
    }

    uint32_t day_num = static_cast<uint32_t>(uptime_sec / 86400ULL);
    if (day_num == 0 || day_num <= s_last_daily_day) return;

    char path[64];
    snprintf(path, sizeof(path), "%s/day_%lu.ngw",
             kSdDailyDir, static_cast<unsigned long>(day_num));

    if (!SD.exists(path)) {
        if (writeWorldBinaryToFs(SD, path)) {
            s_last_daily_day = day_num;
        }
    } else {
        s_last_daily_day = day_num;
    }
}

// ============================================================================
// JSON Export / Import / Slot Listing / Custom Palettes / Chronicles Text
// ============================================================================

bool storageExportWorldJson(String& out_json) {
    out_json = "";
    out_json.reserve(16384);

    WorldLockGuard lock;

    char residue[224];
    simBuildSignalResidue(residue, sizeof(residue));

    char buf[512];
    out_json += "{\"format\":\"nullgarden_world_v1\",\"_signal_residue\":";
    appendJsonEscaped(out_json, residue);

    const WorldHeader& h = g_world.header;
    snprintf(buf, sizeof(buf),
             ",\"header\":{\"flags\":%u,\"seed\":%lu,\"total_cycles\":%lu,"
             "\"active_uptime_sec\":%llu,\"genesis_epoch_utc\":%lu,"
             "\"power_cycles\":%lu,\"bridge_mask\":%u,\"time_scale\":%u,"
             "\"active_sector\":%u,\"global_era\":%u,\"ambient_light\":%u,"
             "\"eclipse_active\":%u,\"uplink_active\":%u,\"last_save_cycle\":%lu}",
             static_cast<unsigned int>(h.flags),
             static_cast<unsigned long>(h.world_seed),
             static_cast<unsigned long>(h.total_cycles),
             static_cast<unsigned long long>(h.active_uptime_sec),
             static_cast<unsigned long>(h.genesis_epoch_utc),
             static_cast<unsigned long>(h.power_cycles),
             static_cast<unsigned int>(h.bridge_mask),
             static_cast<unsigned int>(h.time_scale),
             static_cast<unsigned int>(h.active_sector),
             static_cast<unsigned int>(h.global_era),
             static_cast<unsigned int>(h.ambient_light),
             static_cast<unsigned int>(h.eclipse_active),
             static_cast<unsigned int>(h.uplink_active),
             static_cast<unsigned long>(h.last_save_cycle));
    out_json += buf;

    // Biomes, weather, weather_timer
    out_json += ",\"biomes\":[";
    for (uint8_t s = 0; s < WORLD_SECTORS; ++s) {
        if (s > 0) out_json += ',';
        out_json += String(static_cast<unsigned int>(g_world.sector_biomes[s]));
    }
    out_json += "],\"weather\":[";
    for (uint8_t s = 0; s < WORLD_SECTORS; ++s) {
        if (s > 0) out_json += ',';
        out_json += String(static_cast<unsigned int>(g_world.sector_weather[s]));
    }
    out_json += "],\"weather_timer\":[";
    for (uint8_t s = 0; s < WORLD_SECTORS; ++s) {
        if (s > 0) out_json += ',';
        out_json += String(static_cast<unsigned int>(g_world.weather_timer[s]));
    }

    // Alchemy recipe shuffle map
    out_json += "],\"alchemy_map\":[";
    for (uint8_t i = 0; i < NUM_ALCHEMY_FORMULAS; ++i) {
        if (i > 0) out_json += ',';
        out_json += String(static_cast<unsigned int>(g_world.alchemy_recipe_map[i]));
    }

    snprintf(buf, sizeof(buf),
             "],\"hud_erosion\":[%u,%u],\"active_signal\":[%u,%u,%u,%u,%u]",
             static_cast<unsigned int>(g_world.hud_erosion_timer),
             static_cast<unsigned int>(g_world.hud_erosion_mode),
             static_cast<unsigned int>(g_world.active_signal_sector),
             static_cast<unsigned int>(g_world.active_signal_id),
             static_cast<unsigned int>(g_world.active_signal_x),
             static_cast<unsigned int>(g_world.active_signal_y),
             static_cast<unsigned int>(g_world.active_signal_timer));
    out_json += buf;

    // Compact RLE-hex encoded tile maps for all 9 sectors
    out_json += ",\"tiles_rle\":[";
    for (uint8_t s = 0; s < WORLD_SECTORS; ++s) {
        if (s > 0) out_json += ',';
        appendSectorTilesRle(out_json, g_world.tiles[s]);
    }
    out_json += ']';

    // Tribes
    out_json += ",\"tribes\":[";
    bool first = true;
    for (uint8_t i = 0; i < MAX_TRIBES; ++i) {
        const Tribe& tr = g_world.tribes[i];
        if (!tr.active) continue;
        if (!first) out_json += ',';
        first = false;

        snprintf(buf, sizeof(buf),
                 "{\"id\":%u,\"sec\":%u,\"era\":%u,\"gov\":%u,\"urb\":%u,"
                 "\"fm\":%u,\"fs\":%u,\"aid\":%u,\"alc\":%u,\"falc\":%u,"
                 "\"lalc\":%u,\"nec\":%u,\"cid\":%u,\"ot\":%u,\"of\":%u,"
                 "\"od\":%u,\"aw\":%u,\"arch\":%u,\"tp\":%u,\"ovl\":%u,"
                 "\"qt\":%u,\"qtm\":%u,\"qy\":%u,\"qn\":%u,\"pop\":%u,"
                 "\"col\":%u,\"ns\":%lu,\"pc\":%u,\"pa\":%u,\"ah\":%u,"
                 "\"ls\":%u,\"la\":%u,\"reb\":%u,\"mo\":%u,\"tq\":%u,"
                 "\"bt\":%u,\"dt\":%u,\"mb\":%u,\"rs\":%u,\"sm\":%u,\"sc\":%u",
                 tr.id, tr.home_sector, tr.era, tr.governance, tr.urban_style,
                 tr.fashion_meme, tr.fauna_stance, tr.alpha_id, tr.alchemy_mask,
                 tr.failed_alchemy_mask, tr.lost_alchemy_mask, tr.necro_mask,
                 tr.primary_cult_id, tr.observer_trust, tr.observer_fear,
                 tr.observer_dependency, tr.awareness, tr.observer_archetype,
                 tr.trade_partner, tr.overlord_tribe, tr.quorum_topic,
                 tr.quorum_timer, tr.quorum_yes, tr.quorum_no, tr.population,
                 tr.color_idx, static_cast<unsigned long>(tr.name_seed),
                 tr.petition_code, tr.petition_arg, tr.apophenia_head,
                 tr.last_signal_seen, tr.last_signal_age, tr.rebellion_meter,
                 tr.morale_avg, tr.touch_quarantine_timer, tr.births_total,
                 tr.deaths_total, tr.monuments_built, tr.ritual_sync_count,
                 tr.smuggle_count, tr.schism_cooldown);
        out_json += buf;

        out_json += ",\"nm\":";
        appendJsonEscaped(out_json, tr.name);

        out_json += ",\"dip\":[";
        for (uint8_t d = 0; d < MAX_TRIBES; ++d) {
            if (d > 0) out_json += ',';
            out_json += String(static_cast<int>(tr.diplomacy[d]));
        }
        out_json += "],\"sig\":[";
        for (uint8_t sg = 0; sg < NUM_SIGNALS; ++sg) {
            if (sg > 0) out_json += ',';
            out_json += String(static_cast<int>(tr.signal_dialect[sg]));
        }
        snprintf(buf, sizeof(buf), "],\"stk\":[%u,%u,%u],\"at\":[",
                 tr.stockpiles[0], tr.stockpiles[1], tr.stockpiles[2]);
        out_json += buf;
        for (uint8_t a = 0; a < APOPHENIA_BUF_LEN; ++a) {
            if (a > 0) out_json += ',';
            out_json += String(static_cast<unsigned int>(tr.apophenia_triggers[a]));
        }
        out_json += "],\"ao\":[";
        for (uint8_t a = 0; a < APOPHENIA_BUF_LEN; ++a) {
            if (a > 0) out_json += ',';
            out_json += String(static_cast<int>(tr.apophenia_outcomes[a]));
        }
        out_json += "]}";
    }
    out_json += ']';

    // Cults (active and extinct-revivable)
    out_json += ",\"cults\":[";
    first = true;
    for (uint8_t i = 0; i < MAX_CULTS; ++i) {
        const Cult& cu = g_world.cults[i];
        if (cu.active == 0) continue;
        if (!first) out_json += ',';
        first = false;

        snprintf(buf, sizeof(buf),
                 "{\"id\":%u,\"act\":%u,\"pid\":%u,\"pbid\":%u,\"seed\":%lu,"
                 "\"seedb\":%lu,\"cyc\":%lu,\"sec\":%u,\"tr\":%u,\"x\":%u,"
                 "\"y\":%u,\"cos\":%u,\"rit\":%u,\"tab\":%u,\"gm\":%u,"
                 "\"gr\":%u,\"gk\":%u,\"pr\":%u,\"esc\":%u,\"trig\":%u,"
                 "\"out\":%d,\"eff\":%d,\"coh\":%u,\"bp\":%u,\"dbt\":%u,"
                 "\"ep\":%u,\"adh\":%u,\"mf\":%u,\"as\":%u,\"ax\":%u,"
                 "\"ay\":%u,\"rc\":%u,\"nm\":",
                 cu.id, cu.active, cu.parent_id, cu.parent_b_id,
                 static_cast<unsigned long>(cu.sigil_seed),
                 static_cast<unsigned long>(cu.sigil_seed_b),
                 static_cast<unsigned long>(cu.founded_cycle),
                 cu.origin_sector, cu.origin_tribe, cu.origin_x, cu.origin_y,
                 cu.cosmology, cu.ritual, cu.taboo, cu.gematria_mod,
                 cu.gematria_rule, cu.gematria_k, cu.practice, cu.eschatology,
                 cu.origin_trigger, static_cast<int>(cu.origin_outcome),
                 static_cast<int>(cu.efficacy), cu.cohesion, cu.belief_pressure,
                 cu.doubt, cu.eschatology_progress, cu.adherent_count,
                 cu.mutation_flags, cu.anchor_sector, cu.anchor_x, cu.anchor_y,
                 cu.ritual_count);
        out_json += buf;
        appendJsonEscaped(out_json, cu.name);
        out_json += '}';
    }
    out_json += ']';

    // Creatures (compact arrays to minimize JSON footprint and parse heap)
    out_json += ",\"creatures\":[";
    first = true;
    for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
        const Creature& c = g_world.creatures[i];
        if (c.id == 0) continue;
        if (!first) out_json += ',';
        first = false;

        snprintf(buf, sizeof(buf),
                 "[%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,"
                 "\"%02X%02X%02X%02X%02X%02X\","
                 "%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u]",
                 c.id, c.sector, c.tribe_id, c.origin_tribe, c.x, c.y,
                 c.tx, c.ty, c.energy, c.age, c.role, c.state,
                 c.genes[0], c.genes[1], c.genes[2],
                 c.genes[3], c.genes[4], c.genes[5],
                 c.carry_type, c.carry_amt, c.fashion_meme, c.cult_id,
                 c.cult_devotion, c.flags, c.signal_timer, c.signal_id,
                 c.subspecies, c.morale, c.anim_offset, c.action_timer);
        out_json += buf;
    }
    out_json += ']';

    // MicroFauna (compact arrays)
    out_json += ",\"fauna\":[";
    first = true;
    for (uint8_t i = 0; i < MAX_FAUNA; ++i) {
        const MicroFauna& f = g_world.fauna[i];
        if (!f.active) continue;
        if (!first) out_json += ',';
        first = false;

        snprintf(buf, sizeof(buf),
                 "[%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u]",
                 f.sector, f.species, f.x, f.y, f.tx, f.ty,
                 f.state, f.tamed_tribe_id, f.energy, f.anim_phase, f.cooldown);
        out_json += buf;
    }
    out_json += ']';

    // Sector overlays
    out_json += ",\"overlays\":[";
    for (uint8_t s = 0; s < WORLD_SECTORS; ++s) {
        if (s > 0) out_json += ',';
        const SectorOverlay& ov = g_world.overlays[s];
        out_json += "{\"es\":[";
        bool f2 = true;
        for (uint8_t k = 0; k < 4; ++k) {
            if (!ov.etched[k].active) continue;
            if (!f2) out_json += ',';
            f2 = false;
            snprintf(buf, sizeof(buf), "[%u,%u,%u,%lu]",
                     ov.etched[k].x, ov.etched[k].y, ov.etched[k].cult_id,
                     static_cast<unsigned long>(ov.etched[k].sigil_seed));
            out_json += buf;
        }
        out_json += "],\"ll\":[";
        f2 = true;
        for (uint8_t k = 0; k < 4; ++k) {
            if (!ov.ley_lines[k].active) continue;
            if (!f2) out_json += ',';
            f2 = false;
            snprintf(buf, sizeof(buf), "[%u,%u,%u,%u,%u]",
                     ov.ley_lines[k].x1, ov.ley_lines[k].y1,
                     ov.ley_lines[k].x2, ov.ley_lines[k].y2,
                     ov.ley_lines[k].cult_id);
            out_json += buf;
        }
        out_json += "],\"mn\":[";
        f2 = true;
        for (uint8_t k = 0; k < 4; ++k) {
            if (!ov.monuments[k].active) continue;
            if (!f2) out_json += ',';
            f2 = false;
            snprintf(buf, sizeof(buf), "[%u,%u,%u,%u,%u,%u]",
                     ov.monuments[k].x, ov.monuments[k].y, ov.monuments[k].type,
                     ov.monuments[k].tribe_id, ov.monuments[k].subspecies,
                     ov.monuments[k].memorial_seed);
            out_json += buf;
        }
        out_json += "],\"cv\":[";
        f2 = true;
        for (uint8_t k = 0; k < 2; ++k) {
            if (!ov.caravans[k].active) continue;
            if (!f2) out_json += ',';
            f2 = false;
            snprintf(buf, sizeof(buf), "[%u,%u,%u]",
                     ov.caravans[k].x, ov.caravans[k].y, ov.caravans[k].kind);
            out_json += buf;
        }
        out_json += "]}";
    }
    out_json += ']';

    // Chronicles in chronological order
    out_json += ",\"chronicles\":[";
    uint8_t count = g_world.chronicle_count;
    if (count > MAX_CHRONICLES) count = MAX_CHRONICLES;
    uint8_t start = static_cast<uint8_t>((g_world.chronicle_head + MAX_CHRONICLES - count) % MAX_CHRONICLES);
    for (uint8_t i = 0; i < count; ++i) {
        const ChronicleEvent& ev = g_world.chronicles[(start + i) % MAX_CHRONICLES];
        if (i > 0) out_json += ',';
        snprintf(buf, sizeof(buf), "[%lu,%u,%u,%u,%u,%u,%u,%u]",
                 static_cast<unsigned long>(ev.cycle), ev.sector, ev.category,
                 ev.event_code, ev.arg1, ev.arg2, ev.arg3, ev.arg4);
        out_json += buf;
    }
    out_json += "]}";

    return true;
}

bool storageImportWorldJson(const String& in_json) {
    if (in_json.length() < 32) return false;

    WorldState* loaded = static_cast<WorldState*>(calloc(1, sizeof(WorldState)));
    if (loaded == nullptr) return false;

    loaded->header.magic   = WORLD_MAGIC;
    loaded->header.version = WORLD_FORMAT_VERSION;

    // Pass 1: Format check, header, global arrays, and RLE tile maps
    {
        JsonDocument filter;
        filter["format"]        = true;
        filter["header"]        = true;
        filter["biomes"]        = true;
        filter["weather"]       = true;
        filter["weather_timer"] = true;
        filter["alchemy_map"]   = true;
        filter["hud_erosion"]   = true;
        filter["active_signal"] = true;
        filter["tiles_rle"]     = true;

        JsonDocument doc;
        DeserializationError err = deserializeJson(doc, in_json, DeserializationOption::Filter(filter));
        if (err) {
            free(loaded);
            return false;
        }

        const char* fmt = doc["format"] | "";
        if (strcmp(fmt, "nullgarden_world_v1") != 0 || !doc["header"].is<JsonObject>()) {
            free(loaded);
            return false;
        }

        JsonObjectConst hdr = doc["header"].as<JsonObjectConst>();
        loaded->header.flags             = hdr["flags"] | 0;
        loaded->header.world_seed        = hdr["seed"] | 1UL;
        loaded->header.total_cycles      = hdr["total_cycles"] | 0UL;
        loaded->header.active_uptime_sec = hdr["active_uptime_sec"] | 0ULL;
        loaded->header.genesis_epoch_utc = hdr["genesis_epoch_utc"] | 0UL;
        loaded->header.power_cycles      = hdr["power_cycles"] | 1UL;
        loaded->header.bridge_mask       = hdr["bridge_mask"] | 0U;
        loaded->header.time_scale        = hdr["time_scale"] | 1U;
        loaded->header.active_sector     = hdr["active_sector"] | 4U;
        loaded->header.global_era        = hdr["global_era"] | 0U;
        loaded->header.ambient_light     = hdr["ambient_light"] | 128U;
        loaded->header.eclipse_active    = hdr["eclipse_active"] | 0U;
        loaded->header.uplink_active     = hdr["uplink_active"] | 0U;
        loaded->header.last_save_cycle   = hdr["last_save_cycle"] | 0UL;

        if (loaded->header.active_sector >= WORLD_SECTORS) {
            loaded->header.active_sector = 4;
        }

        JsonArrayConst biomes = doc["biomes"].as<JsonArrayConst>();
        JsonArrayConst wx     = doc["weather"].as<JsonArrayConst>();
        JsonArrayConst wxt    = doc["weather_timer"].as<JsonArrayConst>();
        for (uint8_t s = 0; s < WORLD_SECTORS; ++s) {
            uint8_t b = (s < biomes.size()) ? static_cast<uint8_t>(biomes[s] | 0) : 0;
            loaded->sector_biomes[s]  = (b < BIOME_COUNT) ? b : 0;
            loaded->sector_weather[s] = (s < wx.size()) ? static_cast<uint8_t>(wx[s] | 0) : 0;
            loaded->weather_timer[s]  = (s < wxt.size()) ? static_cast<uint8_t>(wxt[s] | 0) : 0;
        }

        JsonArrayConst alc = doc["alchemy_map"].as<JsonArrayConst>();
        for (uint8_t i = 0; i < NUM_ALCHEMY_FORMULAS; ++i) {
            loaded->alchemy_recipe_map[i] = (i < alc.size()) ? static_cast<uint8_t>(alc[i] | i) : i;
        }

        JsonArrayConst hud = doc["hud_erosion"].as<JsonArrayConst>();
        if (hud.size() >= 2) {
            loaded->hud_erosion_timer = hud[0] | 0;
            loaded->hud_erosion_mode  = hud[1] | 0;
        }

        JsonArrayConst asig = doc["active_signal"].as<JsonArrayConst>();
        if (asig.size() >= 5) {
            loaded->active_signal_sector = asig[0] | 0;
            loaded->active_signal_id     = asig[1] | 0;
            loaded->active_signal_x      = asig[2] | 0;
            loaded->active_signal_y      = asig[3] | 0;
            loaded->active_signal_timer  = asig[4] | 0;
        }

        JsonArrayConst trle = doc["tiles_rle"].as<JsonArrayConst>();
        if (trle.size() != WORLD_SECTORS) {
            free(loaded);
            return false;
        }
        for (uint8_t s = 0; s < WORLD_SECTORS; ++s) {
            const char* rle_str = trle[s].as<const char*>();
            if (!decodeSectorTilesRle(rle_str, loaded->tiles[s])) {
                free(loaded);
                return false;
            }
        }
    }

    // Pass 2: Tribes & Cults
    {
        JsonDocument filter;
        filter["tribes"] = true;
        filter["cults"]  = true;

        JsonDocument doc;
        DeserializationError err = deserializeJson(doc, in_json, DeserializationOption::Filter(filter));
        if (err) {
            free(loaded);
            return false;
        }

        JsonArrayConst tribes = doc["tribes"].as<JsonArrayConst>();
        for (JsonObjectConst o : tribes) {
            uint8_t id = o["id"] | 0xFF;
            if (id >= MAX_TRIBES) continue;
            Tribe& tr = loaded->tribes[id];
            tr.active                 = 1;
            tr.id                     = id;
            tr.home_sector            = static_cast<uint8_t>(static_cast<unsigned int>(o["sec"] | 0U) % WORLD_SECTORS);
            tr.era                    = o["era"] | 0;
            tr.governance             = o["gov"] | 0;
            tr.urban_style            = o["urb"] | 0;
            tr.fashion_meme           = o["fm"] | 0;
            tr.fauna_stance           = o["fs"] | 0;
            tr.alpha_id               = o["aid"] | 0;
            tr.alchemy_mask           = o["alc"] | 0;
            tr.failed_alchemy_mask    = o["falc"] | 0;
            tr.lost_alchemy_mask      = o["lalc"] | 0;
            tr.necro_mask             = o["nec"] | 0;
            tr.primary_cult_id        = o["cid"] | 0xFF;
            tr.observer_trust         = o["ot"] | 50;
            tr.observer_fear          = o["of"] | 0;
            tr.observer_dependency    = o["od"] | 0;
            tr.awareness              = o["aw"] | 0;
            tr.observer_archetype     = o["arch"] | 0;
            tr.trade_partner          = o["tp"] | 0xFF;
            tr.overlord_tribe         = o["ovl"] | 0xFF;
            tr.quorum_topic           = o["qt"] | 0;
            tr.quorum_timer           = o["qtm"] | 0;
            tr.quorum_yes             = o["qy"] | 0;
            tr.quorum_no              = o["qn"] | 0;
            tr.population             = o["pop"] | 0;
            tr.color_idx              = o["col"] | id;
            tr.name_seed              = o["ns"] | 0UL;
            tr.petition_code          = o["pc"] | 0;
            tr.petition_arg           = o["pa"] | 0;
            tr.apophenia_head         = static_cast<uint8_t>(static_cast<unsigned int>(o["ah"] | 0U) % APOPHENIA_BUF_LEN);
            tr.last_signal_seen       = o["ls"] | 0xFF;
            tr.last_signal_age        = o["la"] | 0;
            tr.rebellion_meter        = o["reb"] | 0;
            tr.morale_avg             = o["mo"] | 128;
            tr.touch_quarantine_timer = o["tq"] | 0;
            tr.births_total           = o["bt"] | 0;
            tr.deaths_total           = o["dt"] | 0;
            tr.monuments_built        = o["mb"] | 0;
            tr.ritual_sync_count      = o["rs"] | 0;
            tr.smuggle_count          = o["sm"] | 0;
            tr.schism_cooldown        = o["sc"] | 0;

            const char* nm = o["nm"] | "Tribe";
            snprintf(tr.name, sizeof(tr.name), "%s", nm);

            JsonArrayConst dip = o["dip"].as<JsonArrayConst>();
            for (uint8_t d = 0; d < MAX_TRIBES && d < dip.size(); ++d) {
                tr.diplomacy[d] = static_cast<int8_t>(dip[d] | 0);
            }
            JsonArrayConst sig = o["sig"].as<JsonArrayConst>();
            for (uint8_t sg = 0; sg < NUM_SIGNALS && sg < sig.size(); ++sg) {
                tr.signal_dialect[sg] = static_cast<int8_t>(sig[sg] | 0);
            }
            JsonArrayConst stk = o["stk"].as<JsonArrayConst>();
            for (uint8_t k = 0; k < 3 && k < stk.size(); ++k) {
                tr.stockpiles[k] = static_cast<uint16_t>(stk[k] | 0);
            }
            JsonArrayConst at = o["at"].as<JsonArrayConst>();
            for (uint8_t a = 0; a < APOPHENIA_BUF_LEN && a < at.size(); ++a) {
                tr.apophenia_triggers[a] = static_cast<uint8_t>(at[a] | 0);
            }
            JsonArrayConst ao = o["ao"].as<JsonArrayConst>();
            for (uint8_t a = 0; a < APOPHENIA_BUF_LEN && a < ao.size(); ++a) {
                tr.apophenia_outcomes[a] = static_cast<int8_t>(ao[a] | 0);
            }
        }

        JsonArrayConst cults = doc["cults"].as<JsonArrayConst>();
        for (JsonObjectConst o : cults) {
            uint8_t id = o["id"] | 0xFF;
            if (id >= MAX_CULTS) continue;
            Cult& cu = loaded->cults[id];
            cu.id                   = id;
            cu.active               = o["act"] | 1;
            cu.parent_id            = o["pid"] | 0xFF;
            cu.parent_b_id          = o["pbid"] | 0xFF;
            cu.sigil_seed           = o["seed"] | 1UL;
            cu.sigil_seed_b         = o["seedb"] | 0UL;
            cu.founded_cycle        = o["cyc"] | 0UL;
            cu.origin_sector        = static_cast<uint8_t>(static_cast<unsigned int>(o["sec"] | 0U) % WORLD_SECTORS);
            cu.origin_tribe         = o["tr"] | 0;
            cu.origin_x             = static_cast<uint8_t>(static_cast<unsigned int>(o["x"] | 0U) % SECTOR_W);
            cu.origin_y             = static_cast<uint8_t>(static_cast<unsigned int>(o["y"] | 0U) % SECTOR_H);
            cu.cosmology            = o["cos"] | 0;
            cu.ritual               = o["rit"] | 0;
            cu.taboo                = o["tab"] | 0;
            cu.gematria_mod         = o["gm"] | 3;
            if (cu.gematria_mod < 3 || cu.gematria_mod > 9) cu.gematria_mod = 3;
            cu.gematria_rule        = o["gr"] | 0;
            cu.gematria_k           = static_cast<uint8_t>(static_cast<unsigned int>(o["gk"] | 0U) % cu.gematria_mod);
            cu.practice             = o["pr"] | 0;
            cu.eschatology          = o["esc"] | 0;
            cu.origin_trigger       = o["trig"] | 0;
            cu.origin_outcome       = static_cast<int8_t>(o["out"] | 0);
            cu.efficacy             = static_cast<int8_t>(o["eff"] | 0);
            cu.cohesion             = o["coh"] | 50;
            cu.belief_pressure      = o["bp"] | 0;
            cu.doubt                = o["dbt"] | 0;
            cu.eschatology_progress = o["ep"] | 0;
            cu.adherent_count       = o["adh"] | 0;
            cu.mutation_flags       = o["mf"] | 0;
            cu.anchor_sector        = static_cast<uint8_t>(static_cast<unsigned int>(o["as"] | 0U) % WORLD_SECTORS);
            cu.anchor_x             = static_cast<uint8_t>(static_cast<unsigned int>(o["ax"] | 0U) % SECTOR_W);
            cu.anchor_y             = static_cast<uint8_t>(static_cast<unsigned int>(o["ay"] | 0U) % SECTOR_H);
            cu.ritual_count         = o["rc"] | 0;

            const char* nm = o["nm"] | "Order";
            snprintf(cu.name, sizeof(cu.name), "%s", nm);
        }
    }

    // Pass 3: Creatures & MicroFauna
    {
        JsonDocument filter;
        filter["creatures"] = true;
        filter["fauna"]     = true;

        JsonDocument doc;
        DeserializationError err = deserializeJson(doc, in_json, DeserializationOption::Filter(filter));
        if (err) {
            free(loaded);
            return false;
        }

        JsonArrayConst creatures = doc["creatures"].as<JsonArrayConst>();
        uint8_t cidx = 0;
        for (JsonArrayConst a : creatures) {
            if (cidx >= MAX_CREATURES) break;
            if (a.size() < 25) continue;
            uint16_t cid = a[0] | 0;
            if (cid == 0) continue;

            Creature& c   = loaded->creatures[cidx++];
            c.id          = cid;
            c.sector      = static_cast<uint8_t>(static_cast<unsigned int>(a[1] | 0U) % WORLD_SECTORS);
            c.tribe_id    = static_cast<uint8_t>(static_cast<unsigned int>(a[2] | 0U) % MAX_TRIBES);
            c.origin_tribe= static_cast<uint8_t>(static_cast<unsigned int>(a[3] | 0U) % MAX_TRIBES);
            c.x           = static_cast<uint8_t>(static_cast<unsigned int>(a[4] | 0U) % SECTOR_W);
            c.y           = static_cast<uint8_t>(static_cast<unsigned int>(a[5] | 0U) % SECTOR_H);
            c.tx          = static_cast<uint8_t>(static_cast<unsigned int>(a[6] | 0U) % SECTOR_W);
            c.ty          = static_cast<uint8_t>(static_cast<unsigned int>(a[7] | 0U) % SECTOR_H);
            c.energy      = a[8] | 128;
            c.age         = a[9] | 0;
            c.role        = a[10] | 0;
            c.state       = a[11] | 0;

            const char* ghex = a[12].as<const char*>();
            if (ghex != nullptr && strlen(ghex) == 12) {
                for (uint8_t g = 0; g < 6; ++g) {
                    char pair[3] = {ghex[g * 2], ghex[g * 2 + 1], '\0'};
                    c.genes[g] = static_cast<uint8_t>(strtoul(pair, nullptr, 16));
                }
            }

            c.carry_type   = a[13] | 0;
            c.carry_amt    = a[14] | 0;
            c.fashion_meme = a[15] | 0;
            c.cult_id      = a[16] | 0xFF;
            c.cult_devotion= a[17] | 0;
            c.flags        = a[18] | 0;
            c.signal_timer = a[19] | 0;
            c.signal_id    = a[20] | 0;
            c.subspecies   = a[21] | 0;
            c.morale       = a[22] | 128;
            c.anim_offset  = a[23] | 0;
            c.action_timer = a[24] | 0;
        }

        JsonArrayConst fauna = doc["fauna"].as<JsonArrayConst>();
        uint8_t fidx = 0;
        for (JsonArrayConst a : fauna) {
            if (fidx >= MAX_FAUNA) break;
            if (a.size() < 11) continue;

            MicroFauna& f   = loaded->fauna[fidx++];
            f.active        = 1;
            f.sector        = static_cast<uint8_t>(static_cast<unsigned int>(a[0] | 0U) % WORLD_SECTORS);
            f.species       = static_cast<uint8_t>(static_cast<unsigned int>(a[1] | 0U) % 5U);
            f.x             = static_cast<uint8_t>(static_cast<unsigned int>(a[2] | 0U) % SECTOR_W);
            f.y             = static_cast<uint8_t>(static_cast<unsigned int>(a[3] | 0U) % SECTOR_H);
            f.tx            = static_cast<uint8_t>(static_cast<unsigned int>(a[4] | 0U) % SECTOR_W);
            f.ty            = static_cast<uint8_t>(static_cast<unsigned int>(a[5] | 0U) % SECTOR_H);
            f.state         = a[6] | 0;
            f.tamed_tribe_id= a[7] | 0xFF;
            f.energy        = a[8] | 128;
            f.anim_phase    = a[9] | 0;
            f.cooldown      = a[10] | 0;
        }
    }

    // Pass 4: Sector Overlays & Chronicles
    {
        JsonDocument filter;
        filter["overlays"]   = true;
        filter["chronicles"] = true;

        JsonDocument doc;
        DeserializationError err = deserializeJson(doc, in_json, DeserializationOption::Filter(filter));
        if (err) {
            free(loaded);
            return false;
        }

        JsonArrayConst overlays = doc["overlays"].as<JsonArrayConst>();
        for (uint8_t s = 0; s < WORLD_SECTORS && s < overlays.size(); ++s) {
            JsonObjectConst ovo = overlays[s].as<JsonObjectConst>();
            SectorOverlay& ov = loaded->overlays[s];

            JsonArrayConst es = ovo["es"].as<JsonArrayConst>();
            for (uint8_t k = 0; k < 4 && k < es.size(); ++k) {
                JsonArrayConst a = es[k].as<JsonArrayConst>();
                if (a.size() >= 4) {
                    ov.etched[k].active     = 1;
                    ov.etched[k].x          = static_cast<uint8_t>(static_cast<unsigned int>(a[0] | 0U) % SECTOR_W);
                    ov.etched[k].y          = static_cast<uint8_t>(static_cast<unsigned int>(a[1] | 0U) % SECTOR_H);
                    ov.etched[k].cult_id    = a[2] | 0;
                    ov.etched[k].sigil_seed = a[3] | 1UL;
                }
            }

            JsonArrayConst ll = ovo["ll"].as<JsonArrayConst>();
            for (uint8_t k = 0; k < 4 && k < ll.size(); ++k) {
                JsonArrayConst a = ll[k].as<JsonArrayConst>();
                if (a.size() >= 5) {
                    ov.ley_lines[k].active  = 1;
                    ov.ley_lines[k].x1      = static_cast<uint8_t>(static_cast<unsigned int>(a[0] | 0U) % SECTOR_W);
                    ov.ley_lines[k].y1      = static_cast<uint8_t>(static_cast<unsigned int>(a[1] | 0U) % SECTOR_H);
                    ov.ley_lines[k].x2      = static_cast<uint8_t>(static_cast<unsigned int>(a[2] | 0U) % SECTOR_W);
                    ov.ley_lines[k].y2      = static_cast<uint8_t>(static_cast<unsigned int>(a[3] | 0U) % SECTOR_H);
                    ov.ley_lines[k].cult_id = a[4] | 0;
                }
            }

            JsonArrayConst mn = ovo["mn"].as<JsonArrayConst>();
            for (uint8_t k = 0; k < 4 && k < mn.size(); ++k) {
                JsonArrayConst a = mn[k].as<JsonArrayConst>();
                if (a.size() >= 6) {
                    ov.monuments[k].active        = 1;
                    ov.monuments[k].x             = static_cast<uint8_t>(static_cast<unsigned int>(a[0] | 0U) % SECTOR_W);
                    ov.monuments[k].y             = static_cast<uint8_t>(static_cast<unsigned int>(a[1] | 0U) % SECTOR_H);
                    ov.monuments[k].type          = a[2] | 0;
                    ov.monuments[k].tribe_id      = a[3] | 0;
                    ov.monuments[k].subspecies    = a[4] | 0;
                    ov.monuments[k].memorial_seed = a[5] | 0;
                }
            }

            JsonArrayConst cv = ovo["cv"].as<JsonArrayConst>();
            for (uint8_t k = 0; k < 2 && k < cv.size(); ++k) {
                JsonArrayConst a = cv[k].as<JsonArrayConst>();
                if (a.size() >= 3) {
                    ov.caravans[k].active = 1;
                    ov.caravans[k].x      = static_cast<uint8_t>(static_cast<unsigned int>(a[0] | 0U) % SECTOR_W);
                    ov.caravans[k].y      = static_cast<uint8_t>(static_cast<unsigned int>(a[1] | 0U) % SECTOR_H);
                    ov.caravans[k].kind   = a[2] | 0;
                }
            }
        }

        JsonArrayConst chron = doc["chronicles"].as<JsonArrayConst>();
        uint8_t cnt = 0;
        for (JsonArrayConst a : chron) {
            if (cnt >= MAX_CHRONICLES) break;
            if (a.size() < 8) continue;
            ChronicleEvent& ev = loaded->chronicles[cnt++];
            ev.cycle      = a[0] | 0UL;
            ev.sector     = a[1] | 0;
            ev.category   = a[2] | 0;
            ev.event_code = a[3] | 0;
            ev.arg1       = a[4] | 0;
            ev.arg2       = a[5] | 0;
            ev.arg3       = a[6] | 0;
            ev.arg4       = a[7] | 0;
        }
        loaded->chronicle_count = cnt;
        loaded->chronicle_head  = static_cast<uint8_t>(cnt % MAX_CHRONICLES);
    }

    commitLoadedWorld(loaded);
    free(loaded);
    return true;
}

void storageListSlotsJson(String& out_json) {
    out_json = "{\"slots\":[";
    bool first = true;
    if (s_sd_present) {
        scanSlotsDir(SD, kSdSaveDir, "sd", out_json, first);
    }
    if (s_lfs_mounted) {
        scanSlotsDir(LittleFS, kLfsSaveDir, "lfs", out_json, first);
    }
    out_json += "]}";
}

bool storageApplyCustomPaletteJson(const String& in_json) {
    return applyCustomPaletteInternal(in_json, true);
}

void storageExportChroniclesTxt(String& out_txt) {
    ChronicleEvent copy[MAX_CHRONICLES];
    uint8_t head  = 0;
    uint8_t count = 0;
    uint32_t seed = 0;
    uint32_t cyc  = 0;

    {
        WorldLockGuard lock;
        seed  = g_world.header.world_seed;
        cyc   = g_world.header.total_cycles;
        head  = g_world.chronicle_head;
        count = g_world.chronicle_count;
        if (count > MAX_CHRONICLES) count = MAX_CHRONICLES;
        memcpy(copy, g_world.chronicles, sizeof(copy));
    }

    out_txt = "";
    out_txt.reserve(static_cast<size_t>(count) * 96U + 160U);

    char hdr_buf[160];
    snprintf(hdr_buf, sizeof(hdr_buf),
             "NULLGARDEN CHRONICLE ARCHIVE\n"
             "World Seed: 0x%08lX | Cycle: %lu | Entries: %u\n"
             "------------------------------------------------------------\n",
             static_cast<unsigned long>(seed),
             static_cast<unsigned long>(cyc),
             static_cast<unsigned int>(count));
    out_txt += hdr_buf;

    uint8_t start = static_cast<uint8_t>((head + MAX_CHRONICLES - count) % MAX_CHRONICLES);
    char text_buf[128];
    char line_buf[168];

    for (uint8_t i = 0; i < count; ++i) {
        const ChronicleEvent& ev = copy[(start + i) % MAX_CHRONICLES];
        simFormatChronicleLine(ev, text_buf, sizeof(text_buf));
        snprintf(line_buf, sizeof(line_buf), "[C%lu S%u] %s\n",
                 static_cast<unsigned long>(ev.cycle),
                 static_cast<unsigned int>(ev.sector),
                 text_buf);
        out_txt += line_buf;
    }
}
