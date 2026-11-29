// NULLGARDEN - Dual-Core FreeRTOS Entry Point & Global State Orchestration
// Core 0 (SimAndNetTask): Fixed-timestep simulation, command queue, LDR, RGB
//   semaphore, periodic persistence, and optional Wi-Fi Uplink server.
// Core 1 (RenderAndUITask): Resistive touch polling, idle dim/sleep, absence
//   summary computation, 4-corner touch calibration, and 30 FPS DMA rendering.

#include "sim_api.h"
#include <Arduino.h>
#include <esp_system.h>
#include <string.h>

// Internal helper implemented in src/io/hardware_io.cpp
extern void hwTickIdleBacklight();

// ============================================================================
// Shared Global Singletons (declared extern in include/sim_api.h)
// ============================================================================
WorldState            g_world           = {};
NvsMetaState          g_meta            = {};
DeviceConfig          g_config          = {};
TouchCalData          g_touch_cal       = {};
AbsenceSummary        g_absence         = {};
UplinkStatus          g_uplink          = {};
CustomPaletteOverride g_custom_palettes = {};

SemaphoreHandle_t     g_world_mutex     = nullptr;
QueueHandle_t         g_sim_cmd_queue   = nullptr;

static NullGardenLGFX g_tft;

// ============================================================================
// Thread-Safe SimCommand Enqueue Helper
// ============================================================================
bool simEnqueueCommand(const SimCommand& cmd, TickType_t wait_ticks) {
    if (g_sim_cmd_queue == nullptr) {
        return false;
    }
    return xQueueSend(g_sim_cmd_queue, &cmd, wait_ticks) == pdTRUE;
}

// ============================================================================
// Absence Summary Helper ("While You Were Away", threshold >= 1200 real sec)
// ============================================================================
namespace {

constexpr uint32_t ABSENCE_THRESHOLD_SEC = 1200UL;

uint8_t chronicleDramaRank(uint16_t code) {
    switch (code) {
        case EV_ESCHATOLOGY_REACHED: return 9;
        case EV_TRIBE_COLLAPSE:      return 8;
        case EV_REALITY_BLEED:       return 7;
        case EV_CULT_SCHISM:
        case EV_CULT_SYNCRETISM:
        case EV_CULT_FOUNDED:
        case EV_CULT_REVIVED:        return 6;
        case EV_NECRO_UNLOCKED:
        case EV_BRIDGE_BREACH:
        case EV_VASSAL_REBEL:        return 5;
        case EV_ALCHEMY_DISCOVERED:
        case EV_MONUMENT_ERECTED:    return 4;
        case EV_ALCHEMY_BLIGHT:
        case EV_ALCHEMY_LOST:
        case EV_MIMIC_DETECTED:      return 3;
        default:                     return 1;
    }
}

void computeAbsenceSummary(uint64_t sleep_start_uptime_sec, uint32_t sleep_start_cycle) {
    if (g_world_mutex == nullptr) {
        return;
    }
    if (xSemaphoreTake(g_world_mutex, pdMS_TO_TICKS(50)) != pdTRUE) {
        return;
    }

    uint64_t now_uptime = g_world.header.active_uptime_sec;
    uint64_t secs_away_64 = (now_uptime >= sleep_start_uptime_sec)
                                ? (now_uptime - sleep_start_uptime_sec)
                                : 0ULL;
    if (secs_away_64 < ABSENCE_THRESHOLD_SEC) {
        xSemaphoreGive(g_world_mutex);
        return;
    }
    uint32_t secs_away = (secs_away_64 > 0xFFFFFFFFULL)
                             ? 0xFFFFFFFFUL
                             : static_cast<uint32_t>(secs_away_64);

    uint32_t now_cycle = g_world.header.total_cycles;
    uint32_t cycles_passed = (now_cycle >= sleep_start_cycle)
                                 ? (now_cycle - sleep_start_cycle)
                                 : 0UL;

    uint8_t discoveries = 0;
    uint8_t cults       = 0;
    uint8_t crises      = 0;

    bool has_best = false;
    uint8_t best_rank = 0;
    ChronicleEvent best_ev = {};

    uint8_t count = g_world.chronicle_count;
    if (count > MAX_CHRONICLES) {
        count = MAX_CHRONICLES;
    }

    for (uint8_t i = 0; i < count; ++i) {
        const ChronicleEvent& ev = g_world.chronicles[i];
        if (ev.cycle <= sleep_start_cycle) {
            continue;
        }

        switch (ev.event_code) {
            case EV_ALCHEMY_DISCOVERED:
            case EV_NECRO_UNLOCKED:
            case EV_SPECIATION_DRIFT:
            case EV_MONUMENT_ERECTED:
            case EV_LEY_LINE_MANIFEST:
            case EV_SIGNAL_BOUND:
                if (discoveries < 255U) ++discoveries;
                break;

            case EV_CULT_FOUNDED:
            case EV_CULT_SCHISM:
            case EV_CULT_SYNCRETISM:
            case EV_CULT_REVIVED:
                if (cults < 255U) ++cults;
                break;

            case EV_ALCHEMY_BLIGHT:
            case EV_ALCHEMY_LOST:
            case EV_VASSAL_REBEL:
            case EV_TRIBE_COLLAPSE:
            case EV_BRIDGE_BREACH:
            case EV_REALITY_BLEED:
            case EV_ESCHATOLOGY_REACHED:
            case EV_MIMIC_DETECTED:
                if (crises < 255U) ++crises;
                break;

            default:
                break;
        }

        uint8_t rank = chronicleDramaRank(ev.event_code);
        if (!has_best || rank > best_rank || (rank == best_rank && ev.cycle >= best_ev.cycle)) {
            has_best  = true;
            best_rank = rank;
            best_ev   = ev;
        }
    }

    g_absence.real_seconds_away = secs_away;
    g_absence.cycles_passed     = cycles_passed;
    g_absence.new_discoveries   = discoveries;
    g_absence.new_cults         = cults;
    g_absence.wars_or_crises    = crises;

    if (has_best) {
        simFormatChronicleLine(best_ev, g_absence.headline, sizeof(g_absence.headline));
    } else {
        strncpy(g_absence.headline, "The garden endured in quiet equilibrium.", sizeof(g_absence.headline) - 1);
    }
    g_absence.headline[sizeof(g_absence.headline) - 1] = '\0';
    g_absence.pending = true;

    xSemaphoreGive(g_world_mutex);
}

void captureSleepBaseline(uint64_t& out_uptime_sec, uint32_t& out_cycle) {
    if (g_world_mutex != nullptr && xSemaphoreTake(g_world_mutex, pdMS_TO_TICKS(30)) == pdTRUE) {
        out_uptime_sec = g_world.header.active_uptime_sec;
        out_cycle      = g_world.header.total_cycles;
        xSemaphoreGive(g_world_mutex);
    }
}

// ============================================================================
// Core 0 Task: Simulation, Command Queue, LDR, RGB Semaphore, Storage & Uplink
// ============================================================================
void simAndNetTask(void* /*pvParameters*/) {
    uint32_t last_loop_ms         = millis();
    uint32_t last_sec_ms          = last_loop_ms;
    uint32_t sim_accum_ms         = 0;
    uint32_t elapsed_autosave_sec = 0;

    for (;;) {
        uint32_t now_ms = millis();
        uint32_t dt_ms = now_ms - last_loop_ms;
        last_loop_ms = now_ms;
        if (dt_ms > 250UL) {
            dt_ms = 250UL;
        }

        // 1. Drain SimCommand queue under g_world_mutex
        SimCommand cmd;
        uint8_t drained = 0;
        while (drained < 8U && xQueueReceive(g_sim_cmd_queue, &cmd, 0) == pdTRUE) {
            if (xSemaphoreTake(g_world_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
                simProcessCommand(cmd);
                xSemaphoreGive(g_world_mutex);
            }
            ++drained;
        }

        // 2. Fixed-timestep simulation ticks according to time_scale (0/1/4/10)
        uint8_t scale = g_world.header.time_scale;
        if (scale == 0U) {
            sim_accum_ms = 0;
        } else {
            sim_accum_ms += dt_ms * static_cast<uint32_t>(scale);
            if (sim_accum_ms > (SIM_BASE_TICK_MS * 10UL)) {
                sim_accum_ms = SIM_BASE_TICK_MS * 10UL;
            }
            if (sim_accum_ms >= SIM_BASE_TICK_MS) {
                uint8_t max_burst = (scale >= 10U) ? 5U : ((scale >= 4U) ? 3U : 1U);
                if (xSemaphoreTake(g_world_mutex, pdMS_TO_TICKS(20)) == pdTRUE) {
                    uint8_t done = 0;
                    while (sim_accum_ms >= SIM_BASE_TICK_MS && done < max_burst) {
                        simTickWorld();
                        sim_accum_ms -= SIM_BASE_TICK_MS;
                        ++done;
                    }
                    xSemaphoreGive(g_world_mutex);
                }
            }
        }

        // 3. Every 1000 ms real time: chronometer, true device epoch, LDR sampling
        if ((now_ms - last_sec_ms) >= 1000UL) {
            uint32_t sec_delta = (now_ms - last_sec_ms) / 1000UL;
            last_sec_ms += sec_delta * 1000UL;
            if (sec_delta > 60UL) {
                sec_delta = 60UL;
            }
            elapsed_autosave_sec += sec_delta;

            if (xSemaphoreTake(g_world_mutex, pdMS_TO_TICKS(30)) == pdTRUE) {
                g_world.header.active_uptime_sec += sec_delta;
                g_meta.true_device_epoch_sec     += sec_delta;
                hwUpdateLDR();
                xSemaphoreGive(g_world_mutex);
            }
        }

        // 4. Active-LOW rear RGB LED night semaphore
        bool sleeping = hwIsScreenSleeping();
        if (sleeping && hwIsDarkRoom()) {
            if (xSemaphoreTake(g_world_mutex, pdMS_TO_TICKS(5)) == pdTRUE) {
                hwUpdateRgbSemaphore(g_world, true, now_ms);
                xSemaphoreGive(g_world_mutex);
            }
        } else {
            hwUpdateRgbSemaphore(g_world, sleeping, now_ms);
        }

        // 5. Periodic autosave, NVS meta-memory sync, and daily MicroSD snapshot
        if (elapsed_autosave_sec >= AUTOSAVE_SEC) {
            elapsed_autosave_sec = 0;
            storageSaveAutosave();
            storageSaveMeta();
            storageDailySnapshotCheck();
        }

        // 6. Optional Wi-Fi Uplink housekeeping (no-op when uplink is disabled)
        uplinkLoop();

        // Always yield to IDLE0 and network stack
        uint32_t spent_ms = millis() - now_ms;
        uint32_t sleep_ms = (spent_ms < 15UL) ? (15UL - spent_ms) : 5UL;
        vTaskDelay(pdMS_TO_TICKS(sleep_ms));
    }
}

// ============================================================================
// Core 1 Task: Touch Input, Sleep/Wake, Calibration & 30 FPS DMA Rendering
// ============================================================================
void renderAndUITask(void* /*pvParameters*/) {
    bool     was_sleeping            = false;
    bool     swallow_until_release   = false;
    uint64_t sleep_start_uptime_sec  = 0;
    uint32_t sleep_start_cycle       = 0;
    uint8_t  applied_invert          = g_config.invert_colors ? 1U : 0U;
    uint32_t boot_btn_down_ms        = 0;
    bool     boot_btn_handled        = false;

    for (;;) {
        uint32_t frame_start_ms = millis();

        // Physical BOOT button (GPIO 0):
        //   - Short press (< 650 ms): Launch 4-corner Touch Calibration immediately
        //   - Long hold (>= 900 ms):  Cycle display driver/inversion profile live
        if (digitalRead(PIN_BOOT_BTN) == LOW) {
            if (boot_btn_down_ms == 0) {
                boot_btn_down_ms = frame_start_ms;
            } else if (!boot_btn_handled && (frame_start_ms - boot_btn_down_ms) >= 900UL) {
                boot_btn_handled = true;
                hwRegisterActivity();
                if (hwIsScreenSleeping()) {
                    hwSetScreenSleep(false);
                }
                g_config.display_profile = static_cast<uint8_t>((g_config.display_profile + 1U) % DISP_PROF_COUNT);
                bool rec_invert = false;
                g_tft.initWithProfile(g_config.display_profile, rec_invert);
                g_config.invert_colors = rec_invert ? 1U : 0U;
                applied_invert = g_config.invert_colors;
                storageSaveConfig();
                char msg[32];
                snprintf(msg, sizeof(msg), "DISP: %s", g_tft.activeDriverName());
                gfxShowToast(msg, 2500);
                Serial.printf("[TFT] Switched profile=%u (%s) invert=%u\n",
                              static_cast<unsigned>(g_config.display_profile),
                              g_tft.activeDriverName(),
                              static_cast<unsigned>(g_config.invert_colors));
            }
        } else {
            if (boot_btn_down_ms != 0 && !boot_btn_handled) {
                uint32_t held_ms = frame_start_ms - boot_btn_down_ms;
                if (held_ms >= 50UL && held_ms < 650UL) {
                    hwRegisterActivity();
                    if (hwIsScreenSleeping()) {
                        hwSetScreenSleep(false);
                    }
                    gfxTriggerCalibrationRequest();
                }
            }
            boot_btn_down_ms = 0;
            boot_btn_handled = false;
        }

        // Apply runtime display color inversion changes safely on Core 1
        uint8_t want_invert = g_config.invert_colors ? 1U : 0U;
        if (want_invert != applied_invert) {
            applied_invert = want_invert;
            g_tft.invertDisplay(applied_invert != 0U);
        }

        TouchPoint pt = hwPollTouch();
        bool sleeping = hwIsScreenSleeping();

        // Detect sleep entry triggered externally (e.g. CMD_FORCE_SLEEP)
        if (!was_sleeping && sleeping) {
            captureSleepBaseline(sleep_start_uptime_sec, sleep_start_cycle);
            was_sleeping = true;
        }

        if (sleeping) {
            if (pt.pressed) {
                hwSetScreenSleep(false);
                computeAbsenceSummary(sleep_start_uptime_sec, sleep_start_cycle);
                was_sleeping = false;
                swallow_until_release = true; // Swallow wake tap
            } else {
                vTaskDelay(pdMS_TO_TICKS(50));
                continue;
            }
        } else if (was_sleeping) {
            // Woken externally (e.g. CMD_FORCE_SLEEP wake from Web Portal)
            computeAbsenceSummary(sleep_start_uptime_sec, sleep_start_cycle);
            was_sleeping = false;
        }

        // Handle touch input while awake
        if (swallow_until_release) {
            if (!pt.pressed) {
                swallow_until_release = false;
            } else {
                hwRegisterActivity();
            }
        } else {
            if (pt.pressed) {
                hwRegisterActivity();
            }
            gfxHandleTouch(pt);
        }

        // Interactive 4-corner touch calibration request
        if (gfxConsumeCalibrationRequest()) {
            hwRunTouchCalibration(g_tft);
            swallow_until_release = true;
        }

        // Smooth idle dimming in final 15s and automatic screen sleep
        hwTickIdleBacklight();
        if (hwIsScreenSleeping()) {
            captureSleepBaseline(sleep_start_uptime_sec, sleep_start_cycle);
            was_sleeping = true;
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }

        // Render frame at ~30 FPS
        gfxRenderFrame(g_tft);

        uint32_t frame_ms = millis() - frame_start_ms;
        uint32_t delay_ms = (frame_ms < RENDER_TARGET_MS) ? (RENDER_TARGET_MS - frame_ms) : 2UL;
        vTaskDelay(pdMS_TO_TICKS(delay_ms));
    }
}

} // namespace

// ============================================================================
// Arduino Entry Points
// ============================================================================
void setup() {
    Serial.begin(115200);
    delay(60);
    Serial.println("\n[NULLGARDEN] Booting...");

    g_world_mutex   = xSemaphoreCreateMutex();
    g_sim_cmd_queue = xQueueCreate(32, sizeof(SimCommand));

    // Populate safe config defaults prior to loading persisted NVS config
    g_config.idle_timeout_sec = DEFAULT_IDLE_SEC;
    g_config.brightness       = 220;
    g_config.invert_colors    = 0U;
    g_config.display_profile  = DISP_PROF_AUTO;

    // 1. Hardware init (backlight stays OFF until display finishes SWRESET + init + clear)
    hwInit();

    // 2. Fast NVS config/meta load before display setup
    storageLoadConfig();
    storageLoadTouchCal();
    storageLoadMeta();
    if (g_config.brightness < 16U) {
        g_config.brightness = 220U;
    }

    // 3. Single clean display init with SWRESET + 0x04/0xD3 controller auto-detection
    bool rec_invert = false;
    g_tft.initWithProfile(g_config.display_profile, rec_invert);
    if (g_config.display_profile == DISP_PROF_AUTO) {
        g_config.invert_colors = rec_invert ? 1U : 0U;
    }
    g_tft.invertDisplay(g_config.invert_colors != 0U);
    gfxInit(g_tft);

    Serial.printf("[TFT] Probe 0x04=0x%08lX 0xD3=0x%08lX -> %s (invert=%u)\n",
                  static_cast<unsigned long>(g_tft.lastId04()),
                  static_cast<unsigned long>(g_tft.lastIdD3()),
                  g_tft.activeDriverName(),
                  static_cast<unsigned>(g_config.invert_colors));

    // Show clean dark boot splash while LittleFS/SD mount, THEN turn backlight ON
    g_tft.fillScreen(0x0000);
    g_tft.setTextDatum(lgfx::middle_center);
    g_tft.setTextSize(2);
    g_tft.setTextColor(0x07FF, 0x0000);
    g_tft.drawString("NULLGARDEN", TFT_SCREEN_W / 2, 96);
    g_tft.setTextSize(1);
    g_tft.setTextColor(0xAD55, 0x0000);
    char drv_line[48];
    snprintf(drv_line, sizeof(drv_line), "DISPLAY: %s  |  BOOTING...", g_tft.activeDriverName());
    g_tft.drawString(drv_line, TFT_SCREEN_W / 2, 126);
    g_tft.drawString("BOOT: TAP=TOUCH CAL | HOLD 1s=DISPLAY", TFT_SCREEN_W / 2, 146);
    hwSetBacklight(g_config.brightness);

    // 4. Mount LittleFS + MicroSD and restore or initialize world
    storageInit();
    Serial.printf("[STORAGE] SD=%s FreeHeap=%lu\n",
                  storageIsSdPresent() ? "OK" : "NONE",
                  static_cast<unsigned long>(ESP.getFreeHeap()));

    if (!storageLoadAutosave()) {
        simInitNewWorld(esp_random(), true);
        Serial.println("[SIM] New 9-sector universe initialized.");
    } else {
        Serial.printf("[SIM] Restored universe at cycle %lu.\n",
                      static_cast<unsigned long>(g_world.header.total_cycles));
    }

    g_world.header.power_cycles++;
    hwUpdateLDR();
    storageSaveAutosave();

    // Strictly OFF by default until user enables via on-device SYS menu
    uplinkInit();

    Serial.printf("[NULLGARDEN] Ready. FreeHeap=%lu\n",
                  static_cast<unsigned long>(ESP.getFreeHeap()));

    xTaskCreatePinnedToCore(
        simAndNetTask,
        "SimAndNet",
        10240,
        nullptr,
        1,
        nullptr,
        CORE_SIM_NET
    );

    xTaskCreatePinnedToCore(
        renderAndUITask,
        "RenderAndUI",
        8192,
        nullptr,
        2,
        nullptr,
        CORE_RENDER_UI
    );
}

void loop() {
    vTaskDelay(pdMS_TO_TICKS(1000));
}
