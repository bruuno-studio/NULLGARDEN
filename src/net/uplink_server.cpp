// NULLGARDEN - Zero-Overhead On-Demand Wi-Fi Uplink, REST & WebSocket Server
// Disabled by default (WIFI_OFF). When enabled, tries STA with 10s AP fallback,
// runs mDNS + one-shot non-blocking NTP, serves /index.html from LittleFS,
// and streams compact 1 Hz WebSocket world snapshots while preserving heap.

#include "sim_api.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <DNSServer.h>
#include <ESPAsyncWebServer.h>
#include <ESPmDNS.h>
#include <LittleFS.h>
#include <SD.h>
#include <WiFi.h>
#include <ctime>

#include "embedded_index_gz.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

namespace {

constexpr const char* kApSsid              = "NULLGARDEN_UPLINK";
constexpr const char* kMdnsHost            = "nullgarden";
constexpr uint32_t    kStaTimeoutMs        = 10000UL;
constexpr uint32_t    kWsPushIntervalMs    = 1000UL;
constexpr uint32_t    kWsImmediateDelayMs  = 80UL;
constexpr uint32_t    kMinHeapForWsBytes   = 90000UL;
constexpr size_t      kMaxJsonBodySmall    = 4096U;
constexpr size_t      kMaxJsonBodyImport   = 65536U;
constexpr time_t      kMinValidEpochUtc    = 1700000000L;

AsyncWebServer* s_server           = nullptr;
AsyncWebSocket* s_ws               = nullptr;
DNSServer*      s_dns              = nullptr;
String          s_ws_buf;

bool            s_sta_connecting   = false;
bool            s_mdns_started     = false;
bool            s_ntp_started      = false;
uint32_t        s_sta_start_ms     = 0;
uint32_t        s_last_ntp_chk_ms  = 0;
uint32_t        s_last_cleanup_ms  = 0;
uint32_t        s_next_ws_push_ms  = 0;

class UplinkWorldLock {
public:
    explicit UplinkWorldLock(TickType_t wait_ticks = pdMS_TO_TICKS(250)) : locked_(false) {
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

    ~UplinkWorldLock() {
        if (locked_ && g_world_mutex != nullptr) {
            xSemaphoreGive(g_world_mutex);
        }
    }

    UplinkWorldLock(const UplinkWorldLock&) = delete;
    UplinkWorldLock& operator=(const UplinkWorldLock&) = delete;

private:
    bool locked_;
};

void scheduleImmediateWsPush() {
    uint32_t soon = millis() + kWsImmediateDelayMs;
    if (static_cast<int32_t>(s_next_ws_push_ms - soon) > 0) {
        s_next_ws_push_ms = soon;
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

uint8_t popcount16(uint16_t v) {
    uint8_t c = 0;
    while (v != 0) {
        v &= static_cast<uint16_t>(v - 1U);
        c++;
    }
    return c;
}

inline uint32_t packTileU32(const Tile& t) {
    return static_cast<uint32_t>(t.terrain_res) |
           (static_cast<uint32_t>(t.bldg_meta) << 8) |
           (static_cast<uint32_t>(t.touch_charge) << 16) |
           (static_cast<uint32_t>(t.variant_owner) << 24);
}

SimCmdType parseCmdType(JsonVariantConst v) {
    if (v.is<int>()) {
        int id = v.as<int>();
        if (id > static_cast<int>(CMD_NONE) && id <= static_cast<int>(CMD_SET_DIPLOMACY)) {
            return static_cast<SimCmdType>(id);
        }
        return CMD_NONE;
    }
    const char* s = v.as<const char*>();
    if (s == nullptr) return CMD_NONE;

    if (strcmp(s, "CMD_SELECT_SECTOR") == 0 || strcmp(s, "select_sector") == 0)         return CMD_SELECT_SECTOR;
    if (strcmp(s, "CMD_TOUCH_TILE") == 0 || strcmp(s, "touch_tile") == 0)               return CMD_TOUCH_TILE;
    if (strcmp(s, "CMD_DROP_RESOURCE") == 0 || strcmp(s, "drop_resource") == 0)         return CMD_DROP_RESOURCE;
    if (strcmp(s, "CMD_EMIT_SIGNAL") == 0 || strcmp(s, "emit_signal") == 0)             return CMD_EMIT_SIGNAL;
    if (strcmp(s, "CMD_TOGGLE_WALL") == 0 || strcmp(s, "toggle_wall") == 0)             return CMD_TOGGLE_WALL;
    if (strcmp(s, "CMD_TOGGLE_BRIDGE") == 0 || strcmp(s, "toggle_bridge") == 0)         return CMD_TOGGLE_BRIDGE;
    if (strcmp(s, "CMD_SET_ENVOY") == 0 || strcmp(s, "set_envoy") == 0)                 return CMD_SET_ENVOY;
    if (strcmp(s, "CMD_RELOCATE_CREATURE") == 0 || strcmp(s, "relocate_creature") == 0) return CMD_RELOCATE_CREATURE;
    if (strcmp(s, "CMD_SPAWN_FAUNA") == 0 || strcmp(s, "spawn_fauna") == 0)             return CMD_SPAWN_FAUNA;
    if (strcmp(s, "CMD_TRIGGER_WEATHER") == 0 || strcmp(s, "trigger_weather") == 0)     return CMD_TRIGGER_WEATHER;
    if (strcmp(s, "CMD_SET_TIME_SCALE") == 0 || strcmp(s, "set_time_scale") == 0)       return CMD_SET_TIME_SCALE;
    if (strcmp(s, "CMD_TOGGLE_UPLINK") == 0 || strcmp(s, "toggle_uplink") == 0)         return CMD_TOGGLE_UPLINK;
    if (strcmp(s, "CMD_FORCE_SLEEP") == 0 || strcmp(s, "force_sleep") == 0)             return CMD_FORCE_SLEEP;
    if (strcmp(s, "CMD_QUICK_SAVE") == 0 || strcmp(s, "quick_save") == 0)               return CMD_QUICK_SAVE;
    if (strcmp(s, "CMD_QUICK_LOAD") == 0 || strcmp(s, "quick_load") == 0)               return CMD_QUICK_LOAD;
    if (strcmp(s, "CMD_NAMED_SAVE") == 0 || strcmp(s, "named_save") == 0)               return CMD_NAMED_SAVE;
    if (strcmp(s, "CMD_NAMED_LOAD") == 0 || strcmp(s, "named_load") == 0)               return CMD_NAMED_LOAD;
    if (strcmp(s, "CMD_NAMED_DELETE") == 0 || strcmp(s, "named_delete") == 0)           return CMD_NAMED_DELETE;
    if (strcmp(s, "CMD_SOFT_RESET") == 0 || strcmp(s, "soft_reset") == 0)               return CMD_SOFT_RESET;
    if (strcmp(s, "CMD_HARD_WIPE") == 0 || strcmp(s, "hard_wipe") == 0)                 return CMD_HARD_WIPE;
    if (strcmp(s, "CMD_START_CALIBRATION") == 0 || strcmp(s, "start_calibration") == 0) return CMD_START_CALIBRATION;
    if (strcmp(s, "CMD_APPLY_CONFIG") == 0 || strcmp(s, "apply_config") == 0)           return CMD_APPLY_CONFIG;
    if (strcmp(s, "CMD_SMITE") == 0 || strcmp(s, "smite") == 0)                         return CMD_SMITE;
    if (strcmp(s, "CMD_SET_DIPLOMACY") == 0 || strcmp(s, "set_diplomacy") == 0)         return CMD_SET_DIPLOMACY;
    return CMD_NONE;
}

bool enqueueCommandFromJson(const char* payload, size_t len) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, payload, len);
    if (err) return false;

    SimCmdType ctype = parseCmdType(doc["cmd"]);
    if (ctype == CMD_NONE) return false;

    SimCommand cmd{};
    cmd.type   = ctype;
    cmd.sector = static_cast<uint8_t>(doc["sec"] | 0);
    cmd.x      = static_cast<uint8_t>(doc["x"] | 0);
    cmd.y      = static_cast<uint8_t>(doc["y"] | 0);
    cmd.arg0   = static_cast<uint8_t>(doc["a0"] | 0);
    cmd.arg1   = static_cast<uint8_t>(doc["a1"] | 0);
    cmd.arg16  = static_cast<uint16_t>(doc["a16"] | 0);
    const char* txt = doc["txt"] | "";
    snprintf(cmd.text, sizeof(cmd.text), "%s", txt);

    if (!simEnqueueCommand(cmd, pdMS_TO_TICKS(50))) {
        return false;
    }
    scheduleImmediateWsPush();
    return true;
}

// Builds the exact snapshot JSON matching the locked contract in include/sim_api.h.
void buildSnapshotJson(String& out) {
    out = "";
    out.reserve(14336);

    UplinkWorldLock lock;

    const WorldHeader& h = g_world.header;
    uint8_t act_s = (h.active_sector < WORLD_SECTORS) ? h.active_sector : 4;

    char buf[384];
    snprintf(buf, sizeof(buf),
             "{\"t\":\"snap\",\"hdr\":{\"seed\":%lu,\"cyc\":%lu,\"up\":%llu,"
             "\"gen\":%lu,\"pwr\":%lu,\"br\":%u,\"spd\":%u,\"act\":%u,"
             "\"era\":%u,\"ldr\":%u,\"ecl\":%u,\"dp\":%u,\"rew\":%lu,\"ext\":%lu,"
             "\"tepoch\":%llu,\"rep\":%d,\"sd\":%s,\"heap\":%lu}",
             static_cast<unsigned long>(h.world_seed),
             static_cast<unsigned long>(h.total_cycles),
             static_cast<unsigned long long>(h.active_uptime_sec),
             static_cast<unsigned long>(h.genesis_epoch_utc),
             static_cast<unsigned long>(h.power_cycles),
             static_cast<unsigned int>(h.bridge_mask),
             static_cast<unsigned int>(h.time_scale),
             static_cast<unsigned int>(act_s),
             static_cast<unsigned int>(h.global_era),
             static_cast<unsigned int>(h.ambient_light),
             static_cast<unsigned int>(h.eclipse_active),
             static_cast<unsigned int>(h.day_phase),
             static_cast<unsigned long>(g_meta.timeline_rewinds),
             static_cast<unsigned long>(g_meta.total_extinctions),
             static_cast<unsigned long long>(g_meta.true_device_epoch_sec),
             static_cast<int>(g_meta.global_observer_reputation),
             g_uplink.sd_present ? "true" : "false",
             static_cast<unsigned long>(ESP.getFreeHeap()));
    out += buf;

    // Precompute per-sector creature populations and dominant tribe presence
    uint8_t sec_pop[WORLD_SECTORS] = {};
    uint8_t sec_tribe_pop[WORLD_SECTORS][MAX_TRIBES] = {};
    for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
        const Creature& c = g_world.creatures[i];
        if (c.id == 0 || c.sector >= WORLD_SECTORS) continue;
        sec_pop[c.sector]++;
        if (c.tribe_id < MAX_TRIBES) {
            sec_tribe_pop[c.sector][c.tribe_id]++;
        }
    }

    // "sec": 9 sector summary objects
    out += ",\"sec\":[";
    for (uint8_t s = 0; s < WORLD_SECTORS; ++s) {
        if (s > 0) out += ',';

        uint16_t bldg_cnt = 0;
        for (uint16_t k = 0; k < SECTOR_TILES; ++k) {
            if (g_world.tiles[s][k].bldgId() != BLDG_NONE) bldg_cnt++;
        }

        // Find dominant active tribe for sector s (home tribe first, else highest local pop)
        uint8_t dom_tr = 0xFF;
        uint8_t best_pop = 0;
        for (uint8_t t = 0; t < MAX_TRIBES; ++t) {
            if (!g_world.tribes[t].active) continue;
            if (g_world.tribes[t].home_sector == s) {
                if (dom_tr == 0xFF || g_world.tribes[t].population > best_pop) {
                    dom_tr = t;
                    best_pop = g_world.tribes[t].population;
                }
            }
        }
        if (dom_tr == 0xFF) {
            for (uint8_t t = 0; t < MAX_TRIBES; ++t) {
                if (!g_world.tribes[t].active) continue;
                if (sec_tribe_pop[s][t] > best_pop) {
                    best_pop = sec_tribe_pop[s][t];
                    dom_tr = t;
                }
            }
        }

        uint8_t  gov     = 0;
        uint8_t  alc     = 0;
        uint8_t  cult_id = 0xFF;
        uint32_t sig     = 0;
        uint8_t  sig_inv = 0;
        uint32_t sig_b   = 0;
        uint8_t  arch    = 0;
        uint8_t  aw      = 0;
        uint8_t  ovl     = 0xFF;
        uint8_t  trd     = 0xFF;

        if (dom_tr < MAX_TRIBES) {
            const Tribe& tr = g_world.tribes[dom_tr];
            gov  = tr.governance;
            alc  = popcount16(tr.alchemy_mask);
            arch = tr.observer_archetype;
            aw   = tr.awareness;
            ovl  = tr.overlord_tribe;
            trd  = tr.trade_partner;
            if (tr.primary_cult_id < MAX_CULTS &&
                g_world.cults[tr.primary_cult_id].active == 1) {
                const Cult& cu = g_world.cults[tr.primary_cult_id];
                cult_id = cu.id;
                sig     = cu.sigil_seed;
                sig_inv = (cu.mutation_flags & 0x01U) ? 1U : 0U;
                sig_b   = cu.sigil_seed_b;
            }
        }

        snprintf(buf, sizeof(buf),
                 "{\"id\":%u,\"bio\":%u,\"wx\":%u,\"pop\":%u,\"bldg\":%u,"
                 "\"tr\":%u,\"gov\":%u,\"alc\":%u,\"cult\":%u,\"sig\":%lu,"
                 "\"sig_inv\":%u,\"sig_b\":%lu,\"arch\":%u,\"aw\":%u,"
                 "\"ovl\":%u,\"trd\":%u}",
                 s, g_world.sector_biomes[s], g_world.sector_weather[s],
                 sec_pop[s], bldg_cnt, dom_tr, gov, alc, cult_id,
                 static_cast<unsigned long>(sig), sig_inv,
                 static_cast<unsigned long>(sig_b), arch, aw, ovl, trd);
        out += buf;
    }

    // "act_sec": detailed tile map, creatures, fauna, and overlays for active sector
    snprintf(buf, sizeof(buf), "],\"act_sec\":{\"id\":%u,\"tiles\":[", act_s);
    out += buf;
    for (uint16_t k = 0; k < SECTOR_TILES; ++k) {
        if (k > 0) out += ',';
        out += String(static_cast<unsigned long>(packTileU32(g_world.tiles[act_s][k])));
    }

    out += "],\"cr\":[";
    bool first = true;
    for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
        const Creature& c = g_world.creatures[i];
        if (c.id == 0 || c.sector != act_s) continue;
        if (!first) out += ',';
        first = false;
        snprintf(buf, sizeof(buf),
                 "{\"id\":%u,\"tr\":%u,\"or\":%u,\"x\":%u,\"y\":%u,\"en\":%u,"
                 "\"age\":%u,\"rl\":%u,\"st\":%u,\"g\":[%u,%u,%u,%u,%u,%u],"
                 "\"ct\":%u,\"ca\":%u,\"fm\":%u,\"ci\":%u,\"cd\":%u,\"fl\":%u,"
                 "\"ss\":%u,\"mo\":%u}",
                 c.id, c.tribe_id, c.origin_tribe, c.x, c.y, c.energy,
                 c.age, c.role, c.state,
                 c.genes[0], c.genes[1], c.genes[2],
                 c.genes[3], c.genes[4], c.genes[5],
                 c.carry_type, c.carry_amt, c.fashion_meme, c.cult_id,
                 c.cult_devotion, c.flags, c.subspecies, c.morale);
        out += buf;
    }

    out += "],\"fn\":[";
    first = true;
    for (uint8_t i = 0; i < MAX_FAUNA; ++i) {
        const MicroFauna& f = g_world.fauna[i];
        if (!f.active || f.sector != act_s) continue;
        if (!first) out += ',';
        first = false;
        snprintf(buf, sizeof(buf),
                 "{\"sp\":%u,\"x\":%u,\"y\":%u,\"st\":%u,\"tr\":%u,\"en\":%u}",
                 f.species, f.x, f.y, f.state, f.tamed_tribe_id, f.energy);
        out += buf;
    }

    const SectorOverlay& ov = g_world.overlays[act_s];
    out += "],\"ov\":{\"es\":[";
    first = true;
    for (uint8_t k = 0; k < 4; ++k) {
        if (!ov.etched[k].active) continue;
        if (!first) out += ',';
        first = false;
        snprintf(buf, sizeof(buf), "{\"x\":%u,\"y\":%u,\"ci\":%u,\"seed\":%lu}",
                 ov.etched[k].x, ov.etched[k].y, ov.etched[k].cult_id,
                 static_cast<unsigned long>(ov.etched[k].sigil_seed));
        out += buf;
    }
    out += "],\"ll\":[";
    first = true;
    for (uint8_t k = 0; k < 4; ++k) {
        if (!ov.ley_lines[k].active) continue;
        if (!first) out += ',';
        first = false;
        snprintf(buf, sizeof(buf),
                 "{\"x1\":%u,\"y1\":%u,\"x2\":%u,\"y2\":%u,\"ci\":%u}",
                 ov.ley_lines[k].x1, ov.ley_lines[k].y1,
                 ov.ley_lines[k].x2, ov.ley_lines[k].y2,
                 ov.ley_lines[k].cult_id);
        out += buf;
    }
    out += "],\"mn\":[";
    first = true;
    for (uint8_t k = 0; k < 4; ++k) {
        if (!ov.monuments[k].active) continue;
        if (!first) out += ',';
        first = false;
        snprintf(buf, sizeof(buf),
                 "{\"x\":%u,\"y\":%u,\"tp\":%u,\"tr\":%u,\"ss\":%u,\"seed\":%u}",
                 ov.monuments[k].x, ov.monuments[k].y, ov.monuments[k].type,
                 ov.monuments[k].tribe_id, ov.monuments[k].subspecies,
                 ov.monuments[k].memorial_seed);
        out += buf;
    }
    out += "],\"cv\":[";
    first = true;
    for (uint8_t k = 0; k < 2; ++k) {
        if (!ov.caravans[k].active) continue;
        if (!first) out += ',';
        first = false;
        snprintf(buf, sizeof(buf), "{\"x\":%u,\"y\":%u,\"k\":%u}",
                 ov.caravans[k].x, ov.caravans[k].y, ov.caravans[k].kind);
        out += buf;
    }
    out += "]}}";

    // "tr": active tribes
    out += ",\"tr\":[";
    first = true;
    for (uint8_t i = 0; i < MAX_TRIBES; ++i) {
        const Tribe& tr = g_world.tribes[i];
        if (!tr.active) continue;
        if (!first) out += ',';
        first = false;

        snprintf(buf, sizeof(buf), "{\"id\":%u,\"nm\":", tr.id);
        out += buf;
        appendJsonEscaped(out, tr.name);

        snprintf(buf, sizeof(buf),
                 ",\"sec\":%u,\"era\":%u,\"gov\":%u,\"urb\":%u,\"fm\":%u,"
                 "\"fs\":%u,\"alc\":%u,\"lost\":%u,\"nec\":%u,\"cid\":%u,\"dip\":[",
                 tr.home_sector, tr.era, tr.governance, tr.urban_style,
                 tr.fashion_meme, tr.fauna_stance, tr.alchemy_mask,
                 tr.lost_alchemy_mask, tr.necro_mask, tr.primary_cult_id);
        out += buf;
        for (uint8_t d = 0; d < MAX_TRIBES; ++d) {
            if (d > 0) out += ',';
            out += String(static_cast<int>(tr.diplomacy[d]));
        }

        snprintf(buf, sizeof(buf),
                 "],\"ot\":%u,\"of\":%u,\"od\":%u,\"aw\":%u,\"arch\":%u,\"sig\":[",
                 tr.observer_trust, tr.observer_fear, tr.observer_dependency,
                 tr.awareness, tr.observer_archetype);
        out += buf;
        for (uint8_t sg = 0; sg < NUM_SIGNALS; ++sg) {
            if (sg > 0) out += ',';
            out += String(static_cast<int>(tr.signal_dialect[sg]));
        }

        snprintf(buf, sizeof(buf),
                 "],\"stk\":[%u,%u,%u],\"tp\":%u,\"ovl\":%u,\"pop\":%u,"
                 "\"col\":%u,\"qt\":%u,\"qy\":%u,\"qn\":%u,\"pet\":%u}",
                 tr.stockpiles[0], tr.stockpiles[1], tr.stockpiles[2],
                 tr.trade_partner, tr.overlord_tribe, tr.population,
                 tr.color_idx, tr.quorum_topic, tr.quorum_yes, tr.quorum_no,
                 tr.petition_code);
        out += buf;
    }

    // "cu": active and extinct-revivable cults
    out += "],\"cu\":[";
    first = true;
    for (uint8_t i = 0; i < MAX_CULTS; ++i) {
        const Cult& cu = g_world.cults[i];
        if (cu.active == 0) continue;
        if (!first) out += ',';
        first = false;

        snprintf(buf, sizeof(buf),
                 "{\"id\":%u,\"act\":%u,\"pid\":%u,\"pbid\":%u,\"seed\":%lu,"
                 "\"seedb\":%lu,\"cyc\":%lu,\"sec\":%u,\"x\":%u,\"y\":%u,"
                 "\"cos\":%u,\"rit\":%u,\"tab\":%u,\"gm\":%u,\"gr\":%u,"
                 "\"gk\":%u,\"pr\":%u,\"esc\":%u,\"trig\":%u,\"out\":%d,"
                 "\"eff\":%d,\"coh\":%u,\"bp\":%u,\"dbt\":%u,\"ep\":%u,"
                 "\"adh\":%u,\"mf\":%u,\"nm\":",
                 cu.id, cu.active, cu.parent_id, cu.parent_b_id,
                 static_cast<unsigned long>(cu.sigil_seed),
                 static_cast<unsigned long>(cu.sigil_seed_b),
                 static_cast<unsigned long>(cu.founded_cycle),
                 cu.origin_sector, cu.origin_x, cu.origin_y,
                 cu.cosmology, cu.ritual, cu.taboo, cu.gematria_mod,
                 cu.gematria_rule, cu.gematria_k, cu.practice, cu.eschatology,
                 cu.origin_trigger, static_cast<int>(cu.origin_outcome),
                 static_cast<int>(cu.efficacy), cu.cohesion, cu.belief_pressure,
                 cu.doubt, cu.eschatology_progress, cu.adherent_count,
                 cu.mutation_flags);
        out += buf;
        appendJsonEscaped(out, cu.name);
        out += '}';
    }

    // "ch": recent chronicles (newest first)
    out += "],\"ch\":[";
    uint8_t count = g_world.chronicle_count;
    if (count > MAX_CHRONICLES) count = MAX_CHRONICLES;
    char ch_txt[128];
    for (uint8_t i = 0; i < count; ++i) {
        uint8_t idx = static_cast<uint8_t>((g_world.chronicle_head + MAX_CHRONICLES - 1U - i) % MAX_CHRONICLES);
        const ChronicleEvent& ev = g_world.chronicles[idx];
        simFormatChronicleLine(ev, ch_txt, sizeof(ch_txt));
        if (i > 0) out += ',';
        snprintf(buf, sizeof(buf), "{\"cyc\":%lu,\"sec\":%u,\"cat\":%u,\"txt\":",
                 static_cast<unsigned long>(ev.cycle), ev.sector, ev.category);
        out += buf;
        appendJsonEscaped(out, ch_txt);
        out += '}';
    }

    // "pets": active tribe petitions
    out += "],\"pets\":[";
    first = true;
    char pet_txt[128];
    for (uint8_t i = 0; i < MAX_TRIBES; ++i) {
        const Tribe& tr = g_world.tribes[i];
        if (!tr.active || tr.petition_code == PET_NONE) continue;
        simBuildPetitionText(tr.id, pet_txt, sizeof(pet_txt));
        if (pet_txt[0] == '\0') continue;
        if (!first) out += ',';
        first = false;
        snprintf(buf, sizeof(buf), "{\"tr\":%u,\"sec\":%u,\"txt\":",
                 tr.id, tr.home_sector);
        out += buf;
        appendJsonEscaped(out, pet_txt);
        out += '}';
    }
    out += "]}";
}

// Multi-packet body accumulator for AsyncWebServer POST endpoints
void accumulateBody(AsyncWebServerRequest* request, uint8_t* data, size_t len,
                    size_t index, size_t total, size_t max_bytes) {
    if (total > max_bytes || (index + len) > max_bytes) {
        if (request->_tempObject != nullptr) {
            delete static_cast<String*>(request->_tempObject);
            request->_tempObject = nullptr;
        }
        return;
    }

    if (index == 0) {
        if (request->_tempObject != nullptr) {
            delete static_cast<String*>(request->_tempObject);
            request->_tempObject = nullptr;
        }
        String* body = new String();
        if (body == nullptr) return;
        body->reserve(total + 1U);
        request->_tempObject = body;
        request->onDisconnect([request]() {
            if (request->_tempObject != nullptr) {
                delete static_cast<String*>(request->_tempObject);
                request->_tempObject = nullptr;
            }
        });
    }

    String* body = static_cast<String*>(request->_tempObject);
    if (body == nullptr || len == 0) return;

    char chunk[257];
    size_t off = 0;
    while (off < len) {
        size_t n = ((len - off) > 256U) ? 256U : (len - off);
        memcpy(chunk, data + off, n);
        chunk[n] = '\0';
        *body += chunk;
        off += n;
    }
}

bool takeAccumulatedBody(AsyncWebServerRequest* request, String& out_body) {
    String* ptr = static_cast<String*>(request->_tempObject);
    request->_tempObject = nullptr;
    if (ptr == nullptr) return false;
    out_body = std::move(*ptr);
    delete ptr;
    return out_body.length() > 0;
}

void onWsEvent(AsyncWebSocket* server, AsyncWebSocketClient* client,
               AwsEventType type, void* arg, uint8_t* data, size_t len) {
    if (type == WS_EVT_CONNECT) {
        g_uplink.ws_clients = static_cast<uint8_t>(server->count());
        scheduleImmediateWsPush();
    } else if (type == WS_EVT_DISCONNECT) {
        g_uplink.ws_clients = static_cast<uint8_t>(server->count());
    } else if (type == WS_EVT_DATA) {
        AwsFrameInfo* info = reinterpret_cast<AwsFrameInfo*>(arg);
        if (info != nullptr && info->final && info->index == 0 &&
            info->len == len && info->opcode == WS_TEXT && len > 0 && len < 512U) {
            enqueueCommandFromJson(reinterpret_cast<const char*>(data), len);
        }
    }
}

void startHttpServer() {
    if (s_server != nullptr) return;

    s_server = new AsyncWebServer(80);
    s_ws     = new AsyncWebSocket("/ws");
    if (s_server == nullptr || s_ws == nullptr) {
        delete s_server;
        delete s_ws;
        s_server = nullptr;
        s_ws     = nullptr;
        return;
    }

    s_ws->onEvent(onWsEvent);
    s_server->addHandler(s_ws);

    // Helper lambda serving the embedded gzipped portal (or optional SD custom override)
    auto servePortal = [](AsyncWebServerRequest* request) {
        if (storageIsSdPresent() && SD.exists("/nullgarden/index.html")) {
            request->send(SD, "/nullgarden/index.html", "text/html; charset=utf-8");
            return;
        }
        AsyncWebServerResponse* res = request->beginResponse(
            200, "text/html; charset=utf-8",
            EMBEDDED_INDEX_HTML_GZ, EMBEDDED_INDEX_HTML_GZ_LEN);
        res->addHeader("Content-Encoding", "gzip");
        res->addHeader("Cache-Control", "no-cache");
        res->addHeader("Access-Control-Allow-Origin", "*");
        request->send(res);
    };

    // GET / and /index.html -> Web Portal
    s_server->on("/", HTTP_GET, servePortal);
    s_server->on("/index.html", HTTP_GET, servePortal);

    // Quick connectivity health probe
    s_server->on("/ping", HTTP_GET, [](AsyncWebServerRequest* request) {
        request->send(200, "text/plain", "NULLGARDEN OK");
    });

    // Captive portal probe redirects so phones auto-open NULLGARDEN on AP join
    auto redirectPortal = [](AsyncWebServerRequest* request) {
        request->redirect("http://192.168.4.1/");
    };
    s_server->on("/generate_204", HTTP_GET, redirectPortal);
    s_server->on("/gen_204", HTTP_GET, redirectPortal);
    s_server->on("/hotspot-detect.html", HTTP_GET, redirectPortal);
    s_server->on("/ncsi.txt", HTTP_GET, redirectPortal);
    s_server->on("/connecttest.txt", HTTP_GET, redirectPortal);
    s_server->on("/fwlink", HTTP_GET, redirectPortal);

    // GET /api/state -> full JSON snapshot
    s_server->on("/api/state", HTTP_GET, [](AsyncWebServerRequest* request) {
        String snap;
        buildSnapshotJson(snap);
        AsyncWebServerResponse* res = request->beginResponse(200, "application/json", snap);
        res->addHeader("Cache-Control", "no-store");
        request->send(res);
    });

    // POST /api/cmd -> enqueue thread-safe SimCommand
    s_server->on(
        "/api/cmd", HTTP_POST,
        [](AsyncWebServerRequest* request) {
            String body;
            if (!takeAccumulatedBody(request, body)) {
                request->send(400, "application/json", "{\"ok\":false,\"err\":\"empty\"}");
                return;
            }
            bool ok = enqueueCommandFromJson(body.c_str(), body.length());
            request->send(ok ? 200 : 400, "application/json",
                          ok ? "{\"ok\":true}" : "{\"ok\":false,\"err\":\"cmd\"}");
        },
        nullptr,
        [](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            accumulateBody(request, data, len, index, total, kMaxJsonBodySmall);
        });

    // GET /api/slots -> save slots from SD + LittleFS
    s_server->on("/api/slots", HTTP_GET, [](AsyncWebServerRequest* request) {
        String json;
        storageListSlotsJson(json);
        AsyncWebServerResponse* res = request->beginResponse(200, "application/json", json);
        res->addHeader("Cache-Control", "no-store");
        request->send(res);
    });

    // POST /api/slots/save -> { "name": "slot1" }
    s_server->on(
        "/api/slots/save", HTTP_POST,
        [](AsyncWebServerRequest* request) {
            String body;
            if (!takeAccumulatedBody(request, body)) {
                request->send(400, "application/json", "{\"ok\":false,\"err\":\"empty\"}");
                return;
            }
            JsonDocument doc;
            if (deserializeJson(doc, body) || !doc["name"].is<const char*>()) {
                request->send(400, "application/json", "{\"ok\":false,\"err\":\"json\"}");
                return;
            }
            bool ok = storageSaveSlot(doc["name"].as<const char*>(), true);
            request->send(ok ? 200 : 400, "application/json",
                          ok ? "{\"ok\":true}" : "{\"ok\":false,\"err\":\"save\"}");
        },
        nullptr,
        [](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            accumulateBody(request, data, len, index, total, kMaxJsonBodySmall);
        });

    // POST /api/slots/load -> { "name": "slot1" }
    s_server->on(
        "/api/slots/load", HTTP_POST,
        [](AsyncWebServerRequest* request) {
            String body;
            if (!takeAccumulatedBody(request, body)) {
                request->send(400, "application/json", "{\"ok\":false,\"err\":\"empty\"}");
                return;
            }
            JsonDocument doc;
            if (deserializeJson(doc, body) || !doc["name"].is<const char*>()) {
                request->send(400, "application/json", "{\"ok\":false,\"err\":\"json\"}");
                return;
            }
            bool ok = storageLoadSlot(doc["name"].as<const char*>());
            if (ok) scheduleImmediateWsPush();
            request->send(ok ? 200 : 404, "application/json",
                          ok ? "{\"ok\":true}" : "{\"ok\":false,\"err\":\"load\"}");
        },
        nullptr,
        [](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            accumulateBody(request, data, len, index, total, kMaxJsonBodySmall);
        });

    // POST /api/slots/rename -> { "old": "a", "new": "b" }
    s_server->on(
        "/api/slots/rename", HTTP_POST,
        [](AsyncWebServerRequest* request) {
            String body;
            if (!takeAccumulatedBody(request, body)) {
                request->send(400, "application/json", "{\"ok\":false,\"err\":\"empty\"}");
                return;
            }
            JsonDocument doc;
            if (deserializeJson(doc, body) ||
                !doc["old"].is<const char*>() || !doc["new"].is<const char*>()) {
                request->send(400, "application/json", "{\"ok\":false,\"err\":\"json\"}");
                return;
            }
            bool ok = storageRenameSlot(doc["old"].as<const char*>(), doc["new"].as<const char*>());
            request->send(ok ? 200 : 400, "application/json",
                          ok ? "{\"ok\":true}" : "{\"ok\":false,\"err\":\"rename\"}");
        },
        nullptr,
        [](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            accumulateBody(request, data, len, index, total, kMaxJsonBodySmall);
        });

    // POST /api/slots/delete -> { "name": "slot1" }
    s_server->on(
        "/api/slots/delete", HTTP_POST,
        [](AsyncWebServerRequest* request) {
            String body;
            if (!takeAccumulatedBody(request, body)) {
                request->send(400, "application/json", "{\"ok\":false,\"err\":\"empty\"}");
                return;
            }
            JsonDocument doc;
            if (deserializeJson(doc, body) || !doc["name"].is<const char*>()) {
                request->send(400, "application/json", "{\"ok\":false,\"err\":\"json\"}");
                return;
            }
            bool ok = storageDeleteSlot(doc["name"].as<const char*>());
            request->send(ok ? 200 : 404, "application/json",
                          ok ? "{\"ok\":true}" : "{\"ok\":false,\"err\":\"delete\"}");
        },
        nullptr,
        [](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            accumulateBody(request, data, len, index, total, kMaxJsonBodySmall);
        });

    // GET /api/export -> downloadable full JSON world save (with _signal_residue)
    s_server->on("/api/export", HTTP_GET, [](AsyncWebServerRequest* request) {
        String out_json;
        if (!storageExportWorldJson(out_json)) {
            request->send(500, "application/json", "{\"ok\":false,\"err\":\"export\"}");
            return;
        }
        AsyncWebServerResponse* res = request->beginResponse(200, "application/json", out_json);
        res->addHeader("Content-Disposition", "attachment; filename=\"nullgarden_save.json\"");
        res->addHeader("Cache-Control", "no-store");
        request->send(res);
    });

    // POST /api/import -> multi-packet JSON world import (triggers Save-Scum Deja Vu if rewind)
    s_server->on(
        "/api/import", HTTP_POST,
        [](AsyncWebServerRequest* request) {
            String body;
            if (!takeAccumulatedBody(request, body)) {
                request->send(400, "application/json", "{\"ok\":false,\"err\":\"empty\"}");
                return;
            }
            bool ok = storageImportWorldJson(body);
            if (ok) scheduleImmediateWsPush();
            request->send(ok ? 200 : 400, "application/json",
                          ok ? "{\"ok\":true}" : "{\"ok\":false,\"err\":\"import\"}");
        },
        nullptr,
        [](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            accumulateBody(request, data, len, index, total, kMaxJsonBodyImport);
        });

    // GET /api/chronicles.txt -> downloadable English chronicle archive
    s_server->on("/api/chronicles.txt", HTTP_GET, [](AsyncWebServerRequest* request) {
        String txt;
        storageExportChroniclesTxt(txt);
        AsyncWebServerResponse* res = request->beginResponse(200, "text/plain; charset=utf-8", txt);
        res->addHeader("Content-Disposition", "attachment; filename=\"nullgarden_chronicles.txt\"");
        res->addHeader("Cache-Control", "no-store");
        request->send(res);
    });

    // POST /api/palette -> custom biome palette override
    s_server->on(
        "/api/palette", HTTP_POST,
        [](AsyncWebServerRequest* request) {
            String body;
            if (!takeAccumulatedBody(request, body)) {
                request->send(400, "application/json", "{\"ok\":false,\"err\":\"empty\"}");
                return;
            }
            bool ok = storageApplyCustomPaletteJson(body);
            request->send(ok ? 200 : 400, "application/json",
                          ok ? "{\"ok\":true}" : "{\"ok\":false,\"err\":\"palette\"}");
        },
        nullptr,
        [](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            accumulateBody(request, data, len, index, total, kMaxJsonBodySmall);
        });

    // GET /api/config -> device settings (password omitted)
    s_server->on("/api/config", HTTP_GET, [](AsyncWebServerRequest* request) {
        String out = "{\"ssid\":";
        appendJsonEscaped(out, g_config.wifi_ssid);
        char buf[80];
        snprintf(buf, sizeof(buf), ",\"idle\":%u,\"bright\":%u,\"inv\":%u}",
                 static_cast<unsigned int>(g_config.idle_timeout_sec),
                 static_cast<unsigned int>(g_config.brightness),
                 static_cast<unsigned int>(g_config.invert_colors));
        out += buf;
        AsyncWebServerResponse* res = request->beginResponse(200, "application/json", out);
        res->addHeader("Cache-Control", "no-store");
        request->send(res);
    });

    // POST /api/config -> update Wi-Fi STA / idle / brightness settings
    s_server->on(
        "/api/config", HTTP_POST,
        [](AsyncWebServerRequest* request) {
            String body;
            if (!takeAccumulatedBody(request, body)) {
                request->send(400, "application/json", "{\"ok\":false,\"err\":\"empty\"}");
                return;
            }
            JsonDocument doc;
            if (deserializeJson(doc, body)) {
                request->send(400, "application/json", "{\"ok\":false,\"err\":\"json\"}");
                return;
            }

            if (doc["ssid"].is<const char*>()) {
                snprintf(g_config.wifi_ssid, sizeof(g_config.wifi_ssid), "%s",
                         doc["ssid"].as<const char*>());
            }
            if (doc["pass"].is<const char*>()) {
                const char* p = doc["pass"].as<const char*>();
                if (p[0] != '\0' || g_config.wifi_ssid[0] == '\0') {
                    snprintf(g_config.wifi_pass, sizeof(g_config.wifi_pass), "%s", p);
                }
            }
            if (doc["idle"].is<int>()) {
                int idle = doc["idle"].as<int>();
                if (idle < 0) idle = 0;
                if (idle > 3600) idle = 3600;
                g_config.idle_timeout_sec = static_cast<uint16_t>(idle);
            }
            if (doc["bright"].is<int>()) {
                int br = doc["bright"].as<int>();
                if (br < 16) br = 16;
                if (br > 255) br = 255;
                g_config.brightness = static_cast<uint8_t>(br);
            }
            if (doc["inv"].is<int>() || doc["inv"].is<bool>()) {
                g_config.invert_colors = doc["inv"].as<bool>() ? 1U : 0U;
            }

            storageSaveConfig();

            SimCommand cmd{};
            cmd.type = CMD_APPLY_CONFIG;
            simEnqueueCommand(cmd, pdMS_TO_TICKS(50));

            request->send(200, "application/json", "{\"ok\":true}");
        },
        nullptr,
        [](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            accumulateBody(request, data, len, index, total, kMaxJsonBodySmall);
        });

    // POST /api/reset -> { "mode": "soft" | "hard" }
    s_server->on(
        "/api/reset", HTTP_POST,
        [](AsyncWebServerRequest* request) {
            String body;
            if (!takeAccumulatedBody(request, body)) {
                request->send(400, "application/json", "{\"ok\":false,\"err\":\"empty\"}");
                return;
            }
            JsonDocument doc;
            if (deserializeJson(doc, body)) {
                request->send(400, "application/json", "{\"ok\":false,\"err\":\"json\"}");
                return;
            }

            const char* mode = doc["mode"] | "soft";
            SimCommand cmd{};
            cmd.type = (strcmp(mode, "hard") == 0) ? CMD_HARD_WIPE : CMD_SOFT_RESET;
            bool ok = simEnqueueCommand(cmd, pdMS_TO_TICKS(50));
            if (ok) scheduleImmediateWsPush();
            request->send(ok ? 200 : 503, "application/json",
                          ok ? "{\"ok\":true}" : "{\"ok\":false,\"err\":\"queue\"}");
        },
        nullptr,
        [](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            accumulateBody(request, data, len, index, total, kMaxJsonBodySmall);
        });

    s_server->onNotFound([](AsyncWebServerRequest* request) {
        if (g_uplink.ap_active && request->method() == HTTP_GET &&
            !request->url().startsWith("/api/")) {
            request->redirect("http://192.168.4.1/");
            return;
        }
        request->send(404, "application/json", "{\"ok\":false,\"err\":\"not_found\"}");
    });

    s_server->begin();
    s_next_ws_push_ms = millis() + kWsPushIntervalMs;
    Serial.printf("[UPLINK] HTTP server listening on http://%s/\n", g_uplink.ip_str);
}

void stopHttpServer() {
    if (s_dns != nullptr) {
        s_dns->stop();
        delete s_dns;
        s_dns = nullptr;
    }
    if (s_server != nullptr) {
        if (s_ws != nullptr) {
            s_ws->closeAll();
            s_ws->cleanupClients();
            s_server->removeHandler(s_ws);
        }
        s_server->end();
        delete s_server;
        s_server = nullptr;
    }
    if (s_ws != nullptr) {
        delete s_ws;
        s_ws = nullptr;
    }
    s_ws_buf = String();
}

void startFallbackAp() {
    s_sta_connecting       = false;
    g_uplink.sta_connected = false;
    g_uplink.ap_active     = true;

    stopHttpServer();

    WiFi.disconnect(true, false);
    WiFi.mode(WIFI_AP);
    WiFi.setSleep(false); // Prevent ESP32 modem-sleep TCP stalls in AP mode

    IPAddress ap_ip(192, 168, 4, 1);
    IPAddress ap_mask(255, 255, 255, 0);
    WiFi.softAPConfig(ap_ip, ap_ip, ap_mask);
    WiFi.softAP(kApSsid, nullptr, 6, 0, 4);
    delay(180); // Allow lwIP AP interface to finish bringing up 192.168.4.1

    IPAddress ip = WiFi.softAPIP();
    snprintf(g_uplink.ssid_str, sizeof(g_uplink.ssid_str), "%s", kApSsid);
    snprintf(g_uplink.ip_str, sizeof(g_uplink.ip_str), "%u.%u.%u.%u",
             ip[0], ip[1], ip[2], ip[3]);

    // Captive portal DNS server so phones/laptops resolve any host straight to 192.168.4.1
    s_dns = new DNSServer();
    if (s_dns != nullptr) {
        s_dns->setErrorReplyCode(DNSReplyCode::NoError);
        s_dns->start(53, "*", ip);
    }

    Serial.printf("[UPLINK] AP started: SSID=%s IP=%s\n", g_uplink.ssid_str, g_uplink.ip_str);
    startHttpServer();
}

} // namespace

// ============================================================================
// Public Wi-Fi Uplink Lifecycle API
// ============================================================================

void uplinkInit() {
    g_uplink.enabled       = false;
    g_uplink.sta_connected = false;
    g_uplink.ap_active     = false;
    g_uplink.ntp_synced    = false;
    g_uplink.ws_clients    = 0;
    g_uplink.ip_str[0]     = '\0';
    g_uplink.ssid_str[0]   = '\0';

    s_sta_connecting = false;
    s_mdns_started   = false;
    s_ntp_started    = false;

    WiFi.persistent(false);
    WiFi.softAPdisconnect(true);
    WiFi.disconnect(true, true);
    WiFi.mode(WIFI_OFF);

    UplinkWorldLock lock;
    g_world.header.uplink_active = 0;
}

void uplinkSetEnabled(bool enable) {
    if (enable == g_uplink.enabled) return;

    if (enable) {
        g_uplink.enabled       = true;
        g_uplink.sta_connected = false;
        g_uplink.ap_active     = false;
        g_uplink.ws_clients    = 0;
        s_sta_connecting       = false;
        s_mdns_started         = false;
        s_ntp_started          = false;

        {
            UplinkWorldLock lock;
            g_world.header.uplink_active = 1;
            for (uint8_t t = 0; t < MAX_TRIBES; ++t) {
                if (g_world.tribes[t].active && g_world.tribes[t].awareness >= 15) {
                    simRecordApophenia(t, TRIG_UPLINK_ACTIVE, 15);
                }
            }
        }

        if (g_config.wifi_ssid[0] != '\0') {
            WiFi.mode(WIFI_STA);
            WiFi.setSleep(false);
            WiFi.setHostname(kMdnsHost);
            WiFi.begin(g_config.wifi_ssid, g_config.wifi_pass);
            s_sta_connecting = true;
            s_sta_start_ms   = millis();
            snprintf(g_uplink.ssid_str, sizeof(g_uplink.ssid_str), "%s", g_config.wifi_ssid);
            snprintf(g_uplink.ip_str, sizeof(g_uplink.ip_str), "CONNECTING...");
        } else {
            startFallbackAp();
        }
    } else {
        stopHttpServer();

        if (s_mdns_started) {
            MDNS.end();
            s_mdns_started = false;
        }

        WiFi.softAPdisconnect(true);
        WiFi.disconnect(true, true);
        WiFi.mode(WIFI_OFF);

        g_uplink.enabled       = false;
        g_uplink.sta_connected = false;
        g_uplink.ap_active     = false;
        g_uplink.ws_clients    = 0;
        g_uplink.ip_str[0]     = '\0';
        g_uplink.ssid_str[0]   = '\0';
        s_sta_connecting       = false;
        s_ntp_started          = false;

        UplinkWorldLock lock;
        g_world.header.uplink_active = 0;
    }
}

bool uplinkIsEnabled() {
    return g_uplink.enabled;
}

void uplinkLoop() {
    if (!g_uplink.enabled) return;

    if (s_dns != nullptr) {
        s_dns->processNextRequest();
    }

    uint32_t now = millis();

    // Non-blocking STA connection monitor with 10-second fallback to AP mode
    if (s_sta_connecting) {
        if (WiFi.status() == WL_CONNECTED) {
            s_sta_connecting       = false;
            g_uplink.sta_connected = true;
            g_uplink.ap_active     = false;

            IPAddress ip = WiFi.localIP();
            snprintf(g_uplink.ssid_str, sizeof(g_uplink.ssid_str), "%s", g_config.wifi_ssid);
            snprintf(g_uplink.ip_str, sizeof(g_uplink.ip_str), "%u.%u.%u.%u",
                     ip[0], ip[1], ip[2], ip[3]);

            if (!s_mdns_started && MDNS.begin(kMdnsHost)) {
                MDNS.addService("http", "tcp", 80);
                s_mdns_started = true;
            }

            // One-shot non-blocking NTP sync
            if (!s_ntp_started) {
                configTime(0, 0, "pool.ntp.org", "time.nist.gov");
                s_ntp_started     = true;
                s_last_ntp_chk_ms = now;
            }

            startHttpServer();
        } else if ((now - s_sta_start_ms) >= kStaTimeoutMs) {
            startFallbackAp();
        }
    } else if (g_uplink.sta_connected && WiFi.status() != WL_CONNECTED) {
        startFallbackAp();
    }

    // One-shot NTP epoch completion & genesis timestamp back-calculation
    if (g_uplink.sta_connected && s_ntp_started && !g_uplink.ntp_synced) {
        if ((now - s_last_ntp_chk_ms) >= 1000UL) {
            s_last_ntp_chk_ms = now;
            time_t now_utc = time(nullptr);
            if (now_utc > kMinValidEpochUtc) {
                g_uplink.ntp_synced = true;
                UplinkWorldLock lock;
                if (g_world.header.genesis_epoch_utc == 0) {
                    uint64_t utc = static_cast<uint64_t>(now_utc);
                    uint64_t up  = g_world.header.active_uptime_sec;
                    g_world.header.genesis_epoch_utc =
                        (utc > up) ? static_cast<uint32_t>(utc - up) : static_cast<uint32_t>(utc);
                }
            }
        }
    }

    // WebSocket client cleanup & 1 Hz compact snapshot broadcast
    if (s_ws != nullptr) {
        if ((now - s_last_cleanup_ms) >= 1000UL) {
            s_last_cleanup_ms = now;
            s_ws->cleanupClients();
            g_uplink.ws_clients = static_cast<uint8_t>(s_ws->count());
        }

        if (static_cast<int32_t>(now - s_next_ws_push_ms) >= 0) {
            s_next_ws_push_ms = now + kWsPushIntervalMs;
            if (s_ws->count() > 0 &&
                s_ws->availableForWriteAll() &&
                ESP.getFreeHeap() > kMinHeapForWsBytes) {
                buildSnapshotJson(s_ws_buf);
                if (s_ws->availableForWriteAll() && ESP.getFreeHeap() > 80000UL) {
                    s_ws->textAll(s_ws_buf.c_str(), s_ws_buf.length());
                }
            }
        }
    }
}
