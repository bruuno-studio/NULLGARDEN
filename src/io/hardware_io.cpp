// NULLGARDEN - CYD (ESP32-2432S028) Hardware Abstraction & Power Management
// Handles LEDC PWM backlight, idle smooth dimming & sleep, LDR ambient light
// sensing, active-LOW rear RGB LED night semaphore, and bit-banged XPT2046
// resistive touch with 4-corner interactive calibration.

#include "sim_api.h"
#include <Arduino.h>
#include <stdio.h>

namespace {

// ============================================================================
// Constants
// ============================================================================
constexpr uint8_t  DEFAULT_BACKLIGHT_LVL = 220;
constexpr uint8_t  MIN_AWAKE_BACKLIGHT   = 16;
constexpr uint8_t  MIN_DIM_BACKLIGHT     = 8;
constexpr uint32_t DIM_WINDOW_SEC        = 15;

constexpr uint8_t  LDR_AVG_SAMPLES       = 16;
constexpr uint8_t  LDR_DARK_ENTER        = 48;
constexpr uint8_t  LDR_DARK_EXIT         = 64;

constexpr uint16_t TOUCH_DEFAULT_X_MIN   = 280;
constexpr uint16_t TOUCH_DEFAULT_X_MAX   = 3850;
constexpr uint16_t TOUCH_DEFAULT_Y_MIN   = 280;
constexpr uint16_t TOUCH_DEFAULT_Y_MAX   = 3800;
constexpr int32_t  TOUCH_Z_MIN_PRESS     = 220;
constexpr uint16_t TOUCH_Z1_MIN_RAW      = 25;
constexpr uint16_t TOUCH_SPREAD_MAX      = 420;
constexpr uint32_t TOUCH_RELEASE_HOLD_MS = 45;
constexpr uint32_t TOUCH_REPRESS_LOCK_MS = 55;

// XPT2046 commands with PD0=1 (keep VREF on during burst) + 0xD0 power-down terminator
constexpr uint8_t  XPT_CMD_Z1            = 0xB1;
constexpr uint8_t  XPT_CMD_Z2            = 0xC1;
constexpr uint8_t  XPT_CMD_X             = 0xD1;
constexpr uint8_t  XPT_CMD_Y             = 0x91;
constexpr uint8_t  XPT_CMD_SLEEP         = 0xD0;

// Explicit RGB565 colors for LovyanGFX calibration UI
constexpr uint16_t CAL_COL_BG            = 0x0000;
constexpr uint16_t CAL_COL_WHITE         = 0xFFFF;
constexpr uint16_t CAL_COL_CYAN          = 0x07FF;
constexpr uint16_t CAL_COL_GREEN         = 0x07E0;
constexpr uint16_t CAL_COL_AMBER         = 0xFD20;
constexpr uint16_t CAL_COL_RED           = 0xF800;
constexpr uint16_t CAL_COL_MUTED         = 0x7BEF;

// ============================================================================
// Module State (Zero Dynamic Allocation)
// ============================================================================
volatile uint8_t  s_user_backlight       = DEFAULT_BACKLIGHT_LVL;
volatile uint8_t  s_applied_backlight    = DEFAULT_BACKLIGHT_LVL;
volatile bool     s_screen_sleeping      = false;
volatile uint32_t s_last_activity_ms     = 0;
uint8_t           s_last_cfg_brightness  = 0;

uint16_t          s_ldr_ring[LDR_AVG_SAMPLES] = {};
uint32_t          s_ldr_sum              = 0;
uint8_t           s_ldr_head             = 0;
uint8_t           s_ldr_fast_dark_streak = 0;
uint8_t           s_ldr_fast_lit_streak  = 0;
volatile uint8_t  s_ambient_light        = 180;
volatile bool     s_dark_room            = false;

uint8_t           s_rgb_last_r           = 0xFF;
uint8_t           s_rgb_last_g           = 0xFF;
uint8_t           s_rgb_last_b           = 0xFF;
bool              s_rgb_ready            = false;

// Touch debounce state
bool              s_touch_active         = false;
int16_t           s_touch_last_x         = 0;
int16_t           s_touch_last_y         = 0;
uint16_t          s_touch_last_rx        = 0;
uint16_t          s_touch_last_ry        = 0;
uint32_t          s_touch_last_down_ms   = 0;
uint32_t          s_touch_last_up_ms     = 0;

// ============================================================================
// Internal Helpers
// ============================================================================
inline int32_t i32Abs(int32_t v) {
    return (v < 0) ? -v : v;
}

inline uint8_t clampAwakeBrightness(uint8_t level) {
    return (level < MIN_AWAKE_BACKLIGHT) ? MIN_AWAKE_BACKLIGHT : level;
}

inline void writeBacklightPwm(uint8_t duty) {
    if (s_applied_backlight != duty) {
        s_applied_backlight = duty;
        ledcWrite(LEDC_CH_BL, duty);
    }
}

inline uint8_t mapLdr12To8(uint16_t adc12) {
    if (adc12 > 4095U) {
        adc12 = 4095U;
    }
    if constexpr (LDR_BRIGHT_IS_LOW) {
        return static_cast<uint8_t>((4095U - adc12) >> 4);
    } else {
        return static_cast<uint8_t>(adc12 >> 4);
    }
}

inline uint16_t readLdrOversampled() {
    uint32_t acc = 0;
    for (uint8_t i = 0; i < 4; ++i) {
        acc += static_cast<uint32_t>(analogRead(PIN_LDR));
    }
    return static_cast<uint16_t>(acc >> 2);
}

inline void pushLdrSample(uint16_t sample) {
    s_ldr_sum -= s_ldr_ring[s_ldr_head];
    s_ldr_ring[s_ldr_head] = sample;
    s_ldr_sum += sample;
    s_ldr_head = static_cast<uint8_t>((s_ldr_head + 1U) & (LDR_AVG_SAMPLES - 1U));
}

inline void sort5(uint16_t v[5]) {
    for (uint8_t i = 1; i < 5; ++i) {
        uint16_t key = v[i];
        int8_t j = static_cast<int8_t>(i) - 1;
        while (j >= 0 && v[j] > key) {
            v[j + 1] = v[j];
            --j;
        }
        v[j + 1] = key;
    }
}

uint16_t xptTransfer12(uint8_t cmd) {
    for (uint8_t bit = 0; bit < 8; ++bit) {
        digitalWrite(PIN_TOUCH_MOSI, (cmd & 0x80U) ? HIGH : LOW);
        cmd <<= 1;
        delayMicroseconds(2);
        digitalWrite(PIN_TOUCH_CLK, HIGH);
        delayMicroseconds(2);
        digitalWrite(PIN_TOUCH_CLK, LOW);
    }
    digitalWrite(PIN_TOUCH_MOSI, LOW);

    // 16 clocks after command: clock 9 is BUSY, clocks 10..21 are B11..B0,
    // clocks 22..24 are trailing zeros -> shift right by 3 for 12-bit value.
    uint16_t raw16 = 0;
    for (uint8_t bit = 0; bit < 16; ++bit) {
        raw16 <<= 1;
        delayMicroseconds(2);
        digitalWrite(PIN_TOUCH_CLK, HIGH);
        delayMicroseconds(2);
        if (digitalRead(PIN_TOUCH_MISO) == HIGH) {
            raw16 |= 1U;
        }
        digitalWrite(PIN_TOUCH_CLK, LOW);
    }
    return static_cast<uint16_t>((raw16 >> 3) & 0x0FFFU);
}

void mapRawToScreen(uint16_t raw_x, uint16_t raw_y, int16_t& out_x, int16_t& out_y) {
    uint16_t x_min = TOUCH_DEFAULT_X_MIN;
    uint16_t x_max = TOUCH_DEFAULT_X_MAX;
    uint16_t y_min = TOUCH_DEFAULT_Y_MIN;
    uint16_t y_max = TOUCH_DEFAULT_Y_MAX;
    uint8_t  swap  = 0;

    if (g_touch_cal.valid != 0) {
        int32_t span_x = static_cast<int32_t>(g_touch_cal.x_max) - static_cast<int32_t>(g_touch_cal.x_min);
        int32_t span_y = static_cast<int32_t>(g_touch_cal.y_max) - static_cast<int32_t>(g_touch_cal.y_min);
        if (i32Abs(span_x) >= 200 && i32Abs(span_y) >= 200) {
            x_min = g_touch_cal.x_min;
            x_max = g_touch_cal.x_max;
            y_min = g_touch_cal.y_min;
            y_max = g_touch_cal.y_max;
            swap  = g_touch_cal.swap_xy;
        }
    }

    int32_t rx = swap ? static_cast<int32_t>(raw_y) : static_cast<int32_t>(raw_x);
    int32_t ry = swap ? static_cast<int32_t>(raw_x) : static_cast<int32_t>(raw_y);
    int32_t dx = static_cast<int32_t>(x_max) - static_cast<int32_t>(x_min);
    int32_t dy = static_cast<int32_t>(y_max) - static_cast<int32_t>(y_min);

    int32_t sx = ((rx - static_cast<int32_t>(x_min)) * (TFT_SCREEN_W - 1)) / dx;
    int32_t sy = ((ry - static_cast<int32_t>(y_min)) * (TFT_SCREEN_H - 1)) / dy;

    if (sx < 0) sx = 0;
    if (sx >= TFT_SCREEN_W) sx = TFT_SCREEN_W - 1;
    if (sy < 0) sy = 0;
    if (sy >= TFT_SCREEN_H) sy = TFT_SCREEN_H - 1;

    out_x = static_cast<int16_t>(sx);
    out_y = static_cast<int16_t>(sy);
}

void drawCalibrationTarget(NullGardenLGFX& tft, int16_t cx, int16_t cy,
                           uint8_t step_idx, const char* corner_name, bool confirmed) {
    tft.fillScreen(CAL_COL_BG);
    tft.setTextDatum(lgfx::middle_center);
    tft.setTextSize(1);
    tft.setTextColor(CAL_COL_CYAN, CAL_COL_BG);
    tft.drawString("TOUCH CALIBRATION", TFT_SCREEN_W / 2, 86);

    char prompt[36];
    snprintf(prompt, sizeof(prompt), "TAP %s (%u/4)", corner_name, static_cast<unsigned>(step_idx + 1U));
    tft.setTextColor(CAL_COL_WHITE, CAL_COL_BG);
    tft.drawString(prompt, TFT_SCREEN_W / 2, 112);

    tft.setTextColor(CAL_COL_MUTED, CAL_COL_BG);
    tft.drawString("HOLD STEADY ON CROSSHAIR", TFT_SCREEN_W / 2, 134);
    tft.drawString("20s TIMEOUT CANCELS", TFT_SCREEN_W / 2, 154);

    uint16_t ring_col = confirmed ? CAL_COL_GREEN : CAL_COL_CYAN;
    uint16_t line_col = confirmed ? CAL_COL_GREEN : CAL_COL_WHITE;
    uint16_t dot_col  = confirmed ? CAL_COL_GREEN : CAL_COL_AMBER;

    tft.drawCircle(cx, cy, 9, ring_col);
    tft.drawFastHLine(cx - 13, cy, 27, line_col);
    tft.drawFastVLine(cx, cy - 13, 27, line_col);
    tft.fillRect(cx - 1, cy - 1, 3, 3, dot_col);
}

bool waitTouchRelease(uint32_t max_wait_ms) {
    uint32_t start_ms = millis();
    uint32_t free_since = 0;
    uint16_t rx = 0, ry = 0;
    while ((millis() - start_ms) < max_wait_ms) {
        if (!hwReadRawTouch(rx, ry)) {
            if (free_since == 0) {
                free_since = millis();
            } else if ((millis() - free_since) >= 100UL) {
                return true;
            }
        } else {
            free_since = 0;
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    return false;
}

} // namespace

// ============================================================================
// Public Hardware API (declared in include/sim_api.h)
// ============================================================================
void hwInit() {
    // 1. TFT Backlight LEDC PWM (kept OFF until display finishes init + clear)
    ledcSetup(LEDC_CH_BL, LEDC_PWM_FREQ, LEDC_PWM_BITS);
    ledcAttachPin(PIN_TFT_BL, LEDC_CH_BL);
    s_user_backlight = DEFAULT_BACKLIGHT_LVL;
    s_applied_backlight = 0;
    s_screen_sleeping = false;
    s_last_activity_ms = millis();
    ledcWrite(LEDC_CH_BL, 0);

    // Physical BOOT button (active LOW) for optional live display profile cycling
    pinMode(PIN_BOOT_BTN, INPUT_PULLUP);

    // 2. Active-LOW Rear RGB LED LEDC PWM (initialized strictly OFF)
    ledcSetup(LEDC_CH_RGB_R, LEDC_PWM_FREQ, LEDC_PWM_BITS);
    ledcSetup(LEDC_CH_RGB_G, LEDC_PWM_FREQ, LEDC_PWM_BITS);
    ledcSetup(LEDC_CH_RGB_B, LEDC_PWM_FREQ, LEDC_PWM_BITS);
    ledcAttachPin(PIN_RGB_R, LEDC_CH_RGB_R);
    ledcAttachPin(PIN_RGB_G, LEDC_CH_RGB_G);
    ledcAttachPin(PIN_RGB_B, LEDC_CH_RGB_B);
    s_rgb_ready = false;
    hwSetRgbLed(0, 0, 0);

    // 3. Ambient Light Sensor (LDR on ADC1_CH6, GPIO 34 input-only)
    pinMode(PIN_LDR, INPUT);
    analogReadResolution(12);
    analogSetAttenuation(ADC_11db);
    analogSetPinAttenuation(PIN_LDR, ADC_11db);

    s_ldr_sum = 0;
    s_ldr_head = 0;
    for (uint8_t i = 0; i < LDR_AVG_SAMPLES; ++i) {
        uint16_t s = readLdrOversampled();
        s_ldr_ring[i] = s;
        s_ldr_sum += s;
    }
    uint8_t initial_lux = mapLdr12To8(static_cast<uint16_t>(s_ldr_sum / LDR_AVG_SAMPLES));
    s_ambient_light = initial_lux;
    s_dark_room = (initial_lux < LDR_DARK_ENTER);

    // 4. Bit-banged XPT2046 Resistive Touch Bus
    // Note: GPIO 36 (IRQ) and GPIO 39 (MISO) are input-only without internal pull-ups.
    pinMode(PIN_TOUCH_CLK,  OUTPUT);
    pinMode(PIN_TOUCH_MOSI, OUTPUT);
    pinMode(PIN_TOUCH_CS,   OUTPUT);
    pinMode(PIN_TOUCH_MISO, INPUT);
    pinMode(PIN_TOUCH_IRQ,  INPUT);

    digitalWrite(PIN_TOUCH_CS,   HIGH);
    digitalWrite(PIN_TOUCH_CLK,  LOW);
    digitalWrite(PIN_TOUCH_MOSI, LOW);
}

void hwSetBacklight(uint8_t level) {
    if (level > 0) {
        s_user_backlight = clampAwakeBrightness(level);
    }
    if (!s_screen_sleeping) {
        writeBacklightPwm(level);
    }
}

uint8_t hwGetBacklight() {
    return s_applied_backlight;
}

void hwSetScreenSleep(bool sleep_now) {
    if (sleep_now) {
        s_screen_sleeping = true;
        writeBacklightPwm(0);
    } else {
        s_screen_sleeping = false;
        s_last_activity_ms = millis();
        uint8_t target = clampAwakeBrightness(s_user_backlight);
        writeBacklightPwm(target);
    }
}

bool hwIsScreenSleeping() {
    return s_screen_sleeping;
}

void hwRegisterActivity() {
    s_last_activity_ms = millis();
    if (!s_screen_sleeping) {
        uint8_t target = clampAwakeBrightness(s_user_backlight);
        writeBacklightPwm(target);
    }
}

uint32_t hwGetIdleSeconds() {
    uint32_t now_ms = millis();
    uint32_t last_ms = s_last_activity_ms;
    return (now_ms - last_ms) / 1000UL;
}

// Called every frame on Core 1 while awake to sync config brightness,
// smoothly dim down to 20% over the final 15s before idle timeout, and
// enter full sleep (backlight 0) once the idle timeout expires.
void hwTickIdleBacklight() {
    if (s_screen_sleeping) {
        return;
    }

    if (g_config.brightness >= MIN_AWAKE_BACKLIGHT && g_config.brightness != s_last_cfg_brightness) {
        s_last_cfg_brightness = g_config.brightness;
        s_user_backlight = g_config.brightness;
    }

    uint8_t base = clampAwakeBrightness(s_user_backlight);
    uint16_t timeout_sec = g_config.idle_timeout_sec;
    if (timeout_sec == 0) {
        writeBacklightPwm(base);
        return;
    }

    uint32_t timeout_ms = static_cast<uint32_t>(timeout_sec) * 1000UL;
    uint32_t dim_window_ms = DIM_WINDOW_SEC * 1000UL;
    if (dim_window_ms > (timeout_ms / 2UL)) {
        dim_window_ms = timeout_ms / 2UL;
    }
    uint32_t dim_start_ms = timeout_ms - dim_window_ms;
    uint32_t idle_ms = millis() - s_last_activity_ms;

    if (idle_ms >= timeout_ms) {
        hwSetScreenSleep(true);
        return;
    }

    if (dim_window_ms > 0 && idle_ms >= dim_start_ms) {
        uint32_t elapsed = idle_ms - dim_start_ms;
        uint8_t dim_floor = static_cast<uint8_t>(base / 5U); // 20%
        if (dim_floor < MIN_DIM_BACKLIGHT) {
            dim_floor = MIN_DIM_BACKLIGHT;
        }
        if (dim_floor > base) {
            dim_floor = base;
        }
        uint8_t delta = static_cast<uint8_t>(base - dim_floor);
        uint8_t level = static_cast<uint8_t>(base - ((static_cast<uint32_t>(delta) * elapsed) / dim_window_ms));
        writeBacklightPwm(level);
    } else {
        writeBacklightPwm(base);
    }
}

void hwUpdateLDR() {
    uint16_t raw = readLdrOversampled();
    uint8_t instant = mapLdr12To8(raw);

    pushLdrSample(raw);

    // Accelerate convergence when two consecutive readings confirm sudden darkness or light
    if (instant < LDR_DARK_ENTER) {
        if (s_ldr_fast_dark_streak < 255U) {
            ++s_ldr_fast_dark_streak;
        }
        s_ldr_fast_lit_streak = 0;
        if (s_ldr_fast_dark_streak >= 2U && !s_dark_room) {
            for (uint8_t i = 0; i < 4; ++i) {
                pushLdrSample(raw);
            }
        }
    } else if (instant > LDR_DARK_EXIT) {
        if (s_ldr_fast_lit_streak < 255U) {
            ++s_ldr_fast_lit_streak;
        }
        s_ldr_fast_dark_streak = 0;
        if (s_ldr_fast_lit_streak >= 2U && s_dark_room) {
            for (uint8_t i = 0; i < 4; ++i) {
                pushLdrSample(raw);
            }
        }
    } else {
        s_ldr_fast_dark_streak = 0;
        s_ldr_fast_lit_streak = 0;
    }

    uint16_t avg12 = static_cast<uint16_t>(s_ldr_sum / LDR_AVG_SAMPLES);
    uint8_t mapped = mapLdr12To8(avg12);
    s_ambient_light = mapped;

    if (!s_dark_room && mapped < LDR_DARK_ENTER) {
        s_dark_room = true;
    } else if (s_dark_room && mapped > LDR_DARK_EXIT) {
        s_dark_room = false;
    }

    g_world.header.ambient_light  = mapped;
    g_world.header.eclipse_active = s_dark_room ? 1U : 0U;
}

uint8_t hwGetAmbientLight() {
    return s_ambient_light;
}

bool hwIsDarkRoom() {
    return s_dark_room;
}

void hwSetRgbLed(uint8_t r, uint8_t g, uint8_t b) {
    if (s_rgb_ready && r == s_rgb_last_r && g == s_rgb_last_g && b == s_rgb_last_b) {
        return;
    }
    s_rgb_ready  = true;
    s_rgb_last_r = r;
    s_rgb_last_g = g;
    s_rgb_last_b = b;

    if constexpr (RGB_LED_ACTIVE_LOW) {
        ledcWrite(LEDC_CH_RGB_R, static_cast<uint8_t>(255U - r));
        ledcWrite(LEDC_CH_RGB_G, static_cast<uint8_t>(255U - g));
        ledcWrite(LEDC_CH_RGB_B, static_cast<uint8_t>(255U - b));
    } else {
        ledcWrite(LEDC_CH_RGB_R, r);
        ledcWrite(LEDC_CH_RGB_G, g);
        ledcWrite(LEDC_CH_RGB_B, b);
    }
}

void hwUpdateRgbSemaphore(const WorldState& w, bool screen_sleeping, uint32_t now_ms) {
    // Strictly OFF whenever screen is awake or ambient room is not dark
    if (!screen_sleeping || !hwIsDarkRoom()) {
        hwSetRgbLed(0, 0, 0);
        return;
    }

    // Priority 1: Active cult with PRAC_RGB_SEMAPHORE or belief_pressure >= 60
    // Blink that cult's 32-bit sigil_seed bits in ultra-dim violet binary flicker.
    int8_t best_cult = -1;
    uint16_t best_score = 0;
    for (uint8_t i = 0; i < MAX_CULTS; ++i) {
        const Cult& c = w.cults[i];
        if (c.active != 1U) {
            continue;
        }
        bool is_sem = (c.practice == PRAC_RGB_SEMAPHORE);
        if (!is_sem && c.belief_pressure < 60U) {
            continue;
        }
        uint16_t score = (is_sem ? 256U : 0U) + static_cast<uint16_t>(c.belief_pressure);
        if (best_cult < 0 || score > best_score) {
            best_cult = static_cast<int8_t>(i);
            best_score = score;
        }
    }

    if (best_cult >= 0) {
        uint32_t seed = w.cults[best_cult].sigil_seed;
        // 40 slots of 180 ms: slots 0..31 transmit sigil_seed bits, 32..39 quiet frame gap
        uint32_t frame_ms = now_ms % (40UL * 180UL);
        uint32_t slot = frame_ms / 180UL;
        uint32_t sub  = frame_ms % 180UL;
        if (slot < 32UL) {
            bool bit_on = ((seed >> slot) & 1UL) != 0UL;
            if (bit_on) {
                if (sub < 120UL) {
                    hwSetRgbLed(14, 0, 22);
                } else {
                    hwSetRgbLed(2, 0, 4);
                }
            } else {
                if (sub < 45UL) {
                    hwSetRgbLed(4, 0, 7);
                } else {
                    hwSetRgbLed(0, 0, 0);
                }
            }
        } else {
            hwSetRgbLed(0, 0, 0);
        }
        return;
    }

    // Priority 2: High awareness (>= 70) or active Uplink petition (PET_KEEP_UPLINK)
    // Rhythmic ultra-dim cyan pulse.
    bool high_awareness = false;
    bool crisis_war = false;
    uint8_t active_tribes = 0;
    uint32_t total_organic = 0;

    for (uint8_t i = 0; i < MAX_TRIBES; ++i) {
        const Tribe& t = w.tribes[i];
        if (!t.active) {
            continue;
        }
        ++active_tribes;
        total_organic += t.stockpiles[0];
        if (t.awareness >= 70U || t.petition_code == PET_KEEP_UPLINK) {
            high_awareness = true;
        }
        for (uint8_t j = 0; j < MAX_TRIBES; ++j) {
            if (i != j && w.tribes[j].active && t.diplomacy[j] <= -50) {
                crisis_war = true;
            }
        }
    }

    if (high_awareness) {
        uint32_t phase = now_ms % 2400UL;
        uint8_t g = 0;
        uint8_t b = 0;
        if (phase < 1200UL) {
            uint32_t tri = (phase < 600UL) ? phase : (1200UL - phase); // 0..600
            g = static_cast<uint8_t>((tri * 14UL) / 600UL);
            b = static_cast<uint8_t>((tri * 20UL) / 600UL);
        }
        hwSetRgbLed(0, g, b);
        return;
    }

    // Priority 3: Crisis / famine / war -> double ultra-dim amber blink
    uint32_t active_pop = 0;
    uint32_t total_energy = 0;
    for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
        const Creature& cr = w.creatures[i];
        if (cr.id == 0) {
            continue;
        }
        ++active_pop;
        total_energy += cr.energy;
        if (cr.state == CSTATE_FIGHT) {
            crisis_war = true;
        }
    }

    bool crisis_famine = false;
    if (active_tribes > 0) {
        if (active_pop == 0 || total_organic < (active_pop * 2UL)) {
            crisis_famine = true;
        } else if ((total_energy / active_pop) < 60UL) {
            crisis_famine = true;
        }
    }

    if (crisis_war || crisis_famine) {
        uint32_t phase = now_ms % 2600UL;
        bool blink_on = (phase < 180UL) || (phase >= 360UL && phase < 540UL);
        if (blink_on) {
            hwSetRgbLed(20, 9, 0);
        } else {
            hwSetRgbLed(0, 0, 0);
        }
        return;
    }

    // Priority 4: Slow soft dim green breath (thriving equilibrium)
    uint32_t phase = now_ms % 5000UL;
    uint32_t tri = (phase < 2500UL) ? phase : (5000UL - phase); // 0..2500
    uint32_t norm = (tri * 255UL) / 2500UL;                     // 0..255
    uint32_t eased = (norm * norm) / 255UL;                     // quadratic soft breath
    uint8_t g = static_cast<uint8_t>((eased * 14UL) / 255UL);
    hwSetRgbLed(0, g, 0);
}

bool hwReadRawTouch(uint16_t& raw_x, uint16_t& raw_y) {
    // Poll XPT2046 directly via Z1/Z2 pressure instead of gating on GPIO 36 IRQ
    // (many CYD 2-USB boards leave IRQ noisy or unpulled on input-only GPIO 36).
    digitalWrite(PIN_TOUCH_CS, LOW);
    delayMicroseconds(3);

    uint16_t z1 = xptTransfer12(XPT_CMD_Z1);
    uint16_t z2 = xptTransfer12(XPT_CMD_Z2);
    int32_t  z  = static_cast<int32_t>(z1) + 4095 - static_cast<int32_t>(z2);

    if (z1 < TOUCH_Z1_MIN_RAW || z < TOUCH_Z_MIN_PRESS) {
        (void)xptTransfer12(XPT_CMD_SLEEP);
        digitalWrite(PIN_TOUCH_CS, HIGH);
        return false;
    }

    // Discard first X/Y sample for plate capacitance settling, then take 5 samples
    (void)xptTransfer12(XPT_CMD_X);
    (void)xptTransfer12(XPT_CMD_Y);

    uint16_t xs[5];
    uint16_t ys[5];
    uint16_t z1s[5];
    uint16_t z2s[5];

    for (uint8_t i = 0; i < 5; ++i) {
        z1s[i] = xptTransfer12(XPT_CMD_Z1);
        z2s[i] = xptTransfer12(XPT_CMD_Z2);
        xs[i]  = xptTransfer12(XPT_CMD_X);
        ys[i]  = xptTransfer12(XPT_CMD_Y);
    }

    (void)xptTransfer12(XPT_CMD_SLEEP);
    digitalWrite(PIN_TOUCH_CS, HIGH);

    sort5(z1s);
    sort5(z2s);
    sort5(xs);
    sort5(ys);

    int32_t med_z  = static_cast<int32_t>(z1s[2]) + 4095 - static_cast<int32_t>(z2s[2]);
    uint16_t med_x = xs[2];
    uint16_t med_y = ys[2];

    if (z1s[2] < TOUCH_Z1_MIN_RAW || med_z < TOUCH_Z_MIN_PRESS) {
        return false;
    }
    if (med_x < 40U || med_x >= 4060U || med_y < 40U || med_y >= 4060U) {
        return false;
    }
    if ((xs[3] - xs[1]) > TOUCH_SPREAD_MAX || (ys[3] - ys[1]) > TOUCH_SPREAD_MAX) {
        return false;
    }

    raw_x = med_x;
    raw_y = med_y;
    return true;
}

TouchPoint hwPollTouch() {
    uint32_t now_ms = millis();
    uint16_t rx = 0;
    uint16_t ry = 0;
    bool sample_ok = hwReadRawTouch(rx, ry);

    TouchPoint pt = {};
    if (sample_ok) {
        if (!s_touch_active && (now_ms - s_touch_last_up_ms) < TOUCH_REPRESS_LOCK_MS) {
            pt.pressed = false;
            pt.x = s_touch_last_x;
            pt.y = s_touch_last_y;
            return pt;
        }

        int16_t sx = 0;
        int16_t sy = 0;
        mapRawToScreen(rx, ry, sx, sy);

        if (s_touch_active) {
            // Light smoothing while dragging; snap immediately on large jumps
            int32_t dx = static_cast<int32_t>(sx) - static_cast<int32_t>(s_touch_last_x);
            int32_t dy = static_cast<int32_t>(sy) - static_cast<int32_t>(s_touch_last_y);
            if (i32Abs(dx) < 24 && i32Abs(dy) < 24) {
                sx = static_cast<int16_t>((s_touch_last_x + sx) / 2);
                sy = static_cast<int16_t>((s_touch_last_y + sy) / 2);
            }
        }

        s_touch_active       = true;
        s_touch_last_x       = sx;
        s_touch_last_y       = sy;
        s_touch_last_rx      = rx;
        s_touch_last_ry      = ry;
        s_touch_last_down_ms = now_ms;

        pt.pressed = true;
        pt.x       = sx;
        pt.y       = sy;
        pt.raw_x   = rx;
        pt.raw_y   = ry;
        return pt;
    }

    if (s_touch_active) {
        if ((now_ms - s_touch_last_down_ms) < TOUCH_RELEASE_HOLD_MS) {
            pt.pressed = true;
            pt.x       = s_touch_last_x;
            pt.y       = s_touch_last_y;
            pt.raw_x   = s_touch_last_rx;
            pt.raw_y   = s_touch_last_ry;
            return pt;
        }
        s_touch_active     = false;
        s_touch_last_up_ms = now_ms;
    }

    pt.pressed = false;
    pt.x       = s_touch_last_x;
    pt.y       = s_touch_last_y;
    pt.raw_x   = 0;
    pt.raw_y   = 0;
    return pt;
}

void hwRunTouchCalibration(NullGardenLGFX& tft) {
    constexpr int16_t kMargin = 20;
    static constexpr int16_t kCornerX[4] = {
        kMargin,
        static_cast<int16_t>(TFT_SCREEN_W - 1 - kMargin),
        kMargin,
        static_cast<int16_t>(TFT_SCREEN_W - 1 - kMargin)
    };
    static constexpr int16_t kCornerY[4] = {
        kMargin,
        kMargin,
        static_cast<int16_t>(TFT_SCREEN_H - 1 - kMargin),
        static_cast<int16_t>(TFT_SCREEN_H - 1 - kMargin)
    };
    static const char* const kCornerNames[4] = {
        "TOP-LEFT",
        "TOP-RIGHT",
        "BOTTOM-LEFT",
        "BOTTOM-RIGHT"
    };

    hwSetScreenSleep(false);
    hwRegisterActivity();

    // Ensure the tap that opened calibration has been released
    tft.fillScreen(CAL_COL_BG);
    tft.setTextDatum(lgfx::middle_center);
    tft.setTextSize(1);
    tft.setTextColor(CAL_COL_CYAN, CAL_COL_BG);
    tft.drawString("TOUCH CALIBRATION", TFT_SCREEN_W / 2, 108);
    tft.setTextColor(CAL_COL_WHITE, CAL_COL_BG);
    tft.drawString("RELEASE SCREEN TO BEGIN", TFT_SCREEN_W / 2, 130);
    waitTouchRelease(2500);

    uint16_t corner_rx[4] = {};
    uint16_t corner_ry[4] = {};
    bool cancelled = false;

    for (uint8_t c = 0; c < 4; ++c) {
        drawCalibrationTarget(tft, kCornerX[c], kCornerY[c], c, kCornerNames[c], false);
        hwRegisterActivity();

        uint32_t step_start_ms = millis();
        uint32_t sum_x = 0;
        uint32_t sum_y = 0;
        uint8_t  good_samples = 0;
        uint8_t  settle_skip = 0;

        while (good_samples < 12U) {
            if ((millis() - step_start_ms) > 20000UL) {
                cancelled = true;
                break;
            }
            uint16_t rx = 0;
            uint16_t ry = 0;
            if (hwReadRawTouch(rx, ry)) {
                hwRegisterActivity();
                if (settle_skip < 2U) {
                    ++settle_skip;
                } else {
                    sum_x += rx;
                    sum_y += ry;
                    ++good_samples;
                }
            } else if (good_samples > 0 && good_samples < 4U) {
                // Restart if touch lifted too early before stable sample set
                sum_x = 0;
                sum_y = 0;
                good_samples = 0;
                settle_skip = 0;
            }
            vTaskDelay(pdMS_TO_TICKS(15));
        }

        if (cancelled) {
            break;
        }

        corner_rx[c] = static_cast<uint16_t>(sum_x / good_samples);
        corner_ry[c] = static_cast<uint16_t>(sum_y / good_samples);

        drawCalibrationTarget(tft, kCornerX[c], kCornerY[c], c, kCornerNames[c], true);
        waitTouchRelease(3000);
        vTaskDelay(pdMS_TO_TICKS(140));
    }

    if (cancelled) {
        tft.fillScreen(CAL_COL_BG);
        tft.setTextDatum(lgfx::middle_center);
        tft.setTextColor(CAL_COL_AMBER, CAL_COL_BG);
        tft.drawString("CALIBRATION CANCELLED", TFT_SCREEN_W / 2, 120);
        vTaskDelay(pdMS_TO_TICKS(700));
    } else {
        // Detect axis swap: moving left->right should move the horizontal axis most
        int32_t horiz_drx = i32Abs(static_cast<int32_t>(corner_rx[1]) - static_cast<int32_t>(corner_rx[0])) +
                            i32Abs(static_cast<int32_t>(corner_rx[3]) - static_cast<int32_t>(corner_rx[2]));
        int32_t horiz_dry = i32Abs(static_cast<int32_t>(corner_ry[1]) - static_cast<int32_t>(corner_ry[0])) +
                            i32Abs(static_cast<int32_t>(corner_ry[3]) - static_cast<int32_t>(corner_ry[2]));
        bool swap_xy = (horiz_dry > horiz_drx);

        int32_t lx[4];
        int32_t ly[4];
        for (uint8_t i = 0; i < 4; ++i) {
            lx[i] = swap_xy ? static_cast<int32_t>(corner_ry[i]) : static_cast<int32_t>(corner_rx[i]);
            ly[i] = swap_xy ? static_cast<int32_t>(corner_rx[i]) : static_cast<int32_t>(corner_ry[i]);
        }

        int32_t left_raw   = (lx[0] + lx[2]) / 2;
        int32_t right_raw  = (lx[1] + lx[3]) / 2;
        int32_t top_raw    = (ly[0] + ly[1]) / 2;
        int32_t bottom_raw = (ly[2] + ly[3]) / 2;

        // Extrapolate from inset target span out to full 0..319 / 0..239 screen edges
        constexpr int32_t kSpanX = (TFT_SCREEN_W - 1) - (2 * kMargin);
        constexpr int32_t kSpanY = (TFT_SCREEN_H - 1) - (2 * kMargin);

        int32_t ext_x = ((right_raw - left_raw) * kMargin) / kSpanX;
        int32_t ext_y = ((bottom_raw - top_raw) * kMargin) / kSpanY;

        int32_t cal_x_min = left_raw - ext_x;
        int32_t cal_x_max = right_raw + ext_x;
        int32_t cal_y_min = top_raw - ext_y;
        int32_t cal_y_max = bottom_raw + ext_y;

        auto clamp12 = [](int32_t v) -> uint16_t {
            if (v < 0) return 0;
            if (v > 4095) return 4095;
            return static_cast<uint16_t>(v);
        };

        tft.fillScreen(CAL_COL_BG);
        tft.setTextDatum(lgfx::middle_center);

        if (i32Abs(cal_x_max - cal_x_min) >= 400 && i32Abs(cal_y_max - cal_y_min) >= 400) {
            g_touch_cal.x_min   = clamp12(cal_x_min);
            g_touch_cal.x_max   = clamp12(cal_x_max);
            g_touch_cal.y_min   = clamp12(cal_y_min);
            g_touch_cal.y_max   = clamp12(cal_y_max);
            g_touch_cal.swap_xy = swap_xy ? 1U : 0U;
            g_touch_cal.valid   = 1U;
            storageSaveTouchCal();

            tft.setTextColor(CAL_COL_GREEN, CAL_COL_BG);
            tft.drawString("CALIBRATION SAVED", TFT_SCREEN_W / 2, 114);
            tft.setTextColor(CAL_COL_MUTED, CAL_COL_BG);
            tft.drawString(swap_xy ? "AXIS SWAP: YES" : "AXIS SWAP: NO", TFT_SCREEN_W / 2, 134);
            vTaskDelay(pdMS_TO_TICKS(750));
        } else {
            tft.setTextColor(CAL_COL_RED, CAL_COL_BG);
            tft.drawString("CALIBRATION INVALID", TFT_SCREEN_W / 2, 114);
            tft.setTextColor(CAL_COL_WHITE, CAL_COL_BG);
            tft.drawString("PREVIOUS CAL KEPT", TFT_SCREEN_W / 2, 134);
            vTaskDelay(pdMS_TO_TICKS(900));
        }
    }

    // Reset touch debounce state and restore default text datum for main renderer
    s_touch_active     = false;
    s_touch_last_up_ms = millis();
    tft.setTextDatum(lgfx::top_left);
    tft.fillScreen(CAL_COL_BG);
    hwRegisterActivity();
}
