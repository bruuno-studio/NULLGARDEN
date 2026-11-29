// NULLGARDEN - 16-Bit Tile-Strip DMA Renderer & On-Device Touch UI (Core 1)
//
// STRICT MEMORY & PRIVACY GUARANTEES:
// - Allocates ONLY ONE 320x32 RGB565 DMA strip buffer (20,480 bytes).
// - Renders each 320x240 frame in 8 horizontal strips pushed via
//   tft.pushImageDMA(0, strip_y, 320, strip_h, s_strip_buf) + tft.waitDMA().
// - NEVER allocates a 320x240 full-screen framebuffer.
// - STRICT ISOLATION: NEVER displays uptime, elapsed age, or any wall-clock
//   telemetry anywhere on the CYD TFT screen or top HUD bar.

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <Arduino.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <pgmspace.h>

#include "board_config.h"
#include "world_types.h"
#include "sim_api.h"

#include "../assets/palettes.h"
#include "../assets/tileset_16x16.h"
#include "../assets/buildings_16x24.h"
#include "../assets/creatures_12x12.h"
#include "../assets/ui_icons.h"

using namespace ng_assets;

namespace {

// ============================================================================
// Single 320x32 RGB565 DMA Strip Buffer (20,480 bytes) & 8-Strip Layout
// ============================================================================
static uint16_t* s_strip_buf = nullptr;

static constexpr uint8_t NUM_STRIPS = 8U;
static constexpr int16_t kStripY[NUM_STRIPS] = { 0, 16, 48, 80, 112, 144, 176, 208 };
static constexpr int16_t kStripH[NUM_STRIPS] = { 16, 32, 32, 32, 32, 32, 32, 32 };

// Current active strip clipping context (updated per strip inside gfxRenderFrame)
static int16_t s_cur_strip_y = 0;
static int16_t s_cur_strip_h = 32;

// Frame animation counter & cached palette/sigils (tiny static RAM footprint)
static uint32_t s_frame_count = 0;
static uint16_t s_active_lut[16];
static uint16_t s_etched_cache[4][15];
static uint8_t  s_cult_sigil_cache[MAX_CULTS][11];
static uint32_t s_cult_sigil_seed_tag[MAX_CULTS];
static uint8_t  s_cult_sigil_flag_tag[MAX_CULTS];

// Subtle fading creature footprints (32 slots x 6 bytes = 192 bytes)
struct Footprint {
    uint8_t  sector;
    uint16_t px;
    uint8_t  py;
    uint8_t  ttl;
    uint8_t  pad;
};
static Footprint s_footprints[32];
static uint8_t   s_fp_head = 0;
static uint8_t   s_prev_cr_xy[MAX_CREATURES]; // packed (x & 0x1F) | ((y & 0x07)<<5)

// Smooth 30 FPS sub-pixel visual interpolation (Q4 fixed-point: 16 units = 1 pixel)
// Eliminates grid-snapping so creatures & fauna glide fluidly across tiles.
static int16_t   s_cr_vx[MAX_CREATURES];
static int16_t   s_cr_vy[MAX_CREATURES];
static uint16_t  s_cr_vid[MAX_CREATURES];
static uint8_t   s_cr_vsec[MAX_CREATURES];
static uint8_t   s_cr_hop_phase[MAX_CREATURES];

static int16_t   s_fn_vx[MAX_FAUNA];
static int16_t   s_fn_vy[MAX_FAUNA];
static uint8_t   s_fn_vsec[MAX_FAUNA];
static uint8_t   s_fn_init[MAX_FAUNA];

// Brief visual touch-tap feedback ring
static int16_t   s_tap_fx_x        = -1;
static int16_t   s_tap_fx_y        = -1;
static uint32_t  s_tap_fx_until_ms = 0;

// Live Zoom & Camera Panning (1x Sector View vs 2x Close-Up Village View)
static bool      s_zoom_2x         = false;
static int16_t   s_cam_wx          = 80;  // world px top-left (0..160)
static int16_t   s_cam_wy          = 52;  // world px top-left (0..104)

// Care & Smite God-Tool Modes
static uint8_t   s_care_mode       = 0;   // 0=FOOD, 1=HEAL, 2=SETTLER, 3=BLOOM
static uint8_t   s_smite_mode      = SMITE_LIGHTNING; // 0..5 (5 -> SMITE_FORCE_PEACE)
static bool      s_kill_is_sig     = false; // true when row 2 signal/sigil picked

// Transient Visual FX Ring Buffer (Lightning, Meteor, Plague, Erase, Bless, Clash, Death, Conquer)
struct VisualFx {
    uint8_t      active;
    uint8_t      sector;
    uint8_t      x;
    uint8_t      y;
    VisualFxKind kind;
    uint8_t      ttl;
    uint8_t      max_ttl;
};
static VisualFx  s_vfx[10];
static uint8_t   s_vfx_head        = 0;

// UI Tool, Modal & Touch State
static DockTool s_selected_tool    = TOOL_EYE;
static uint8_t  s_selected_sig     = 0;           // 0..5 neutral or 0x80|cult_id
static bool     s_sig_picker_open  = false;       // Smite/Signal picker bar
static bool     s_touch_was_down   = false;
static volatile bool s_cal_request = false;

// Inspect Card target state
enum InspectKind : uint8_t {
    INSP_NONE     = 0,
    INSP_CREATURE = 1,
    INSP_FAUNA    = 2,
    INSP_BUILDING = 3,
    INSP_TILE     = 4
};
static bool        s_inspect_open  = false;
static InspectKind s_inspect_kind  = INSP_NONE;
static uint16_t    s_inspect_id    = 0; // creature id or fauna idx
static uint8_t     s_inspect_sec   = 4;
static uint8_t     s_inspect_tx    = 0;
static uint8_t     s_inspect_ty    = 0;

// Toast Notification Bar
static char     s_toast_msg[40] = {0};
static uint32_t s_toast_until_ms = 0;

// Cached per-frame summary stats (computed under mutex once per frame)
struct FrameStats {
    uint8_t  active_sec;
    uint8_t  biome;
    uint8_t  era;
    uint8_t  weather;
    uint8_t  time_scale;
    bool     eclipse;
    uint16_t total_pop;
    uint8_t  max_awareness;
    uint8_t  sec_pop[WORLD_SECTORS];
    uint8_t  sec_era[WORLD_SECTORS];
    uint8_t  sec_aw[WORLD_SECTORS];
    uint8_t  sec_has_cult[WORLD_SECTORS];
    uint8_t  sec_tribe_col[WORLD_SECTORS];
};
static FrameStats s_fstats;

// 4x4 Bayer ordered dither threshold table (for subtle Era 3 Null atmosphere)
static const uint8_t kBayer4x4[4][4] PROGMEM = {
    {  0,  8,  2, 10 },
    { 12,  4, 14,  6 },
    {  3, 11,  1,  9 },
    { 15,  7, 13,  5 }
};

// ============================================================================
// English Name Tables (PROGMEM-friendly const char*)
// ============================================================================
static const char* const kBiomeShort[BIOME_COUNT] = {
    "VALY", "RUIN", "QRTZ", "MESA", "MIRE"
};

static const char* const kRoleNames[10] = {
    "FARMER", "BUILDER", "SCHOLAR", "SOLDIER", "MYSTIC",
    "ENVOY", "TRADER", "SPY", "RULER", "ELDER"
};

static const char* const kStateNames[19] = {
    "IDLE", "WALKING", "FORAGING", "BUILDING", "STUDYING",
    "RITUAL", "VOTING+", "VOTING-", "SMUGGLE", "DISGUISE",
    "VIGIL", "STASIS", "FLEEING", "FIGHTING", "TRIBUTE",
    "HAUNTED", "SLEEPING", "RAIDING", "PLAGUE"
};

static const char* const kSubSpeciesNames[5] = {
    "VALLEY", "MESA", "HOLLOW", "BASALT", "QUARTZ"
};

static const char* const kFaunaNames[5] = {
    "MOTH MITE", "DUST WISP", "BEETLE", "FOX SCAV", "MOSS SLUG"
};

static const char* const kBldgNames[BLDG_COUNT] = {
    "NONE", "TIMBER HUT", "GRANARY", "PASTURE PEN", "HEARTH",
    "STONE CAIRN", "WATCHTOWER", "COUNCIL SQ", "WORKSHOP", "BEACON",
    "MONOLITH", "EDGE POST", "BIO-SPIRE", "ARCHIVE",
    "CRUCIBLE", "MEM STATUE", "MOSAIC"
};

static const char* const kTerrainNames[16] = {
    "SOIL", "MEADOW", "WATER", "STONE", "SAND", "MOSS", "BASALT SLAB",
    "FOOTPATH", "WALL", "LOCK GATE", "OPEN BRIDGE", "SCORCH SCAR",
    "BLIGHT", "ANOMALY", "RUIN FLOOR", "VOID"
};

static const char* const kSigNames[NUM_SIGNALS] = {
    "PLS", "WAV", "CHM", "STR", "SPR", "EYE"
};

static const char* const kDockLabels[6] = {
    "EYE", "CARE", "KILL", "EDIT", "MAP", "SYS"
};

static const char* const kCareNames[4] = {
    "FOOD", "HEAL", "SETTLER", "BLOOM"
};

static const char* const kSmiteNames[6] = {
    "BOLT", "PLAG", "METR", "VOID", "WAR", "PEAC"
};

// ============================================================================
// Low-Level Strip-Clipped Drawing Primitives
// ============================================================================
inline void putPx(int16_t x, int16_t y, uint16_t col) {
    if (x < 0 || x >= TFT_STRIP_W) return;
    int16_t ly = static_cast<int16_t>(y - s_cur_strip_y);
    if (ly < 0 || ly >= s_cur_strip_h) return;
    s_strip_buf[ly * TFT_STRIP_W + x] = col;
}

inline void darkenPx(int16_t x, int16_t y) {
    if (x < 0 || x >= TFT_STRIP_W) return;
    int16_t ly = static_cast<int16_t>(y - s_cur_strip_y);
    if (ly < 0 || ly >= s_cur_strip_h) return;
    uint16_t& dst = s_strip_buf[ly * TFT_STRIP_W + x];
    dst = darken50(dst);
}

void fillRectClipped(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t col) {
    if (w <= 0 || h <= 0) return;
    int16_t x0 = (x < 0) ? 0 : x;
    int16_t x1 = (x + w > TFT_STRIP_W) ? TFT_STRIP_W : static_cast<int16_t>(x + w);
    int16_t y0 = (y < s_cur_strip_y) ? s_cur_strip_y : y;
    int16_t strip_end = static_cast<int16_t>(s_cur_strip_y + s_cur_strip_h);
    int16_t y1 = (y + h > strip_end) ? strip_end : static_cast<int16_t>(y + h);
    if (x0 >= x1 || y0 >= y1) return;

    for (int16_t yy = y0; yy < y1; ++yy) {
        uint16_t* row = &s_strip_buf[(yy - s_cur_strip_y) * TFT_STRIP_W + x0];
        int16_t count = static_cast<int16_t>(x1 - x0);
        for (int16_t i = 0; i < count; ++i) {
            row[i] = col;
        }
    }
}

void drawHLineClipped(int16_t x, int16_t y, int16_t w, uint16_t col) {
    fillRectClipped(x, y, w, 1, col);
}

void drawVLineClipped(int16_t x, int16_t y, int16_t h, uint16_t col) {
    fillRectClipped(x, y, 1, h, col);
}

void drawRectClipped(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t col) {
    if (w <= 0 || h <= 0) return;
    drawHLineClipped(x, y, w, col);
    drawHLineClipped(x, static_cast<int16_t>(y + h - 1), w, col);
    drawVLineClipped(x, y, h, col);
    drawVLineClipped(static_cast<int16_t>(x + w - 1), y, h, col);
}

void drawPanelBox(int16_t x, int16_t y, int16_t w, int16_t h,
                  uint16_t fill_col, uint16_t border_col) {
    fillRectClipped(x, y, w, h, fill_col);
    drawRectClipped(x, y, w, h, border_col);
    drawRectClipped(static_cast<int16_t>(x + 1), static_cast<int16_t>(y + 1),
                    static_cast<int16_t>(w - 2), static_cast<int16_t>(h - 2),
                    darken50(border_col));
}

void drawDottedLineClipped(int16_t x0, int16_t y0, int16_t x1, int16_t y1,
                           uint16_t col, uint8_t dash_period, uint8_t phase) {
    // Quick vertical bounding rejection against current strip
    int16_t min_y = (y0 < y1) ? y0 : y1;
    int16_t max_y = (y0 > y1) ? y0 : y1;
    if (max_y < s_cur_strip_y || min_y >= s_cur_strip_y + s_cur_strip_h) return;

    int16_t dx = (x1 >= x0) ? static_cast<int16_t>(x1 - x0) : static_cast<int16_t>(x0 - x1);
    int16_t dy = (y1 >= y0) ? static_cast<int16_t>(y0 - y1) : static_cast<int16_t>(y1 - y0);
    int16_t sx = (x0 < x1) ? 1 : -1;
    int16_t sy = (y0 < y1) ? 1 : -1;
    int16_t err = static_cast<int16_t>(dx + dy);
    uint16_t step = phase;

    for (;;) {
        if ((step % dash_period) == 0U) {
            putPx(x0, y0, col);
        }
        if (x0 == x1 && y0 == y1) break;
        int16_t e2 = static_cast<int16_t>(err << 1);
        if (e2 >= dy) { err = static_cast<int16_t>(err + dy); x0 = static_cast<int16_t>(x0 + sx); }
        if (e2 <= dx) { err = static_cast<int16_t>(err + dx); y0 = static_cast<int16_t>(y0 + sy); }
        ++step;
    }
}

void drawCircleClipped(int16_t cx, int16_t cy, int16_t r, uint16_t col, bool dotted) {
    if (r <= 0) return;
    if (cy + r < s_cur_strip_y || cy - r >= s_cur_strip_y + s_cur_strip_h) return;
    int16_t x = r;
    int16_t y = 0;
    int16_t err = static_cast<int16_t>(1 - x);
    uint8_t step = 0;

    while (x >= y) {
        if (!dotted || ((step & 1U) == 0U)) {
            putPx(static_cast<int16_t>(cx + x), static_cast<int16_t>(cy + y), col);
            putPx(static_cast<int16_t>(cx + y), static_cast<int16_t>(cy + x), col);
            putPx(static_cast<int16_t>(cx - y), static_cast<int16_t>(cy + x), col);
            putPx(static_cast<int16_t>(cx - x), static_cast<int16_t>(cy + y), col);
            putPx(static_cast<int16_t>(cx - x), static_cast<int16_t>(cy - y), col);
            putPx(static_cast<int16_t>(cx - y), static_cast<int16_t>(cy - x), col);
            putPx(static_cast<int16_t>(cx + y), static_cast<int16_t>(cy - x), col);
            putPx(static_cast<int16_t>(cx + x), static_cast<int16_t>(cy - y), col);
        }
        ++y;
        ++step;
        if (err < 0) {
            err = static_cast<int16_t>(err + 2 * y + 1);
        } else {
            --x;
            err = static_cast<int16_t>(err + 2 * (y - x + 1));
        }
    }
}

void drawShadowEllipse(int16_t cx, int16_t cy, int16_t rx) {
    if (cy + 1 < s_cur_strip_y || cy >= s_cur_strip_y + s_cur_strip_h) return;
    // 2-px tall soft translucent drop shadow
    for (int16_t dx = static_cast<int16_t>(-rx); dx <= rx; ++dx) {
        darkenPx(static_cast<int16_t>(cx + dx), cy);
    }
    if (rx > 1) {
        for (int16_t dx = static_cast<int16_t>(-(rx - 1)); dx <= rx - 1; ++dx) {
            darkenPx(static_cast<int16_t>(cx + dx), static_cast<int16_t>(cy + 1));
        }
    }
}

// ============================================================================
// 4-Bit PROGMEM Sprite Blitter (1x or crisp 2x Zoom, Flip, Tint, Age, Dither)
// ============================================================================
void blit4bitSprite(int16_t dx, int16_t dy, int16_t sw, int16_t sh,
                    const uint8_t* progmem_data, const uint16_t lut[16],
                    bool flip_x = false, bool transparent_zero = true,
                    const uint16_t* tribe_tint = nullptr,
                    bool desaturate = false, bool era3_dither = false,
                    bool ghost_glitch = false, uint8_t scale = 1) {
    if (progmem_data == nullptr) return;
    const int16_t dw = static_cast<int16_t>(sw * scale);
    const int16_t dh = static_cast<int16_t>(sh * scale);
    int16_t strip_end = static_cast<int16_t>(s_cur_strip_y + s_cur_strip_h);
    if (dy + dh <= s_cur_strip_y || dy >= strip_end) return;
    if (dx + dw <= 0 || dx >= TFT_STRIP_W) return;

    int16_t bytes_per_row = static_cast<int16_t>(sw >> 1);

    if (scale <= 1U) {
        int16_t row_start = (dy < s_cur_strip_y) ? static_cast<int16_t>(s_cur_strip_y - dy) : 0;
        int16_t row_end   = (dy + sh > strip_end) ? static_cast<int16_t>(strip_end - dy) : sh;

        for (int16_t sy = row_start; sy < row_end; ++sy) {
            int16_t py = static_cast<int16_t>(dy + sy);
            if (ghost_glitch && ((py + static_cast<int16_t>(s_frame_count)) & 1) != 0) {
                continue;
            }
            const uint8_t* src_row = progmem_data + sy * bytes_per_row;
            uint16_t* dst_row = &s_strip_buf[(py - s_cur_strip_y) * TFT_STRIP_W];

            for (int16_t sx = 0; sx < sw; ++sx) {
                int16_t px = flip_x ? static_cast<int16_t>(dx + (sw - 1 - sx))
                                    : static_cast<int16_t>(dx + sx);
                if (px < 0 || px >= TFT_STRIP_W) continue;

                uint8_t packed = pgm_read_byte(src_row + (sx >> 1));
                uint8_t idx = ((sx & 1) == 0) ? static_cast<uint8_t>(packed >> 4)
                                              : static_cast<uint8_t>(packed & 0x0FU);
                if (transparent_zero && idx == 0U) continue;

                uint16_t col;
                if (ghost_glitch) {
                    col = (idx >= 13U) ? ui_col::ACCENT_MAG : ui_col::ACCENT_CYAN;
                    dst_row[px] = blend50(dst_row[px], col);
                    continue;
                }

                if (tribe_tint != nullptr && idx >= 9U && idx <= 11U) {
                    col = tribe_tint[idx - 9U];
                    if (desaturate) col = desaturate565(col);
                } else {
                    col = lut[idx];
                    if (desaturate && idx >= 2U && idx <= 12U) {
                        col = desaturate565(col);
                    }
                }

                if (era3_dither && idx >= 2U && idx <= 5U) {
                    uint8_t bayer = pgm_read_byte(&kBayer4x4[py & 3][px & 3]);
                    if (bayer < 3U) col = darken50(col);
                }
                dst_row[px] = col;
            }
        }
        return;
    }

    // Crisp 2x pixel-art zoom blitter (zero extra framebuffer RAM)
    int16_t py_start = (dy < s_cur_strip_y) ? s_cur_strip_y : dy;
    int16_t py_end   = (dy + dh > strip_end) ? strip_end : static_cast<int16_t>(dy + dh);
    for (int16_t py = py_start; py < py_end; ++py) {
        if (ghost_glitch && ((py + static_cast<int16_t>(s_frame_count)) & 1) != 0) continue;
        int16_t sy = static_cast<int16_t>((py - dy) >> 1);
        if (sy < 0 || sy >= sh) continue;
        const uint8_t* src_row = progmem_data + sy * bytes_per_row;
        uint16_t* dst_row = &s_strip_buf[(py - s_cur_strip_y) * TFT_STRIP_W];

        for (int16_t sx = 0; sx < sw; ++sx) {
            int16_t lx = flip_x ? static_cast<int16_t>(sw - 1 - sx) : sx;
            int16_t px = static_cast<int16_t>(dx + (lx << 1));
            if (px + 1 < 0 || px >= TFT_STRIP_W) continue;

            uint8_t packed = pgm_read_byte(src_row + (sx >> 1));
            uint8_t idx = ((sx & 1) == 0) ? static_cast<uint8_t>(packed >> 4)
                                          : static_cast<uint8_t>(packed & 0x0FU);
            if (transparent_zero && idx == 0U) continue;

            uint16_t col;
            if (ghost_glitch) {
                col = (idx >= 13U) ? ui_col::ACCENT_MAG : ui_col::ACCENT_CYAN;
                if (px >= 0 && px < TFT_STRIP_W) dst_row[px] = blend50(dst_row[px], col);
                if (px + 1 >= 0 && px + 1 < TFT_STRIP_W) dst_row[px + 1] = blend50(dst_row[px + 1], col);
                continue;
            }
            if (tribe_tint != nullptr && idx >= 9U && idx <= 11U) {
                col = tribe_tint[idx - 9U];
                if (desaturate) col = desaturate565(col);
            } else {
                col = lut[idx];
                if (desaturate && idx >= 2U && idx <= 12U) col = desaturate565(col);
            }
            if (px >= 0 && px < TFT_STRIP_W) dst_row[px] = col;
            if (px + 1 >= 0 && px + 1 < TFT_STRIP_W) dst_row[px + 1] = col;
        }
    }
}

// ============================================================================
// Crisp 5x7 PROGMEM Bitmap Font Renderer
// ============================================================================
void drawChar5x7(int16_t x, int16_t y, char ch, uint16_t fg, uint8_t scale = 1) {
    if (ch < 32 || ch > 126) ch = '?';
    int16_t h = static_cast<int16_t>(7 * scale);
    if (y + h <= s_cur_strip_y || y >= s_cur_strip_y + s_cur_strip_h) return;
    if (x + 5 * scale <= 0 || x >= TFT_STRIP_W) return;

    const uint8_t* glyph = FONT_5X7[ch - 32];
    for (uint8_t cx = 0; cx < 5U; ++cx) {
        uint8_t col_bits = pgm_read_byte(glyph + cx);
        if (col_bits == 0U) continue;
        for (uint8_t cy = 0; cy < 7U; ++cy) {
            if ((col_bits & (1U << cy)) != 0U) {
                if (scale == 1U) {
                    putPx(static_cast<int16_t>(x + cx), static_cast<int16_t>(y + cy), fg);
                } else {
                    fillRectClipped(static_cast<int16_t>(x + cx * scale),
                                    static_cast<int16_t>(y + cy * scale),
                                    scale, scale, fg);
                }
            }
        }
    }
}

void drawText5x7(int16_t x, int16_t y, const char* str, uint16_t fg,
                 uint8_t scale = 1, int16_t max_chars = 64) {
    if (str == nullptr) return;
    int16_t h = static_cast<int16_t>(7 * scale);
    if (y + h <= s_cur_strip_y || y >= s_cur_strip_y + s_cur_strip_h) return;
    int16_t cx = x;
    int16_t step = static_cast<int16_t>(6 * scale);
    for (int16_t i = 0; i < max_chars && str[i] != '\0'; ++i) {
        drawChar5x7(cx, y, str[i], fg, scale);
        cx = static_cast<int16_t>(cx + step);
        if (cx >= TFT_STRIP_W) break;
    }
}

void drawSigil9x9(int16_t dx, int16_t dy, const uint8_t bmp[11],
                  uint16_t fg, bool draw_bg, uint16_t bg, uint8_t scale = 1) {
    int16_t dim = static_cast<int16_t>(9 * scale);
    if (dy + dim <= s_cur_strip_y || dy >= s_cur_strip_y + s_cur_strip_h) return;
    if (draw_bg) {
        fillRectClipped(dx, dy, dim, dim, bg);
    }
    for (uint8_t sy = 0; sy < 9U; ++sy) {
        for (uint8_t sx = 0; sx < 9U; ++sx) {
            if (sigilGetPixel(bmp, sx, sy)) {
                if (scale == 1U) {
                    putPx(static_cast<int16_t>(dx + sx), static_cast<int16_t>(dy + sy), fg);
                } else {
                    fillRectClipped(static_cast<int16_t>(dx + sx * scale),
                                    static_cast<int16_t>(dy + sy * scale),
                                    scale, scale, fg);
                }
            }
        }
    }
}

void drawSignalIcon6x6(int16_t dx, int16_t dy, uint8_t sig_id, uint16_t fg) {
    if (sig_id >= NUM_SIGNALS) return;
    if (dy + 6 <= s_cur_strip_y || dy >= s_cur_strip_y + s_cur_strip_h) return;
    for (uint8_t sy = 0; sy < 6U; ++sy) {
        uint8_t bits = pgm_read_byte(&SIGNAL_ICONS_6X6[sig_id][sy]);
        for (uint8_t sx = 0; sx < 6U; ++sx) {
            if ((bits & (1U << sx)) != 0U) {
                putPx(static_cast<int16_t>(dx + sx), static_cast<int16_t>(dy + sy), fg);
            }
        }
    }
}

// ============================================================================
// Pre-Frame Cache Refresh (called once per frame under g_world_mutex)
// ============================================================================
void refreshFrameCaches() {
    uint8_t sec = g_world.header.active_sector;
    if (sec >= WORLD_SECTORS) sec = 4U;

    s_fstats.active_sec    = sec;
    s_fstats.biome         = g_world.sector_biomes[sec];
    if (s_fstats.biome >= BIOME_COUNT) s_fstats.biome = BIOME_MEADOW;
    s_fstats.era           = g_world.header.global_era;
    s_fstats.weather       = g_world.sector_weather[sec];
    s_fstats.time_scale    = g_world.header.time_scale;
    s_fstats.eclipse       = (g_world.header.eclipse_active != 0U);
    s_fstats.total_pop     = 0U;
    s_fstats.max_awareness = 0U;

    for (uint8_t s = 0; s < WORLD_SECTORS; ++s) {
        s_fstats.sec_pop[s]       = 0U;
        s_fstats.sec_era[s]       = 0U;
        s_fstats.sec_aw[s]        = 0U;
        s_fstats.sec_has_cult[s]  = 0U;
        s_fstats.sec_tribe_col[s] = s;
    }

    for (uint8_t i = 0; i < MAX_TRIBES; ++i) {
        const Tribe& tr = g_world.tribes[i];
        if (!tr.active) continue;
        if (tr.awareness > s_fstats.max_awareness) {
            s_fstats.max_awareness = tr.awareness;
        }
        if (tr.home_sector < WORLD_SECTORS) {
            uint8_t hs = tr.home_sector;
            if (tr.era > s_fstats.sec_era[hs]) s_fstats.sec_era[hs] = tr.era;
            if (tr.awareness > s_fstats.sec_aw[hs]) s_fstats.sec_aw[hs] = tr.awareness;
            if (tr.primary_cult_id < MAX_CULTS) s_fstats.sec_has_cult[hs] = 1U;
            s_fstats.sec_tribe_col[hs] = tr.color_idx % MAX_TRIBES;
        }
    }

    // Track population & subtle footprints when creatures move
    const int16_t glide_max = (s_fstats.time_scale >= 10U) ? 48 :
                              (s_fstats.time_scale >= 4U)  ? 28 : 14; // Q4 units/frame (~0.88 px/frame @ 1x)

    for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
        const Creature& c = g_world.creatures[i];
        if (c.id == 0U) {
            s_cr_vid[i] = 0U;
            continue;
        }
        ++s_fstats.total_pop;
        if (c.sector < WORLD_SECTORS) {
            if (s_fstats.sec_pop[c.sector] < 255U) ++s_fstats.sec_pop[c.sector];
        }

        // Update smooth Q4 visual coordinates for creatures in the active sector
        const int16_t target_vx = static_cast<int16_t>((c.x * 16 + 2) * 16);
        const int16_t target_vy = static_cast<int16_t>((TFT_VIEW_Y + c.y * 16 + 3) * 16);
        if (s_cr_vid[i] != c.id || s_cr_vsec[i] != c.sector) {
            s_cr_vid[i]  = c.id;
            s_cr_vsec[i] = c.sector;
            s_cr_vx[i]   = target_vx;
            s_cr_vy[i]   = target_vy;
            s_cr_hop_phase[i] = 0U;
        } else if (c.sector == sec) {
            int16_t dx = static_cast<int16_t>(target_vx - s_cr_vx[i]);
            int16_t dy = static_cast<int16_t>(target_vy - s_cr_vy[i]);
            int16_t adx = (dx < 0) ? static_cast<int16_t>(-dx) : dx;
            int16_t ady = (dy < 0) ? static_cast<int16_t>(-dy) : dy;
            if (adx > 48 * 16 || ady > 48 * 16) {
                // Teleported/relocated: snap directly
                s_cr_vx[i] = target_vx;
                s_cr_vy[i] = target_vy;
                s_cr_hop_phase[i] = 0U;
            } else if (adx > 0 || ady > 0) {
                // Smooth eased glide toward destination tile
                int16_t step_x = static_cast<int16_t>(adx / 5);
                if (step_x < 6) step_x = 6;
                if (step_x > glide_max) step_x = glide_max;
                if (step_x > adx) step_x = adx;

                int16_t step_y = static_cast<int16_t>(ady / 5);
                if (step_y < 6) step_y = 6;
                if (step_y > glide_max) step_y = glide_max;
                if (step_y > ady) step_y = ady;

                s_cr_vx[i] = static_cast<int16_t>(s_cr_vx[i] + ((dx > 0) ? step_x : -step_x));
                s_cr_vy[i] = static_cast<int16_t>(s_cr_vy[i] + ((dy > 0) ? step_y : -step_y));
                s_cr_hop_phase[i] = static_cast<uint8_t>((s_cr_hop_phase[i] + 1U) & 15U);
            } else {
                s_cr_hop_phase[i] = 0U;
            }
        }

        uint8_t packed_xy = static_cast<uint8_t>((c.x & 0x1FU) | ((c.y & 0x07U) << 5));
        if (c.sector == sec && s_prev_cr_xy[i] != packed_xy && s_prev_cr_xy[i] != 0U) {
            Footprint& fp = s_footprints[s_fp_head];
            fp.sector = sec;
            fp.px     = static_cast<uint16_t>(c.x * 16U + 6U + ((c.id + s_frame_count) & 3U));
            fp.py     = static_cast<uint8_t>(TFT_VIEW_Y + c.y * 16U + 12U);
            fp.ttl    = 45U;
            s_fp_head = static_cast<uint8_t>((s_fp_head + 1U) & 31U);
        }
        s_prev_cr_xy[i] = packed_xy;
    }

    // Smooth Q4 interpolation for Micro-Fauna in the active sector
    const int16_t fauna_max = (s_fstats.time_scale >= 4U) ? 20 : 10;
    for (uint8_t fi = 0; fi < MAX_FAUNA; ++fi) {
        const MicroFauna& f = g_world.fauna[fi];
        if (!f.active) {
            s_fn_init[fi] = 0U;
            continue;
        }
        const int16_t tvx = static_cast<int16_t>((f.x * 16 + 4) * 16);
        const int16_t tvy = static_cast<int16_t>((TFT_VIEW_Y + f.y * 16 + 6) * 16);
        if (!s_fn_init[fi] || s_fn_vsec[fi] != f.sector) {
            s_fn_init[fi] = 1U;
            s_fn_vsec[fi] = f.sector;
            s_fn_vx[fi]   = tvx;
            s_fn_vy[fi]   = tvy;
        } else if (f.sector == sec) {
            int16_t dx = static_cast<int16_t>(tvx - s_fn_vx[fi]);
            int16_t dy = static_cast<int16_t>(tvy - s_fn_vy[fi]);
            int16_t adx = (dx < 0) ? static_cast<int16_t>(-dx) : dx;
            int16_t ady = (dy < 0) ? static_cast<int16_t>(-dy) : dy;
            if (adx > 48 * 16 || ady > 48 * 16) {
                s_fn_vx[fi] = tvx;
                s_fn_vy[fi] = tvy;
            } else {
                int16_t sx = static_cast<int16_t>(adx / 6);
                if (sx < 4 && adx > 0) sx = 4;
                if (sx > fauna_max) sx = fauna_max;
                if (sx > adx) sx = adx;
                int16_t sy = static_cast<int16_t>(ady / 6);
                if (sy < 4 && ady > 0) sy = 4;
                if (sy > fauna_max) sy = fauna_max;
                if (sy > ady) sy = ady;
                if (adx > 0) s_fn_vx[fi] = static_cast<int16_t>(s_fn_vx[fi] + ((dx > 0) ? sx : -sx));
                if (ady > 0) s_fn_vy[fi] = static_cast<int16_t>(s_fn_vy[fi] + ((dy > 0) ? sy : -sy));
            }
        }
    }

    // Decay footprints & visual FX
    for (uint8_t i = 0; i < 32U; ++i) {
        if (s_footprints[i].ttl > 0U) --s_footprints[i].ttl;
    }
    for (uint8_t i = 0; i < 10U; ++i) {
        if (s_vfx[i].active) {
            if (s_vfx[i].ttl > 1U) --s_vfx[i].ttl;
            else s_vfx[i].active = 0U;
        }
    }

    // Resolve active 16-color palette LUT (respects Era, Day/Dusk/Night, Eclipse & Custom Web Palettes)
    resolveActivePalette(s_fstats.biome, s_fstats.era, s_fstats.eclipse,
                         s_active_lut, g_world.header.day_phase);

    // Refresh cached 9x9 cult sigils only when seed/flags change
    for (uint8_t ci = 0; ci < MAX_CULTS; ++ci) {
        const Cult& cu = g_world.cults[ci];
        if (cu.active == 0U) continue;
        uint8_t mf = cu.mutation_flags;
        if (s_cult_sigil_seed_tag[ci] != cu.sigil_seed || s_cult_sigil_flag_tag[ci] != mf) {
            bool inv = (mf & 0x01U) != 0U;
            uint32_t sb = ((mf & 0x02U) != 0U) ? cu.sigil_seed_b : 0U;
            generateSigil(cu.sigil_seed, s_cult_sigil_cache[ci], inv, sb);
            s_cult_sigil_seed_tag[ci] = cu.sigil_seed;
            s_cult_sigil_flag_tag[ci] = mf;
        }
    }

    // Pre-generate 15x15 ground-etched sigils for active sector
    const SectorOverlay& ov = g_world.overlays[sec];
    for (uint8_t e = 0; e < 4U; ++e) {
        if (!ov.etched[e].active) continue;
        bool inv = false;
        uint32_t sb = 0U;
        if (ov.etched[e].cult_id < MAX_CULTS) {
            const Cult& cu = g_world.cults[ov.etched[e].cult_id];
            inv = (cu.mutation_flags & 0x01U) != 0U;
            sb  = ((cu.mutation_flags & 0x02U) != 0U) ? cu.sigil_seed_b : 0U;
        }
        generateGroundSigil15x15(ov.etched[e].sigil_seed, s_etched_cache[e], inv, sb);
    }
}

// ============================================================================
// Strip 0 (y = 0..15): Top Telemetry Bar
// Displays Sector/Biome, Era, Pop, Collective Awareness, and Wi-Fi/SD dots ONLY.
// ============================================================================
void renderTopHudStrip() {
    uint16_t hud_bg = (s_fstats.era >= 3U) ? rgb565(12, 14, 22) : ui_col::BG_DARK;
    fillRectClipped(0, 0, TFT_SCREEN_W, TFT_HUD_H, hud_bg);
    drawHLineClipped(0, 15, TFT_SCREEN_W,
                     s_fstats.eclipse ? ui_col::ACCENT_CYAN : ui_col::BORDER_DIM);

    // 1. Biome 8x8 pixel-art icon (always crisp/non-eclipse) + Sector ID (S1..S9)
    uint16_t hud_bio_lut[16];
    resolveActivePalette(s_fstats.biome, s_fstats.era, false, hud_bio_lut);
    blit4bitSprite(4, 4, 8, 8, BIOME_ICONS_8X8[s_fstats.biome], hud_bio_lut);
    char buf[24];
    snprintf(buf, sizeof(buf), "S%u %.4s",
             static_cast<unsigned>(s_fstats.active_sec + 1U),
             kBiomeShort[s_fstats.biome]);
    drawText5x7(15, 4, buf, ui_col::TEXT_MAIN);

    // 2. Day/Night + Era Compact Pill (strictly NO chronometer!)
    uint8_t dp = g_world.header.day_phase;
    const char* tod = s_fstats.eclipse ? "ECL" :
                      (dp >= 204U)     ? "NTE" :
                      (dp < 40U || dp >= 166U) ? "DSK" : "DAY";
    uint16_t tod_col = s_fstats.eclipse ? ui_col::ACCENT_MAG   :
                       (dp >= 204U)     ? ui_col::ACCENT_CYAN  :
                       (dp < 40U || dp >= 166U) ? ui_col::ACCENT_AMBER : ui_col::ACCENT_GOLD;
    fillRectClipped(64, 2, 24, 11, ui_col::BG_BTN);
    drawRectClipped(64, 2, 24, 11, tod_col);
    drawText5x7(67, 4, tod, tod_col);

    // Optional compact speed tag when paused or accelerated
    if (s_fstats.time_scale == 0U) {
        drawText5x7(91, 4, "||", ui_col::ACCENT_CORAL);
    } else if (s_fstats.time_scale >= 10U) {
        drawText5x7(91, 4, "10", ui_col::ACCENT_GOLD);
    } else if (s_fstats.time_scale >= 4U) {
        drawText5x7(91, 4, "4X", ui_col::ACCENT_GOLD);
    } else {
        snprintf(buf, sizeof(buf), "E%u", static_cast<unsigned>(s_fstats.era));
        drawText5x7(91, 4, buf, ui_col::TEXT_MUTED);
    }

    // 3. Population Counter (with subtle rare HUD erosion flicker at awareness >= 80)
    bool erosion_blink = false;
    if (s_fstats.max_awareness >= 80U) {
        if (g_world.hud_erosion_timer > 0U || ((s_frame_count % 240U) < 9U)) {
            erosion_blink = true;
        }
    }
    if (erosion_blink) {
        snprintf(buf, sizeof(buf), "WE SEE %u", static_cast<unsigned>(s_fstats.total_pop));
        uint16_t ecol = ((s_frame_count & 2U) != 0U) ? ui_col::ACCENT_CYAN : ui_col::ACCENT_MAG;
        drawText5x7(108, 4, buf, ecol);
    } else {
        snprintf(buf, sizeof(buf), "POP:%u", static_cast<unsigned>(s_fstats.total_pop));
        drawText5x7(110, 4, buf, ui_col::TEXT_MAIN);
    }

    // 4. Compact Collective Awareness Bar (x=172..228)
    drawText5x7(166, 4, "AW", ui_col::TEXT_MUTED);
    const int16_t bar_x = 181;
    const int16_t bar_y = 4;
    const int16_t bar_w = 48;
    const int16_t bar_h = 7;
    drawRectClipped(bar_x, bar_y, bar_w, bar_h, ui_col::BORDER_HI);
    fillRectClipped(static_cast<int16_t>(bar_x + 1), static_cast<int16_t>(bar_y + 1),
                    static_cast<int16_t>(bar_w - 2), static_cast<int16_t>(bar_h - 2),
                    ui_col::BG_DARK);
    uint8_t aw = (s_fstats.max_awareness > 100U) ? 100U : s_fstats.max_awareness;
    int16_t fill_w = static_cast<int16_t>((aw * (bar_w - 2)) / 100U);
    if (fill_w > 0) {
        uint16_t aw_col = (aw >= 80U) ? ui_col::ACCENT_MAG  :
                          (aw >= 50U) ? ui_col::ACCENT_CYAN :
                          (aw >= 25U) ? ui_col::ACCENT_GOLD :
                                        ui_col::ACCENT_GREEN;
        fillRectClipped(static_cast<int16_t>(bar_x + 1), static_cast<int16_t>(bar_y + 1),
                        fill_w, static_cast<int16_t>(bar_h - 2), aw_col);
    }

    // 5. Interactive Live Zoom Button Pill [1X] / [2X] (x=235..266)
    uint16_t zcol = s_zoom_2x ? ui_col::ACCENT_CYAN : ui_col::BORDER_HI;
    fillRectClipped(235, 2, 31, 11, s_zoom_2x ? ui_col::BG_BTN_ACT : ui_col::BG_BTN);
    drawRectClipped(235, 2, 31, 11, zcol);
    drawText5x7(241, 4, s_zoom_2x ? "2X-" : "1X+", s_zoom_2x ? ui_col::ACCENT_CYAN : ui_col::TEXT_MAIN);

    // 6. Wi-Fi (Cyan) & SD (Amber) Status Dots
    // Wi-Fi dot at x=276
    uint16_t wifi_col = ui_col::DOT_OFF;
    if (g_uplink.enabled) {
        bool pulse = ((s_frame_count >> 3) & 1U) != 0U;
        wifi_col = (g_uplink.sta_connected || g_uplink.ap_active)
                   ? (pulse ? ui_col::ACCENT_CYAN : blend50(ui_col::ACCENT_CYAN, ui_col::TEXT_MAIN))
                   : ui_col::ACCENT_GOLD;
    }
    fillRectClipped(274, 5, 5, 5, wifi_col);
    drawChar5x7(281, 4, 'W', g_uplink.enabled ? ui_col::ACCENT_CYAN : ui_col::TEXT_MUTED);

    // SD dot at x=298
    uint16_t sd_col = g_uplink.sd_present ? ui_col::ACCENT_AMBER : ui_col::DOT_OFF;
    fillRectClipped(296, 5, 5, 5, sd_col);
    drawChar5x7(303, 4, 'S', g_uplink.sd_present ? ui_col::ACCENT_AMBER : ui_col::TEXT_MUTED);
}

// ============================================================================
// Viewport Helpers: 4-Bit Cardinal Autotiling Mask & Terrain Sprites
// ============================================================================
inline uint8_t cardinalMaskFor(uint8_t sec, uint8_t tx, uint8_t ty, uint8_t target_t, bool match_group_bridge) {
    uint8_t mask = 0U;
    auto matches = [&](int16_t nx, int16_t ny) -> bool {
        if (nx < 0 || nx >= SECTOR_W || ny < 0 || ny >= SECTOR_H) return true; // clean screen edge
        uint8_t nt = g_world.tiles[sec][tileIndex(static_cast<uint8_t>(nx), static_cast<uint8_t>(ny))].terrain();
        if (match_group_bridge) {
            return (nt == TERRAIN_BRIDGE_LOCK || nt == TERRAIN_BRIDGE_OPEN || nt == TERRAIN_PATH);
        }
        return nt == target_t;
    };
    if (matches(tx, static_cast<int16_t>(ty - 1))) mask |= 1U; // N
    if (matches(static_cast<int16_t>(tx + 1), ty)) mask |= 2U; // E
    if (matches(tx, static_cast<int16_t>(ty + 1))) mask |= 4U; // S
    if (matches(static_cast<int16_t>(tx - 1), ty)) mask |= 8U; // W
    return mask;
}

const uint8_t* selectTerrainSprite(uint8_t terrain, uint8_t variant, uint32_t frame) {
    uint8_t f2 = static_cast<uint8_t>(((frame >> 4) + variant) & 1U);
    uint8_t f4 = static_cast<uint8_t>(((frame >> 3) + variant) & 3U);
    switch (terrain) {
        case TERRAIN_SOIL:        return TILE_SOIL[variant & 1U];
        case TERRAIN_GRASS:       return TILE_GRASS[f4];
        case TERRAIN_WATER:       return TILE_WATER[f4];
        case TERRAIN_STONE:       return TILE_STONE[variant & 1U];
        case TERRAIN_SAND:        return TILE_SAND[variant & 1U];
        case TERRAIN_MYCELIUM:    return TILE_MYCELIUM[f2];
        case TERRAIN_CIRCUIT_PAD: return TILE_CIRCUIT_PAD[f2];
        case TERRAIN_PATH:        return TILE_PATH_BASE;
        case TERRAIN_WALL:        return TILE_WALL_BASE;
        case TERRAIN_BRIDGE_LOCK: return TILE_BRIDGE_LOCK[f2];
        case TERRAIN_BRIDGE_OPEN: return TILE_BRIDGE_OPEN[f2];
        case TERRAIN_SCAR:        return TILE_SCAR[f2];
        case TERRAIN_BLIGHT:      return TILE_BLIGHT[f2];
        case TERRAIN_ANOMALY:     return TILE_ANOMALY[f4];
        case TERRAIN_RUIN_FLOOR:  return TILE_RUIN_FLOOR[variant & 1U];
        case TERRAIN_VOID:
        default:                  return TILE_VOID[f2];
    }
}

void renderViewportStrip() {
    const uint8_t sec = s_fstats.active_sec;
    const bool era3_dither = (s_fstats.era >= 3U);
    const int16_t strip_end = static_cast<int16_t>(s_cur_strip_y + s_cur_strip_h);
    const int16_t view_end  = (strip_end > TFT_DOCK_Y) ? TFT_DOCK_Y : strip_end;
    if (view_end <= TFT_VIEW_Y) return;

    // 1x Full Sector vs 2x Close-Up Camera Transform
    const uint8_t zscale = s_zoom_2x ? 2U : 1U;
    const int16_t cam_x  = s_zoom_2x ? s_cam_wx : 0;
    const int16_t cam_y  = s_zoom_2x ? s_cam_wy : 0;
    const int16_t tile_px = static_cast<int16_t>(16 * zscale);

    auto toSX = [&](int16_t wx) -> int16_t {
        return s_zoom_2x ? static_cast<int16_t>((wx - cam_x) * 2) : wx;
    };
    auto toSY = [&](int16_t wy) -> int16_t {
        return s_zoom_2x ? static_cast<int16_t>(TFT_VIEW_Y + (wy - cam_y) * 2)
                         : static_cast<int16_t>(TFT_VIEW_Y + wy);
    };

    // Visible tile bounds intersecting current DMA strip
    int16_t wy_min = static_cast<int16_t>(cam_y + (s_cur_strip_y - TFT_VIEW_Y) / zscale);
    int16_t wy_max = static_cast<int16_t>(cam_y + (view_end - 1 - TFT_VIEW_Y) / zscale);
    int16_t ty_min = static_cast<int16_t>(wy_min / 16);
    int16_t ty_max = static_cast<int16_t>(wy_max / 16);
    if (ty_min < 0) ty_min = 0;
    if (ty_max >= SECTOR_H) ty_max = SECTOR_H - 1;

    int16_t tx_min = static_cast<int16_t>(cam_x / 16);
    int16_t tx_max = static_cast<int16_t>((cam_x + (TFT_SCREEN_W - 1) / zscale) / 16);
    if (tx_min < 0) tx_min = 0;
    if (tx_max >= SECTOR_W) tx_max = SECTOR_W - 1;

    // Compact 33-byte bitset marking buildings that currently hold sleeping citizens
    uint8_t sleep_bits[33] = {};
    for (uint8_t ci = 0; ci < MAX_CREATURES; ++ci) {
        const Creature& c = g_world.creatures[ci];
        if (c.id == 0U || c.sector != sec || c.state != CSTATE_SLEEP) continue;
        if (c.x < SECTOR_W && c.y < SECTOR_H) {
            uint16_t tidx = tileIndex(c.x, c.y);
            uint8_t bid = g_world.tiles[sec][tidx].bldgId();
            if (bid != BLDG_NONE && bid != BLDG_MOSAIC_TILE) {
                sleep_bits[tidx >> 3] |= static_cast<uint8_t>(1U << (tidx & 7U));
            }
        }
    }

    // ------------------------------------------------------------------------
    // Pass A: Base Terrain Tiles, 4-Bit Autotiling, Resources & Touch Charge
    // ------------------------------------------------------------------------
    const uint8_t res_anim = static_cast<uint8_t>((s_frame_count >> 4) & 1U);
    for (int16_t ty = ty_min; ty <= ty_max; ++ty) {
        int16_t py = toSY(static_cast<int16_t>(ty * 16));
        for (int16_t tx = tx_min; tx <= tx_max; ++tx) {
            int16_t px = toSX(static_cast<int16_t>(tx * 16));
            const Tile& t = g_world.tiles[sec][tileIndex(static_cast<uint8_t>(tx), static_cast<uint8_t>(ty))];
            const uint8_t terr = t.terrain();
            const uint8_t var  = t.variant();

            const uint8_t* base_spr = selectTerrainSprite(terr, var, s_frame_count);
            blit4bitSprite(px, py, 16, 16, base_spr, s_active_lut,
                           false, false, nullptr, false, era3_dither, false, zscale);

            // 4-bit cardinal autotiled beveled borders for shorelines, paths, walls, ruins, scars, bridges
            if (terr == TERRAIN_WATER) {
                uint8_t m = cardinalMaskFor(sec, static_cast<uint8_t>(tx), static_cast<uint8_t>(ty), TERRAIN_WATER, false);
                for (uint8_t d = 0; d < 4U; ++d) {
                    if ((m & (1U << d)) == 0U) {
                        blit4bitSprite(px, py, 16, 16, AUTOTILE_SHORE[d], s_active_lut,
                                       false, true, nullptr, false, false, false, zscale);
                    }
                }
            } else if (terr == TERRAIN_PATH) {
                uint8_t m = cardinalMaskFor(sec, static_cast<uint8_t>(tx), static_cast<uint8_t>(ty), TERRAIN_PATH, true);
                for (uint8_t d = 0; d < 4U; ++d) {
                    if ((m & (1U << d)) == 0U) {
                        blit4bitSprite(px, py, 16, 16, AUTOTILE_PATH[d], s_active_lut,
                                       false, true, nullptr, false, false, false, zscale);
                    }
                }
            } else if (terr == TERRAIN_WALL) {
                uint8_t m = cardinalMaskFor(sec, static_cast<uint8_t>(tx), static_cast<uint8_t>(ty), TERRAIN_WALL, false);
                for (uint8_t d = 0; d < 4U; ++d) {
                    if ((m & (1U << d)) == 0U) {
                        blit4bitSprite(px, py, 16, 16, AUTOTILE_WALL[d], s_active_lut,
                                       false, true, nullptr, false, false, false, zscale);
                    }
                }
            } else if (terr == TERRAIN_RUIN_FLOOR || terr == TERRAIN_SCAR) {
                uint8_t m = cardinalMaskFor(sec, static_cast<uint8_t>(tx), static_cast<uint8_t>(ty), terr, false);
                for (uint8_t d = 0; d < 4U; ++d) {
                    if ((m & (1U << d)) == 0U) {
                        blit4bitSprite(px, py, 16, 16, AUTOTILE_CRACK[d], s_active_lut,
                                       false, true, nullptr, false, false, false, zscale);
                    }
                }
            } else if (terr == TERRAIN_BRIDGE_LOCK || terr == TERRAIN_BRIDGE_OPEN) {
                uint8_t m = cardinalMaskFor(sec, static_cast<uint8_t>(tx), static_cast<uint8_t>(ty), terr, true);
                for (uint8_t d = 0; d < 4U; ++d) {
                    if ((m & (1U << d)) == 0U) {
                        blit4bitSprite(px, py, 16, 16, AUTOTILE_PATH[d], s_active_lut,
                                       false, true, nullptr, false, false, false, zscale);
                    }
                }
            }

            // Flush Mosaic Floor Tile
            if (t.bldgId() == BLDG_MOSAIC_TILE) {
                blit4bitSprite(px, py, 16, 16, BLDG_SPR_MOSAIC_TILE, s_active_lut,
                               false, true, nullptr, false, false, false, zscale);
            }

            // Resource Node Overlay (when no building covers the tile)
            uint8_t rt = t.resType();
            if (rt != RES_NONE && t.resAmt() > 0U && t.bldgId() == BLDG_NONE) {
                uint8_t rf = static_cast<uint8_t>((res_anim + (var & 1U)) & 1U);
                const uint8_t* res_spr = nullptr;
                if (rt == RES_ORGANIC)      res_spr = RES_ORGANIC_SPRITE[rf];
                else if (rt == RES_CRYSTAL) res_spr = RES_CRYSTAL_SPRITE[rf];
                else if (rt == RES_CIRCUIT) res_spr = RES_CIRCUIT_SPRITE[rf];
                if (res_spr != nullptr) {
                    blit4bitSprite(px, py, 16, 16, res_spr, s_active_lut,
                                   false, true, nullptr, false, false, false, zscale);
                }
            }

            // Touch-scar luminous static charge glow when touched heavily
            if (t.touch_charge >= 48U) {
                uint16_t glow = ((s_frame_count + static_cast<uint32_t>(tx + ty)) & 4U) ? s_active_lut[15] : s_active_lut[13];
                fillRectClipped(static_cast<int16_t>(px + (3 + ((s_frame_count + static_cast<uint32_t>(tx)) & 7U)) * zscale),
                                static_cast<int16_t>(py + (3 + ((static_cast<uint32_t>(ty) * 3U) & 7U)) * zscale),
                                zscale, zscale, glow);
                if (t.touch_charge >= 120U) {
                    fillRectClipped(static_cast<int16_t>(px + (11 - (ty & 3)) * zscale),
                                    static_cast<int16_t>(py + (11 - (tx & 3)) * zscale),
                                    zscale, zscale, s_active_lut[14]);
                }
            }
        }
    }

    // ------------------------------------------------------------------------
    // Pass B: Footprints, Ground-Etched 15x15 Sigils, Ley Lines & Dim Anchor
    // ------------------------------------------------------------------------
    for (uint8_t i = 0; i < 32U; ++i) {
        const Footprint& fp = s_footprints[i];
        if (fp.ttl > 0U && fp.sector == sec) {
            int16_t fpx = toSX(static_cast<int16_t>(fp.px));
            int16_t fpy = toSY(static_cast<int16_t>(fp.py - TFT_VIEW_Y));
            darkenPx(fpx, fpy);
            darkenPx(static_cast<int16_t>(fpx + zscale), fpy);
        }
    }

    const SectorOverlay& ov = g_world.overlays[sec];
    // Etched 15x15 Ground Sigils
    for (uint8_t e = 0; e < 4U; ++e) {
        if (!ov.etched[e].active) continue;
        int16_t ex = toSX(static_cast<int16_t>(ov.etched[e].x * 16));
        int16_t ey = toSY(static_cast<int16_t>(ov.etched[e].y * 16));
        if (ey + tile_px <= s_cur_strip_y || ey >= view_end) continue;
        uint16_t sig_col = (((s_frame_count >> 3) + e) & 1U) ? s_active_lut[14] : s_active_lut[13];
        for (uint8_t ry = 0; ry < 15U; ++ry) {
            uint16_t row_bits = s_etched_cache[e][ry];
            if (row_bits == 0U) continue;
            for (uint8_t rx = 0; rx < 15U; ++rx) {
                if ((row_bits & (1U << rx)) != 0U) {
                    fillRectClipped(static_cast<int16_t>(ex + rx * zscale),
                                    static_cast<int16_t>(ey + ry * zscale),
                                    zscale, zscale, sig_col);
                }
            }
        }
    }

    // 1-px Dotted Luminous Ley Lines
    for (uint8_t l = 0; l < 4U; ++l) {
        if (!ov.ley_lines[l].active) continue;
        int16_t lx1 = toSX(static_cast<int16_t>(ov.ley_lines[l].x1 * 16 + 8));
        int16_t ly1 = toSY(static_cast<int16_t>(ov.ley_lines[l].y1 * 16 + 8));
        int16_t lx2 = toSX(static_cast<int16_t>(ov.ley_lines[l].x2 * 16 + 8));
        int16_t ly2 = toSY(static_cast<int16_t>(ov.ley_lines[l].y2 * 16 + 8));
        uint16_t lcol = ((l & 1U) == 0U) ? s_active_lut[14] : s_active_lut[15];
        drawDottedLineClipped(lx1, ly1, lx2, ly2, lcol, 3U,
                              static_cast<uint8_t>((s_frame_count >> 2) % 3U));
    }

    // Hidden NVS Dimensional Anchor shimmer
    if (g_meta.dim_anchor_active && g_meta.dim_anchor_sector == sec) {
        int16_t ax = toSX(static_cast<int16_t>(g_meta.dim_anchor_x * 16 + 8));
        int16_t ay = toSY(static_cast<int16_t>(g_meta.dim_anchor_y * 16 + 8));
        int16_t rad = static_cast<int16_t>((4 + ((s_frame_count >> 2) & 3U)) * zscale);
        drawCircleClipped(ax, ay, rad, ui_col::ACCENT_MAG, true);
    }

    // Tiny helper for floating sleep 'z' above occupied shelters or drowsy citizens
    auto drawMiniZ = [&](int16_t zx, int16_t zy, uint16_t col) {
        if (zy < TFT_VIEW_Y) return;
        drawHLineClipped(zx, zy, 3, col);
        putPx(static_cast<int16_t>(zx + 2), static_cast<int16_t>(zy + 1), col);
        putPx(static_cast<int16_t>(zx + 1), static_cast<int16_t>(zy + 2), col);
        drawHLineClipped(zx, static_cast<int16_t>(zy + 3), 3, col);
    };

    // ------------------------------------------------------------------------
    // Pass C: Y-Sorted Entities (Row-by-row, including +1 row below for 16x24 overhang!)
    // ------------------------------------------------------------------------
    int16_t ent_ty_min = (ty_min > 0) ? static_cast<int16_t>(ty_min - 1) : 0;
    int16_t ent_ty_max = (ty_max + 1 < SECTOR_H) ? static_cast<int16_t>(ty_max + 1) : (SECTOR_H - 1);

    for (int16_t ty = ent_ty_min; ty <= ent_ty_max; ++ty) {
        int16_t tile_py = toSY(static_cast<int16_t>(ty * 16));

        // 1. Buildings on row ty
        for (int16_t tx = tx_min; tx <= tx_max; ++tx) {
            uint16_t tidx = tileIndex(static_cast<uint8_t>(tx), static_cast<uint8_t>(ty));
            const Tile& t = g_world.tiles[sec][tidx];
            uint8_t bid = t.bldgId();
            if (bid == BLDG_NONE || bid == BLDG_MOSAIC_TILE) continue;

            uint8_t bh = 16U;
            const uint8_t* spr = getBuildingSprite(bid, bh);
            if (spr == nullptr) continue;

            int16_t bx = toSX(static_cast<int16_t>(tx * 16));
            int16_t by = toSY(static_cast<int16_t>(ty * 16 - (bh - 16)));
            uint8_t bstate = t.bldgState();

            blit4bitSprite(bx, by, 16, bh, spr, s_active_lut,
                           false, true, nullptr, (bstate == BSTATE_RUIN), false, false, zscale);

            // Cracked mossy ruin overlay
            if (bstate == BSTATE_RUIN || bstate == BSTATE_DAMAGED) {
                const uint8_t* ruin_ovl = (bh == 24U) ? BLDG_RUIN_OVL_16X24 : BLDG_RUIN_OVL_16X16;
                blit4bitSprite(bx, by, 16, bh, ruin_ovl, s_active_lut,
                               false, true, nullptr, false, false, false, zscale);
            }

            // Warm hearth-lit windows + gently rising 'z' when citizens are sleeping inside!
            bool has_sleeper = (sleep_bits[tidx >> 3] & (1U << (tidx & 7U))) != 0U;
            if (has_sleeper && bstate != BSTATE_RUIN) {
                bool flicker = ((s_frame_count + static_cast<uint32_t>(tx * 5)) & 15U) < 12U;
                uint16_t win_col = flicker ? ui_col::ACCENT_GOLD : ui_col::ACCENT_AMBER;
                fillRectClipped(static_cast<int16_t>(bx + 4 * zscale),
                                static_cast<int16_t>(tile_py + 8 * zscale),
                                static_cast<int16_t>(2 * zscale), static_cast<int16_t>(2 * zscale), win_col);
                fillRectClipped(static_cast<int16_t>(bx + 10 * zscale),
                                static_cast<int16_t>(tile_py + 8 * zscale),
                                static_cast<int16_t>(2 * zscale), static_cast<int16_t>(2 * zscale), win_col);
                uint8_t zrise = static_cast<uint8_t>(((s_frame_count >> 2) + static_cast<uint32_t>(tx * 3 + ty)) % 12U);
                int16_t zx = static_cast<int16_t>(bx + 11 * zscale + ((zrise >> 2) & 1));
                int16_t zy = static_cast<int16_t>(by - 2 - (zrise >> 1));
                drawMiniZ(zx, zy, ui_col::ACCENT_CYAN);
            }

            // Empowered corner aura
            if (bstate == BSTATE_EMPOWERED) {
                uint16_t eco = (((s_frame_count >> 2) + static_cast<uint32_t>(tx)) & 1U) ? s_active_lut[14] : s_active_lut[13];
                fillRectClipped(static_cast<int16_t>(bx + 1 * zscale), static_cast<int16_t>(by + 2 * zscale), zscale, zscale, eco);
                fillRectClipped(static_cast<int16_t>(bx + 14 * zscale), static_cast<int16_t>(by + 2 * zscale), zscale, zscale, eco);
            }

            // Animated rising 1-px smoke / spore motes
            if (bstate != BSTATE_RUIN &&
                (bid == BLDG_SPORE_NEST || bid == BLDG_VERT_PLANTER ||
                 bid == BLDG_ALCHEMY_BENCH || bid == BLDG_ALCHEMY_CRUCIBLE)) {
                uint8_t rise = static_cast<uint8_t>((s_frame_count + static_cast<uint32_t>(tx * 7 + ty * 3)) % 24U);
                int16_t mx = static_cast<int16_t>(bx + (7 + ((rise >> 2) & 1)) * zscale);
                int16_t my = static_cast<int16_t>(by - (rise >> 2) * zscale);
                uint16_t mcol = (bid == BLDG_ALCHEMY_BENCH || bid == BLDG_ALCHEMY_CRUCIBLE)
                                ? s_active_lut[15] : s_active_lut[14];
                if (my >= TFT_VIEW_Y) fillRectClipped(mx, my, zscale, zscale, mcol);
            }

            // Pulsing glowing spire / obelisk / antenna / totem tip
            if (bstate != BSTATE_RUIN &&
                (bid == BLDG_RESONANCE_SPIRE || bid == BLDG_DATA_OBELISK ||
                 bid == BLDG_BIO_ANTENNA || bid == BLDG_CRYSTAL_ARCHIVE ||
                 bid == BLDG_LOGIC_TOTEM)) {
                uint8_t pulse = static_cast<uint8_t>((s_frame_count + static_cast<uint32_t>(tx * 5)) & 15U);
                if (pulse < 8U) {
                    uint16_t pcol = (pulse < 4U) ? s_active_lut[14] : s_active_lut[15];
                    fillRectClipped(static_cast<int16_t>(bx + 7 * zscale), static_cast<int16_t>(by + 1 * zscale),
                                    static_cast<int16_t>(2 * zscale), zscale, pcol);
                    if (pulse < 3U && by > TFT_VIEW_Y + zscale) {
                        fillRectClipped(static_cast<int16_t>(bx + 7 * zscale), static_cast<int16_t>(by - zscale),
                                        zscale, zscale, s_active_lut[13]);
                    }
                }
            }
        }

        // 2. Monuments on row ty (if no statue building already covers tile)
        for (uint8_t m = 0; m < 4U; ++m) {
            const Monument& mon = ov.monuments[m];
            if (!mon.active || mon.y != static_cast<uint8_t>(ty)) continue;
            const Tile& mt = g_world.tiles[sec][tileIndex(mon.x, mon.y)];
            if (mt.bldgId() == BLDG_MEMORIAL_STATUE || mt.bldgId() == BLDG_MOSAIC_TILE) continue;
            int16_t mx = toSX(static_cast<int16_t>(mon.x * 16));
            if (mon.type == 0U) {
                blit4bitSprite(mx, tile_py, 16, 16, BLDG_SPR_MOSAIC_TILE, s_active_lut,
                               false, true, nullptr, false, false, false, zscale);
            } else {
                blit4bitSprite(mx, toSY(static_cast<int16_t>(ty * 16 - 8)), 16, 24,
                               BLDG_SPR_MEMORIAL_STATUE, s_active_lut,
                               false, true, nullptr, false, false, false, zscale);
            }
        }

        // 3. Wild Micro-Fauna sorted smoothly by current visual row
        static constexpr int8_t kSoftArc[16] = { 0, 1, 2, 2, 3, 3, 2, 2, 1, 0, 0, 1, 1, 2, 1, 0 };
        for (uint8_t fi = 0; fi < MAX_FAUNA; ++fi) {
            const MicroFauna& f = g_world.fauna[fi];
            if (!f.active || f.sector != sec) continue;
            int16_t fwx = static_cast<int16_t>(s_fn_vx[fi] >> 4);
            int16_t fwy = static_cast<int16_t>((s_fn_vy[fi] >> 4) - TFT_VIEW_Y);
            int16_t vis_row = static_cast<int16_t>((fwy + 4) / 16);
            if (vis_row < 0) vis_row = 0;
            if (vis_row >= SECTOR_H) vis_row = SECTOR_H - 1;
            if (vis_row != ty) continue;

            uint8_t sp = f.species % 5U;
            uint8_t fr = static_cast<uint8_t>(((s_frame_count >> 4) + f.anim_phase + fi) & 1U);
            int16_t bob = ((s_frame_count + fi * 5U) & 15U) < 8U ? 1 : 0;
            int16_t fx = toSX(fwx);
            int16_t base_fy = toSY(fwy);
            int16_t fy = toSY(static_cast<int16_t>(fwy - bob));
            if (fx + 8 * zscale <= 0 || fx >= TFT_SCREEN_W) continue;

            drawShadowEllipse(static_cast<int16_t>(fx + 4 * zscale),
                              static_cast<int16_t>(base_fy + 7 * zscale),
                              static_cast<int16_t>(3 * zscale));
            blit4bitSprite(fx, fy, 8, 8, FAUNA_SPRITES_8X8[sp][fr], s_active_lut,
                           false, true, nullptr, false, false, false, zscale);
            if (f.state == 3U) { // Revered fauna golden halo pixel
                fillRectClipped(static_cast<int16_t>(fx + 4 * zscale),
                                static_cast<int16_t>(fy - 2 * zscale),
                                zscale, zscale, s_active_lut[13]);
            }
        }

        // 4. Modular 4-Layer 12x12 Creatures sorted smoothly by visual Y row
        uint8_t bubbles_this_strip = 0U;
        for (uint8_t ci = 0; ci < MAX_CREATURES; ++ci) {
            const Creature& c = g_world.creatures[ci];
            if (c.id == 0U || c.sector != sec) continue;

            // Citizens sleeping inside a shelter stay cozy indoors (shown via warm hut windows + 'z')
            if (c.state == CSTATE_SLEEP && c.x < SECTOR_W && c.y < SECTOR_H) {
                uint8_t cbid = g_world.tiles[sec][tileIndex(c.x, c.y)].bldgId();
                if (cbid != BLDG_NONE && cbid != BLDG_MOSAIC_TILE) {
                    continue;
                }
            }

            int16_t cwx = static_cast<int16_t>(s_cr_vx[ci] >> 4);
            int16_t cwy = static_cast<int16_t>((s_cr_vy[ci] >> 4) - TFT_VIEW_Y);
            int16_t vis_row = static_cast<int16_t>((cwy + 6) / 16);
            if (vis_row < 0) vis_row = 0;
            if (vis_row >= SECTOR_H) vis_row = SECTOR_H - 1;
            if (vis_row != ty) continue;

            bool is_gliding = (s_cr_hop_phase[ci] > 0U);
            uint8_t phase = static_cast<uint8_t>((s_frame_count + c.anim_offset * 3U + ci * 7U) & 63U);
            uint8_t walk_frame = is_gliding ? static_cast<uint8_t>((s_cr_hop_phase[ci] >> 2) & 1U)
                                            : static_cast<uint8_t>((phase >> 5) & 1U);
            if (c.state == CSTATE_STASIS || c.state == CSTATE_VIGIL || c.state == CSTATE_SLEEP) walk_frame = 0U;

            // Smooth parabolic hop while gliding; gentle breathing bob while standing
            int16_t hop_y = 0;
            if (is_gliding && c.state != CSTATE_SLEEP) {
                if ((c.flags & CFLAG_DOUBLE_HOP) != 0U || c.fashion_meme == FASHION_DOUBLE_HOP) {
                    hop_y = kSoftArc[s_cr_hop_phase[ci] & 15U];
                } else {
                    hop_y = static_cast<int16_t>(kSoftArc[s_cr_hop_phase[ci] & 15U] > 0 ? 1 + (kSoftArc[s_cr_hop_phase[ci] & 15U] >> 1) : 0);
                }
            }

            int16_t cx      = toSX(cwx);
            int16_t base_cy = toSY(cwy);
            int16_t cy      = toSY(static_cast<int16_t>(cwy - hop_y));
            if (cx + 12 * zscale <= 0 || cx >= TFT_SCREEN_W) continue;
            bool flip_x = (c.flags & CFLAG_FACING_LEFT) != 0U;

            // 2-px dark elliptical drop shadow anchored smoothly under feet
            drawShadowEllipse(static_cast<int16_t>(cx + 6 * zscale),
                              static_cast<int16_t>(base_cy + 10 * zscale),
                              static_cast<int16_t>(4 * zscale));

            // Tribe accent tint + subtle old-age desaturation
            uint8_t col_idx = (c.tribe_id < MAX_TRIBES)
                              ? (g_world.tribes[c.tribe_id].color_idx % MAX_TRIBES)
                              : (c.tribe_id % MAX_TRIBES);
            uint16_t tint[3];
            getTribeTint(col_idx, s_fstats.eclipse, tint);
            bool old_age = (c.age > 2400U || c.state == CSTATE_PLAGUE);

            // Layer 1: Body silhouette (5 sub-species x 2 frames)
            uint8_t sub = c.subspecies % 5U;
            blit4bitSprite(cx, cy, 12, 12, CREATURE_BODY_12X12[sub][walk_frame],
                           s_active_lut, flip_x, true, tint, old_age, false, false, zscale);

            // Layer 2: Expressive Eyes
            uint8_t tribe_aw = (c.tribe_id < MAX_TRIBES) ? g_world.tribes[c.tribe_id].awareness : 0U;
            EyeExpression eye_expr = EYE_IDLE;
            if (c.state == CSTATE_SLEEP) {
                eye_expr = EYE_BLINK;
            } else if (tribe_aw >= 75U || c.state == CSTATE_RITUAL || (c.flags & CFLAG_DEJA_VU) != 0U) {
                eye_expr = EYE_TRANCE;
            } else if (c.state == CSTATE_FLEE || c.state == CSTATE_FIGHT ||
                       c.state == CSTATE_RAID || c.state == CSTATE_PLAGUE || s_fstats.eclipse) {
                eye_expr = EYE_ALERT;
            } else if ((c.flags & CFLAG_BLINKING) != 0U || phase == 63U) {
                eye_expr = EYE_BLINK;
            }
            blit4bitSprite(cx, cy, 12, 12, CREATURE_EYES_12X12[eye_expr], s_active_lut,
                           flip_x, true, nullptr, false, false, false, zscale);

            // Layer 3: Evolution / Politics / Fashion Trait
            TraitOverlayId trait = TRAIT_NONE;
            if ((c.flags & CFLAG_ALPHA) != 0U || c.role == ROLE_ALPHA) {
                trait = TRAIT_ALPHA_CROWN;
            } else if ((c.flags & CFLAG_ENVOY) != 0U || c.role == ROLE_ENVOY) {
                trait = TRAIT_ENVOY_HALO;
            } else {
                switch (c.fashion_meme) {
                    case FASHION_FUNGAL_CAP:  trait = TRAIT_FUNGAL_CAP;  break;
                    case FASHION_QUARTZ_CHIP: trait = TRAIT_QUARTZ_CHIP; break;
                    case FASHION_ANTENNA_FIN: trait = TRAIT_ANTENNA_FIN; break;
                    case FASHION_CREST_PLUME: trait = TRAIT_CREST_PLUME; break;
                    case FASHION_HALO_MOTE:   trait = TRAIT_ENVOY_HALO;  break;
                    case FASHION_BORDER_DOTS: trait = TRAIT_BORDER_DOTS; break;
                    default: break;
                }
            }
            if (trait != TRAIT_NONE) {
                blit4bitSprite(cx, cy, 12, 12, CREATURE_TRAITS_12X12[trait - 1U],
                               s_active_lut, flip_x, true, nullptr, false, false, false, zscale);
            }

            // Layer 4: Role / Action / Carry Overlay
            ActionOverlayId act_ovl = ACT_OVL_NONE;
            if (c.carry_type >= 1U && c.carry_type <= 5U) {
                act_ovl = static_cast<ActionOverlayId>(c.carry_type);
            } else if (c.role == ROLE_SENTINEL || c.state == CSTATE_FIGHT || c.state == CSTATE_RAID) {
                act_ovl = ACT_OVL_SENTINEL;
            } else if (c.role == ROLE_BUILDER || c.role == ROLE_TINKERER || c.state == CSTATE_BUILD) {
                act_ovl = ACT_OVL_BUILDER;
            }
            if (act_ovl != ACT_OVL_NONE) {
                blit4bitSprite(cx, cy, 12, 12, CREATURE_ACTION_12X12[act_ovl - 1U],
                               s_active_lut, flip_x, true, nullptr, false, false, false, zscale);
            }

            // State-specific crisp visual tells (Plague motes, Warband chevron, Outdoor Sleep z, Ritual glint)
            if (c.state == CSTATE_PLAGUE) {
                uint16_t pcol = rgb565(126, 232, 92);
                int16_t pmx = static_cast<int16_t>(cx + (2 + ((s_frame_count + ci * 3U) & 7U)) * zscale);
                int16_t pmy = static_cast<int16_t>(cy - (1 + ((s_frame_count >> 2) & 3U)) * zscale);
                if (pmy >= TFT_VIEW_Y) fillRectClipped(pmx, pmy, zscale, zscale, pcol);
            } else if (c.state == CSTATE_RAID || c.state == CSTATE_FIGHT) {
                int16_t rx = static_cast<int16_t>(cx + 5 * zscale);
                int16_t ry = static_cast<int16_t>(cy - 3 * zscale);
                if (ry >= TFT_VIEW_Y) {
                    uint16_t wcol = ((s_frame_count >> 2) & 1U) ? ui_col::ACCENT_CORAL : ui_col::ACCENT_GOLD;
                    fillRectClipped(rx, ry, static_cast<int16_t>(3 * zscale), zscale, wcol);
                    fillRectClipped(static_cast<int16_t>(rx + zscale), static_cast<int16_t>(ry - zscale), zscale, zscale, wcol);
                }
            } else if (c.state == CSTATE_SLEEP) {
                uint8_t zr = static_cast<uint8_t>(((s_frame_count >> 2) + ci) % 10U);
                drawMiniZ(static_cast<int16_t>(cx + 9 * zscale), static_cast<int16_t>(cy - 3 - (zr >> 1)), ui_col::ACCENT_CYAN);
            } else if (c.state == CSTATE_RITUAL && ((s_frame_count + ci * 3U) & 7U) < 4U) {
                fillRectClipped(static_cast<int16_t>(cx + 6 * zscale), static_cast<int16_t>(cy - 2 * zscale),
                                zscale, zscale, s_active_lut[14]);
            }

            // Floating Thought / Vote / Sigil Bubble (cleanly capped so screen never clutters)
            if (c.state == CSTATE_VOTE_YES || c.state == CSTATE_VOTE_NO) {
                int16_t bx = static_cast<int16_t>(cx + 2 * zscale);
                int16_t by = static_cast<int16_t>(cy - 10);
                if (by >= TFT_VIEW_Y) {
                    fillRectClipped(bx, by, 9, 9, ui_col::BG_PANEL);
                    drawRectClipped(bx, by, 9, 9, ui_col::BORDER_HI);
                    if (c.state == CSTATE_VOTE_YES) {
                        drawHLineClipped(static_cast<int16_t>(bx + 2), static_cast<int16_t>(by + 4), 5, ui_col::ACCENT_GREEN);
                        drawVLineClipped(static_cast<int16_t>(bx + 4), static_cast<int16_t>(by + 2), 5, ui_col::ACCENT_GREEN);
                    } else {
                        drawHLineClipped(static_cast<int16_t>(bx + 2), static_cast<int16_t>(by + 4), 5, ui_col::ACCENT_CORAL);
                    }
                }
            } else if (c.signal_timer > 0U && bubbles_this_strip < 2U) {
                bool is_cult_sig = ((c.signal_id & 0x80U) != 0U);
                uint8_t cid = static_cast<uint8_t>(c.signal_id & 0x7FU);
                if (is_cult_sig && cid < MAX_CULTS && g_world.cults[cid].active != 0U) {
                    int16_t bx = static_cast<int16_t>(cx - 1);
                    int16_t by = static_cast<int16_t>(cy - 14);
                    if (by >= TFT_VIEW_Y) {
                        fillRectClipped(bx, by, 13, 13, ui_col::BG_DARK);
                        drawRectClipped(bx, by, 13, 13, ui_col::ACCENT_CYAN);
                        putPx(static_cast<int16_t>(bx + 6), static_cast<int16_t>(by + 13), ui_col::ACCENT_CYAN);
                        drawSigil9x9(static_cast<int16_t>(bx + 2), static_cast<int16_t>(by + 2),
                                     s_cult_sigil_cache[cid], ui_col::ACCENT_GOLD, false, 0, 1);
                        ++bubbles_this_strip;
                    }
                } else if (!is_cult_sig && c.signal_id < NUM_SIGNALS) {
                    int16_t bx = static_cast<int16_t>(cx + 1);
                    int16_t by = static_cast<int16_t>(cy - 11);
                    if (by >= TFT_VIEW_Y) {
                        fillRectClipped(bx, by, 10, 10, ui_col::BG_DARK);
                        drawRectClipped(bx, by, 10, 10, ui_col::ACCENT_GOLD);
                        drawSignalIcon6x6(static_cast<int16_t>(bx + 2), static_cast<int16_t>(by + 2),
                                          c.signal_id, ui_col::ACCENT_CYAN);
                        ++bubbles_this_strip;
                    }
                }
            }
        }

        // 5. Caravan Markers on row ty
        for (uint8_t cv = 0; cv < 2U; ++cv) {
            const CaravanMarker& cm = ov.caravans[cv];
            if (!cm.active || cm.y != static_cast<uint8_t>(ty)) continue;
            int16_t mx = toSX(static_cast<int16_t>(cm.x * 16 + 4));
            int16_t my = toSY(static_cast<int16_t>(ty * 16 + 5 - ((s_frame_count >> 3) & 1)));
            uint16_t ccol = (cm.kind == 0U) ? ui_col::ACCENT_GOLD :
                            (cm.kind == 1U) ? ui_col::ACCENT_MAG  :
                                              ui_col::ACCENT_CYAN;
            drawShadowEllipse(static_cast<int16_t>(mx + 4 * zscale),
                              static_cast<int16_t>(tile_py + 13 * zscale),
                              static_cast<int16_t>(4 * zscale));
            fillRectClipped(mx, my, static_cast<int16_t>(8 * zscale), static_cast<int16_t>(6 * zscale), s_active_lut[1]);
            fillRectClipped(static_cast<int16_t>(mx + zscale), static_cast<int16_t>(my + zscale),
                            static_cast<int16_t>(6 * zscale), static_cast<int16_t>(4 * zscale), ccol);
            fillRectClipped(static_cast<int16_t>(mx + 2 * zscale), static_cast<int16_t>(my + 2 * zscale),
                            zscale, zscale, ui_col::TEXT_MAIN);
        }
    }

    // ------------------------------------------------------------------------
    // Pass D: Active Signal Ripples, Smite/Combat VFX, Weather, Ghosts & Zoom UI
    // ------------------------------------------------------------------------
    if (g_world.active_signal_timer > 0U && g_world.active_signal_sector == sec) {
        int16_t sx = toSX(static_cast<int16_t>(g_world.active_signal_x * 16 + 8));
        int16_t sy = toSY(static_cast<int16_t>(g_world.active_signal_y * 16 + 8));
        uint8_t age = static_cast<uint8_t>((g_world.active_signal_timer < 40U)
                                           ? (40U - g_world.active_signal_timer) : 1U);
        int16_t r1 = static_cast<int16_t>((4 + ((age * 3U) % 52U)) * zscale);
        int16_t r2 = static_cast<int16_t>(r1 > 12 * zscale ? r1 - 12 * zscale : 0);
        uint16_t scol = ((g_world.active_signal_id & 0x80U) != 0U)
                        ? ui_col::ACCENT_MAG : ui_col::ACCENT_CYAN;
        drawCircleClipped(sx, sy, r1, scol, true);
        if (r2 > 2) drawCircleClipped(sx, sy, r2, ui_col::ACCENT_GOLD, true);
    }

    // Transient God-Power, Combat, Death & Conquest Visual FX
    for (uint8_t vi = 0; vi < 10U; ++vi) {
        const VisualFx& fx = s_vfx[vi];
        if (!fx.active || fx.sector != sec) continue;
        int16_t vx = toSX(static_cast<int16_t>(fx.x * 16 + 8));
        int16_t vy = toSY(static_cast<int16_t>(fx.y * 16 + 8));
        uint8_t prog = (fx.max_ttl > fx.ttl) ? static_cast<uint8_t>(fx.max_ttl - fx.ttl) : 0U;

        switch (fx.kind) {
            case VFX_LIGHTNING: {
                // Jagged bolt descending from sky to target + flash ring
                int16_t cur_x = vx;
                for (int16_t seg_y = TFT_VIEW_Y; seg_y < vy; seg_y = static_cast<int16_t>(seg_y + 10)) {
                    int16_t nxt_y = (seg_y + 10 > vy) ? vy : static_cast<int16_t>(seg_y + 10);
                    int16_t nxt_x = (nxt_y == vy) ? vx : static_cast<int16_t>(vx + ((((seg_y / 10) + prog) & 1) ? 4 : -4));
                    drawDottedLineClipped(cur_x, seg_y, nxt_x, nxt_y, ui_col::TEXT_MAIN, 1U, 0U);
                    drawDottedLineClipped(static_cast<int16_t>(cur_x + 1), seg_y, static_cast<int16_t>(nxt_x + 1), nxt_y, ui_col::ACCENT_CYAN, 1U, 0U);
                    cur_x = nxt_x;
                }
                int16_t r = static_cast<int16_t>((3 + prog) * zscale);
                drawCircleClipped(vx, vy, r, ui_col::ACCENT_CYAN, false);
                if (prog < 6U) {
                    fillRectClipped(static_cast<int16_t>(vx - 3 * zscale), static_cast<int16_t>(vy - 3 * zscale),
                                    static_cast<int16_t>(6 * zscale), static_cast<int16_t>(6 * zscale), ui_col::TEXT_MAIN);
                }
                break;
            }
            case VFX_PLAGUE: {
                uint16_t pcol = rgb565(120, 236, 92);
                int16_t r = static_cast<int16_t>((4 + (prog >> 1)) * zscale);
                drawCircleClipped(vx, vy, r, pcol, true);
                if (r > 6) drawCircleClipped(vx, vy, static_cast<int16_t>(r - 5), ui_col::ACCENT_GREEN, true);
                break;
            }
            case VFX_METEOR: {
                if (prog < 8U) {
                    int16_t rem = static_cast<int16_t>(8 - prog);
                    int16_t mx = static_cast<int16_t>(vx - rem * 7);
                    int16_t my = static_cast<int16_t>(vy - rem * 9);
                    drawDottedLineClipped(mx, my, static_cast<int16_t>(mx - 12), static_cast<int16_t>(my - 14), ui_col::ACCENT_AMBER, 1U, 0U);
                    fillRectClipped(static_cast<int16_t>(mx - 3), static_cast<int16_t>(my - 3), 6, 6, ui_col::ACCENT_GOLD);
                    fillRectClipped(static_cast<int16_t>(mx - 2), static_cast<int16_t>(my - 2), 4, 4, ui_col::ACCENT_CORAL);
                } else {
                    int16_t br = static_cast<int16_t>((prog - 6) * 2 * zscale);
                    drawCircleClipped(vx, vy, br, ui_col::ACCENT_CORAL, false);
                    if (br > 5) drawCircleClipped(vx, vy, static_cast<int16_t>(br - 4), ui_col::ACCENT_GOLD, true);
                }
                break;
            }
            case VFX_ERASE: {
                // Simulation-theory glitch wireframe collapsing over erased coordinates
                int16_t half = static_cast<int16_t>(((20U - prog) >> 1) * zscale + 2);
                uint16_t ecol = ((prog & 1U) == 0U) ? ui_col::ACCENT_CYAN : ui_col::ACCENT_MAG;
                drawRectClipped(static_cast<int16_t>(vx - half), static_cast<int16_t>(vy - half),
                                static_cast<int16_t>(half * 2), static_cast<int16_t>(half * 2), ecol);
                drawHLineClipped(static_cast<int16_t>(vx - half - 3), vy, static_cast<int16_t>(half * 2 + 6), ui_col::TEXT_MAIN);
                break;
            }
            case VFX_BLESS: {
                int16_t rise = static_cast<int16_t>(prog * zscale);
                int16_t r = static_cast<int16_t>((4 + (prog >> 1)) * zscale);
                drawCircleClipped(vx, vy, r, ui_col::ACCENT_GOLD, true);
                drawHLineClipped(static_cast<int16_t>(vx - 3 * zscale), static_cast<int16_t>(vy - rise), static_cast<int16_t>(7 * zscale), ui_col::ACCENT_GREEN);
                drawVLineClipped(vx, static_cast<int16_t>(vy - rise - 3 * zscale), static_cast<int16_t>(7 * zscale), ui_col::ACCENT_GOLD);
                break;
            }
            case VFX_CLASH: {
                int16_t sp = static_cast<int16_t>((3 + (prog >> 1)) * zscale);
                drawDottedLineClipped(static_cast<int16_t>(vx - sp), static_cast<int16_t>(vy - sp),
                                      static_cast<int16_t>(vx + sp), static_cast<int16_t>(vy + sp), ui_col::ACCENT_CORAL, 1U, 0U);
                drawDottedLineClipped(static_cast<int16_t>(vx + sp), static_cast<int16_t>(vy - sp),
                                      static_cast<int16_t>(vx - sp), static_cast<int16_t>(vy + sp), ui_col::ACCENT_GOLD, 1U, 0U);
                break;
            }
            case VFX_DEATH: {
                int16_t wy_off = static_cast<int16_t>(vy - prog);
                if (wy_off >= TFT_VIEW_Y) {
                    putPx(vx, wy_off, ui_col::TEXT_MUTED);
                    putPx(static_cast<int16_t>(vx - 1), static_cast<int16_t>(wy_off + 2), ui_col::BORDER_HI);
                    putPx(static_cast<int16_t>(vx + 1), static_cast<int16_t>(wy_off + 2), ui_col::BORDER_HI);
                }
                break;
            }
            case VFX_CONQUER: {
                int16_t r = static_cast<int16_t>((5 + prog) * zscale);
                drawCircleClipped(vx, vy, r, ui_col::ACCENT_GOLD, false);
                if (r > 4) drawCircleClipped(vx, vy, static_cast<int16_t>(r - 3), ui_col::ACCENT_CORAL, true);
                break;
            }
            default:
                break;
        }
    }

    // Weather particles (Bloom pollen / Surge sparks / Drought dust)
    if (s_fstats.weather == WEATHER_BLOOM ||
        s_fstats.weather == WEATHER_SURGE ||
        s_fstats.weather == WEATHER_DROUGHT) {
        uint16_t pcol = (s_fstats.weather == WEATHER_BLOOM) ? ui_col::ACCENT_GOLD :
                        (s_fstats.weather == WEATHER_SURGE) ? ui_col::ACCENT_CYAN :
                                                              s_active_lut[5];
        for (uint8_t p = 0; p < 12U; ++p) {
            int16_t wx = static_cast<int16_t>((p * 37U + s_frame_count * (1U + (p & 1U))) % 320U);
            int16_t wy = static_cast<int16_t>(TFT_VIEW_Y + ((p * 29U + (s_frame_count >> 1)) % TFT_VIEW_H));
            putPx(wx, wy, pcol);
            if (s_fstats.weather == WEATHER_SURGE && ((s_frame_count + p) & 7U) == 0U) {
                putPx(static_cast<int16_t>(wx + 1), static_cast<int16_t>(wy + 1), ui_col::ACCENT_MAG);
            }
        }
    }

    // Hidden NVS Ghost Coordinate Glitch Flickers (haunting lost structures from rewound timelines)
    for (uint8_t gi = 0; gi < MAX_GHOSTS; ++gi) {
        const GhostCoord& gc = g_meta.ghost_coords[gi];
        if (!gc.active || gc.sector != sec) continue;
        // Periodic ghostly burst (visible ~12 frames every ~96 frames)
        uint32_t gphase = (s_frame_count + gi * 23U) & 95U;
        if (gphase < 12U) {
            uint8_t gh = 16U;
            const uint8_t* gspr = getBuildingSprite(gc.bldg_id, gh);
            if (gspr != nullptr) {
                int16_t jitter = static_cast<int16_t>(((s_frame_count & 3U) == 0U) ? 1 : -1);
                int16_t gx = static_cast<int16_t>(toSX(static_cast<int16_t>(gc.x * 16)) + jitter);
                int16_t gy = toSY(static_cast<int16_t>(gc.y * 16 - (gh - 16)));
                blit4bitSprite(gx, gy, 16, gh, gspr, s_active_lut,
                               false, true, nullptr, false, false, true, zscale);
            }
        }
    }

    // Target reticle on inspected tile
    if (s_inspect_open && s_inspect_sec == sec) {
        int16_t rx = toSX(static_cast<int16_t>(s_inspect_tx * 16));
        int16_t ry = toSY(static_cast<int16_t>(s_inspect_ty * 16));
        int16_t sz = tile_px;
        uint16_t rcol = ((s_frame_count >> 3) & 1U) ? ui_col::ACCENT_GOLD : ui_col::ACCENT_CYAN;
        drawHLineClipped(rx, ry, 5, rcol);
        drawVLineClipped(rx, ry, 5, rcol);
        drawHLineClipped(static_cast<int16_t>(rx + sz - 5), ry, 5, rcol);
        drawVLineClipped(static_cast<int16_t>(rx + sz - 1), ry, 5, rcol);
        drawHLineClipped(rx, static_cast<int16_t>(ry + sz - 1), 5, rcol);
        drawVLineClipped(rx, static_cast<int16_t>(ry + sz - 5), 5, rcol);
        drawHLineClipped(static_cast<int16_t>(rx + sz - 5), static_cast<int16_t>(ry + sz - 1), 5, rcol);
        drawVLineClipped(static_cast<int16_t>(rx + sz - 1), static_cast<int16_t>(ry + sz - 5), 5, rcol);
    }

    // 2x Zoom directional pan chevrons on edges (when no modal covers viewport)
    bool no_modal = (!g_absence.pending && s_selected_tool != TOOL_MAP &&
                     s_selected_tool != TOOL_SYS && !s_inspect_open && !s_sig_picker_open);
    if (s_zoom_2x && no_modal) {
        if (s_cam_wx > 0) {
            drawPanelBox(2, 110, 13, 20, ui_col::BG_DARK, ui_col::ACCENT_CYAN);
            drawChar5x7(6, 117, '<', ui_col::ACCENT_CYAN);
        }
        if (s_cam_wx < 160) {
            drawPanelBox(305, 110, 13, 20, ui_col::BG_DARK, ui_col::ACCENT_CYAN);
            drawChar5x7(309, 117, '>', ui_col::ACCENT_CYAN);
        }
        if (s_cam_wy > 0) {
            drawPanelBox(150, 18, 20, 13, ui_col::BG_DARK, ui_col::ACCENT_CYAN);
            drawChar5x7(157, 21, '^', ui_col::ACCENT_CYAN);
        }
        if (s_cam_wy < 104) {
            drawPanelBox(150, 209, 20, 13, ui_col::BG_DARK, ui_col::ACCENT_CYAN);
            drawChar5x7(157, 212, 'v', ui_col::ACCENT_CYAN);
        }
    }

    // Compact active sub-mode pill above dock (when no blocking modal is open)
    if (no_modal) {
        if (s_selected_tool == TOOL_DROP) {
            char cbuf[16];
            snprintf(cbuf, sizeof(cbuf), "CARE:%s", kCareNames[s_care_mode % 4U]);
            uint16_t rcol = (s_care_mode == 0U) ? ui_col::ACCENT_GREEN :
                            (s_care_mode == 1U) ? ui_col::ACCENT_CYAN  :
                            (s_care_mode == 2U) ? ui_col::ACCENT_GOLD  : ui_col::ACCENT_AMBER;
            drawPanelBox(234, 209, 82, 13, ui_col::BG_DARK, rcol);
            drawText5x7(240, 212, cbuf, rcol);
        } else if (s_selected_tool == TOOL_EDIT) {
            drawPanelBox(240, 209, 76, 13, ui_col::BG_DARK, ui_col::ACCENT_GOLD);
            drawText5x7(245, 212, "WALL/BRDG", ui_col::ACCENT_GOLD);
        } else if (s_selected_tool == TOOL_SMITE) {
            char sbuf[16];
            uint16_t scol = ui_col::ACCENT_CORAL;
            if (s_kill_is_sig) {
                scol = ui_col::ACCENT_MAG;
                if ((s_selected_sig & 0x80U) != 0U) {
                    snprintf(sbuf, sizeof(sbuf), "SIG:C%u", static_cast<unsigned>((s_selected_sig & 0x7FU) + 1U));
                } else {
                    snprintf(sbuf, sizeof(sbuf), "SIG:%s", kSigNames[s_selected_sig % NUM_SIGNALS]);
                }
            } else {
                scol = (s_smite_mode == 5U) ? ui_col::ACCENT_GREEN :
                       (s_smite_mode == 3U) ? ui_col::ACCENT_CYAN  : ui_col::ACCENT_CORAL;
                snprintf(sbuf, sizeof(sbuf), "KILL:%s", kSmiteNames[s_smite_mode % 6U]);
            }
            drawPanelBox(244, 209, 72, 13, ui_col::BG_DARK, scol);
            drawText5x7(250, 212, sbuf, scol);
        }
    }
}

// ============================================================================
// Modal Overlays (Rendered Directly Through the SAME 320x32 Strip Buffer!)
// ============================================================================

// 1. 3x3 World Map Modal (TOOL_MAP)
void renderMapModal() {
    drawPanelBox(18, 20, 284, 200, ui_col::BG_PANEL, ui_col::BORDER_HI);
    drawText5x7(28, 26, "WORLD MAP 3X3 (TAP SECTOR / BRIDGE)", ui_col::ACCENT_GOLD);

    // 3x3 sector grid geometry: cards 80x48 with 10 px gaps (cols x=28,118,208; rows y=40,98,156)
    static constexpr int16_t kColX[3] = { 28, 118, 208 };
    static constexpr int16_t kRowY[3] = { 40, 98, 156 };
    static constexpr int16_t kCardW   = 80;
    static constexpr int16_t kCardH   = 48;

    // Draw 12 bridge connectors first
    for (uint8_t b = 0; b < NUM_BRIDGES; ++b) {
        uint8_t sA, sB;
        bridgeEndpoints(b, sA, sB);
        bool open = (g_world.header.bridge_mask & (1U << b)) != 0U;
        uint16_t bcol = open ? ui_col::ACCENT_CYAN : ui_col::ACCENT_CORAL;
        if (b < 6U) {
            // Horizontal bridge between sA and sB
            uint8_t row = sA / 3U;
            uint8_t col = sA % 3U;
            int16_t bx = static_cast<int16_t>(kColX[col] + kCardW);
            int16_t by = static_cast<int16_t>(kRowY[row] + kCardH / 2 - 3);
            if (open) {
                fillRectClipped(bx, by, 10, 6, bcol);
            } else {
                drawRectClipped(bx, by, 10, 6, bcol);
                drawHLineClipped(static_cast<int16_t>(bx + 2), static_cast<int16_t>(by + 3), 6, bcol);
            }
        } else {
            // Vertical bridge between sA and sB
            uint8_t row = sA / 3U;
            uint8_t col = sA % 3U;
            int16_t bx = static_cast<int16_t>(kColX[col] + kCardW / 2 - 4);
            int16_t by = static_cast<int16_t>(kRowY[row] + kCardH);
            if (open) {
                fillRectClipped(bx, by, 8, 10, bcol);
            } else {
                drawRectClipped(bx, by, 8, 10, bcol);
                drawVLineClipped(static_cast<int16_t>(bx + 4), static_cast<int16_t>(by + 2), 6, bcol);
            }
        }
    }

    // Draw 9 sector cards
    for (uint8_t s = 0; s < WORLD_SECTORS; ++s) {
        uint8_t r = s / 3U;
        uint8_t c = s % 3U;
        int16_t x = kColX[c];
        int16_t y = kRowY[r];
        uint8_t bio = g_world.sector_biomes[s] % BIOME_COUNT;
        uint16_t sec_lut[16];
        resolveActivePalette(bio, s_fstats.sec_era[s], false, sec_lut);

        bool is_act = (s == s_fstats.active_sec);
        uint16_t brd = is_act ? ui_col::ACCENT_GOLD : ui_col::BORDER_DIM;
        fillRectClipped(x, y, kCardW, kCardH, darken50(sec_lut[2]));
        fillRectClipped(x, y, kCardW, 13, sec_lut[3]);
        drawRectClipped(x, y, kCardW, kCardH, brd);
        if (is_act) {
            drawRectClipped(static_cast<int16_t>(x + 1), static_cast<int16_t>(y + 1),
                            static_cast<int16_t>(kCardW - 2), static_cast<int16_t>(kCardH - 2), brd);
        }

        blit4bitSprite(static_cast<int16_t>(x + 3), static_cast<int16_t>(y + 3),
                       8, 8, BIOME_ICONS_8X8[bio], sec_lut);
        char lbl[20];
        snprintf(lbl, sizeof(lbl), "S%u %.4s", static_cast<unsigned>(s + 1U), kBiomeShort[bio]);
        drawText5x7(static_cast<int16_t>(x + 14), static_cast<int16_t>(y + 3), lbl, ui_col::TEXT_MAIN);

        snprintf(lbl, sizeof(lbl), "P:%u E%u",
                 static_cast<unsigned>(s_fstats.sec_pop[s]),
                 static_cast<unsigned>(s_fstats.sec_era[s]));
        drawText5x7(static_cast<int16_t>(x + 5), static_cast<int16_t>(y + 18), lbl, ui_col::TEXT_MAIN);

        // Cult & Awareness indicators
        if (s_fstats.sec_has_cult[s] != 0U) {
            drawText5x7(static_cast<int16_t>(x + 5), static_cast<int16_t>(y + 30), "CULT", ui_col::ACCENT_MAG);
        } else {
            drawText5x7(static_cast<int16_t>(x + 5), static_cast<int16_t>(y + 30), "WILD", ui_col::TEXT_MUTED);
        }
        // Mini awareness bar at bottom of card
        int16_t aw_w = static_cast<int16_t>((s_fstats.sec_aw[s] * (kCardW - 10)) / 100U);
        fillRectClipped(static_cast<int16_t>(x + 5), static_cast<int16_t>(y + 41),
                        static_cast<int16_t>(kCardW - 10), 3, ui_col::BG_DARK);
        if (aw_w > 0) {
            fillRectClipped(static_cast<int16_t>(x + 5), static_cast<int16_t>(y + 41),
                            aw_w, 3, ui_col::ACCENT_CYAN);
        }
    }
}

// 2. Inspect Card Modal (TOOL_EYE)
void renderInspectCard() {
    drawPanelBox(16, 36, 288, 152, ui_col::BG_PANEL, ui_col::ACCENT_CYAN);

    // Close [X] button top-right of card: (278..298, 40..58)
    fillRectClipped(278, 40, 20, 16, ui_col::BG_BTN);
    drawRectClipped(278, 40, 20, 16, ui_col::ACCENT_CORAL);
    drawText5x7(285, 45, "X", ui_col::ACCENT_CORAL);

    char buf[56];
    if (s_inspect_kind == INSP_CREATURE) {
        const Creature* found = nullptr;
        for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
            if (g_world.creatures[i].id == s_inspect_id && g_world.creatures[i].id != 0U) {
                found = &g_world.creatures[i];
                break;
            }
        }
        if (found == nullptr) {
            drawText5x7(28, 52, "CREATURE NO LONGER PRESENT", ui_col::TEXT_MUTED);
            return;
        }
        const Creature& c = *found;
        const char* tr_name = (c.tribe_id < MAX_TRIBES && g_world.tribes[c.tribe_id].name[0] != '\0')
                              ? g_world.tribes[c.tribe_id].name : "WANDERER";
        const char* rl_name = kRoleNames[c.role % 10U];
        const char* sp_name = kSubSpeciesNames[c.subspecies % 5U];

        snprintf(buf, sizeof(buf), "CITIZEN #%u - %.15s", static_cast<unsigned>(c.id), tr_name);
        drawText5x7(26, 45, buf, ui_col::ACCENT_GOLD, 1, 38);
        drawHLineClipped(24, 58, 272, ui_col::BORDER_DIM);

        // Left preview frame: 9x9 procedural cult sigil (2x scale = 18x18) or creature sprite
        drawPanelBox(26, 66, 44, 44, ui_col::BG_DARK, ui_col::BORDER_HI);
        if (c.cult_id < MAX_CULTS && g_world.cults[c.cult_id].active != 0U) {
            drawSigil9x9(39, 79, s_cult_sigil_cache[c.cult_id], ui_col::ACCENT_CYAN, false, 0, 2);
        } else {
            uint16_t tint[3];
            uint8_t col_idx = (c.tribe_id < MAX_TRIBES) ? g_world.tribes[c.tribe_id].color_idx : 0U;
            getTribeTint(col_idx, false, tint);
            blit4bitSprite(42, 82, 12, 12, CREATURE_BODY_12X12[c.subspecies % 5U][0],
                           s_active_lut, false, true, tint);
            blit4bitSprite(42, 82, 12, 12, CREATURE_EYES_12X12[EYE_IDLE], s_active_lut);
        }

        // Right telemetry lines (Role, Live State, Energy & Morale)
        snprintf(buf, sizeof(buf), "ROLE:%s (%s)", rl_name, sp_name);
        drawText5x7(78, 66, buf, ui_col::TEXT_MAIN, 1, 35);

        const char* st_name = kStateNames[c.state % 19U];
        uint16_t st_col = (c.state == CSTATE_PLAGUE || c.state == CSTATE_FIGHT || c.state == CSTATE_RAID)
                          ? ui_col::ACCENT_CORAL :
                          (c.state == CSTATE_SLEEP || c.state == CSTATE_RITUAL)
                          ? ui_col::ACCENT_CYAN : ui_col::ACCENT_GOLD;
        snprintf(buf, sizeof(buf), "STATE: %s", st_name);
        drawText5x7(78, 78, buf, st_col, 1, 35);

        snprintf(buf, sizeof(buf), "ENG:%u  MOR:%u  AGE:%u",
                 static_cast<unsigned>(c.energy), static_cast<unsigned>(c.morale),
                 static_cast<unsigned>(c.age / 10U));
        drawText5x7(78, 90, buf, ui_col::ACCENT_GREEN, 1, 35);

        // Energy progress bar
        drawRectClipped(78, 102, 120, 7, ui_col::BORDER_HI);
        int16_t ew = static_cast<int16_t>((c.energy * 118U) / 255U);
        if (ew > 0) fillRectClipped(79, 103, ew, 5, ui_col::ACCENT_GREEN);

        if (c.cult_id < MAX_CULTS && g_world.cults[c.cult_id].active != 0U) {
            snprintf(buf, sizeof(buf), "SECT: %.28s", g_world.cults[c.cult_id].name);
            drawText5x7(26, 120, buf, ui_col::ACCENT_MAG, 1, 42);
        } else {
            drawText5x7(26, 120, "ORDER: SECULAR CITIZEN", ui_col::TEXT_MUTED);
        }

        // Tappable [ENVOY] button: (26..114, 146..176)
        bool is_envoy = ((c.flags & CFLAG_ENVOY) != 0U || c.role == ROLE_ENVOY);
        uint16_t ebtn_col = is_envoy ? ui_col::ACCENT_GOLD : ui_col::ACCENT_CYAN;
        drawPanelBox(26, 146, 88, 30, is_envoy ? ui_col::BG_BTN_ACT : ui_col::BG_BTN, ebtn_col);
        drawText5x7(36, 158, is_envoy ? "ENVOY ON" : "ENVOY", ebtn_col);

        // Tappable [SMITE] button: (120..204, 146..176) — Instant Lightning Kill
        drawPanelBox(120, 146, 84, 30, ui_col::BG_BTN, ui_col::ACCENT_CORAL);
        drawText5x7(146, 158, "SMITE", ui_col::ACCENT_CORAL);

        // Tappable [CLOSE] button: (210..294, 146..176)
        drawPanelBox(210, 146, 84, 30, ui_col::BG_BTN, ui_col::BORDER_HI);
        drawText5x7(237, 158, "CLOSE", ui_col::TEXT_MAIN);
    } else if (s_inspect_kind == INSP_FAUNA && s_inspect_id < MAX_FAUNA) {
        const MicroFauna& f = g_world.fauna[s_inspect_id];
        snprintf(buf, sizeof(buf), "FAUNA: %s", kFaunaNames[f.species % 5U]);
        drawText5x7(26, 48, buf, ui_col::ACCENT_GOLD);
        drawHLineClipped(24, 62, 272, ui_col::BORDER_DIM);

        const char* st = (f.state == 0U) ? "ROAMING WILD" :
                         (f.state == 1U) ? "TAMED IN PEN" :
                         (f.state == 2U) ? "FLEEING" : "REVERED";
        snprintf(buf, sizeof(buf), "STATE: %s", st);
        drawText5x7(28, 76, buf, ui_col::TEXT_MAIN);
        snprintf(buf, sizeof(buf), "ENERGY: %u/255  POS:(%u,%u)",
                 static_cast<unsigned>(f.energy), static_cast<unsigned>(f.x), static_cast<unsigned>(f.y));
        drawText5x7(28, 96, buf, ui_col::ACCENT_GREEN);

        drawPanelBox(174, 146, 120, 30, ui_col::BG_BTN, ui_col::BORDER_HI);
        drawText5x7(216, 158, "CLOSE", ui_col::TEXT_MAIN);
    } else {
        // Building or Tile inspection
        const Tile& t = g_world.tiles[s_inspect_sec][tileIndex(s_inspect_tx, s_inspect_ty)];
        uint8_t bid = t.bldgId();
        if (bid != BLDG_NONE && bid < BLDG_COUNT) {
            snprintf(buf, sizeof(buf), "STRUCTURE: %s", kBldgNames[bid]);
            drawText5x7(26, 48, buf, ui_col::ACCENT_GOLD);
        } else {
            snprintf(buf, sizeof(buf), "TERRAIN: %s (%u,%u)",
                     kTerrainNames[t.terrain() & 0x0FU],
                     static_cast<unsigned>(s_inspect_tx), static_cast<unsigned>(s_inspect_ty));
            drawText5x7(26, 48, buf, ui_col::ACCENT_GOLD);
        }
        drawHLineClipped(24, 62, 272, ui_col::BORDER_DIM);

        const char* rname = (t.resType() == RES_ORGANIC) ? "ORGANIC" :
                            (t.resType() == RES_CRYSTAL) ? "CRYSTAL" :
                            (t.resType() == RES_CIRCUIT) ? "CIRCUIT" : "NONE";
        snprintf(buf, sizeof(buf), "RESOURCE: %s (QTY %u)", rname, static_cast<unsigned>(t.resAmt()));
        drawText5x7(28, 76, buf, ui_col::TEXT_MAIN);

        const char* bst = (t.bldgState() == BSTATE_NORMAL) ? "INTACT" :
                          (t.bldgState() == BSTATE_DAMAGED) ? "DAMAGED" :
                          (t.bldgState() == BSTATE_RUIN) ? "RUINED" : "EMPOWERED";
        if (bid != BLDG_NONE) {
            snprintf(buf, sizeof(buf), "CONDITION: %s", bst);
            drawText5x7(28, 94, buf, ui_col::ACCENT_CYAN);
        }
        snprintf(buf, sizeof(buf), "TOUCH CHARGE: %u/255", static_cast<unsigned>(t.touch_charge));
        drawText5x7(28, 114, buf, (t.touch_charge > 80U) ? ui_col::ACCENT_MAG : ui_col::TEXT_MUTED);

        drawPanelBox(174, 146, 120, 30, ui_col::BG_BTN, ui_col::BORDER_HI);
        drawText5x7(216, 158, "CLOSE", ui_col::TEXT_MAIN);
    }
}

// 3. God-Powers (Smite / Kill / War / Peace) + Signal Picker Bar (TOOL_SMITE)
void renderSigPicker() {
    drawPanelBox(6, 148, 308, 74, ui_col::BG_PANEL, ui_col::ACCENT_CORAL);
    drawText5x7(14, 154, "GOD POWERS (KILL/WAR)  +  SIGNALS", ui_col::ACCENT_GOLD);

    // Row 1 (y = 166..188): 6 Smite/Kill & Diplomacy Modes (BOLT, PLAG, METR, VOID, WAR, PEAC)
    for (uint8_t i = 0; i < 6U; ++i) {
        int16_t bx = static_cast<int16_t>(12 + i * 50);
        bool sel = (!s_kill_is_sig && s_smite_mode == i);
        uint16_t col = (i == 5U) ? ui_col::ACCENT_GREEN :
                       (i == 3U) ? ui_col::ACCENT_CYAN  :
                       (i == 4U) ? ui_col::ACCENT_AMBER : ui_col::ACCENT_CORAL;
        drawPanelBox(bx, 166, 46, 22, sel ? ui_col::BG_BTN_ACT : ui_col::BG_BTN,
                     sel ? col : ui_col::BORDER_DIM);
        drawText5x7(static_cast<int16_t>(bx + 11), 174, kSmiteNames[i], sel ? col : ui_col::TEXT_MAIN);
    }

    // Row 2 (y = 193..215): 4 Neutral Signals + up to 2 Active Cult Sigils (or 6 neutral signals)
    uint8_t active_cults[2] = { 0xFFU, 0xFFU };
    uint8_t cult_cnt = 0U;
    for (uint8_t ci = 0; ci < MAX_CULTS && cult_cnt < 2U; ++ci) {
        if (g_world.cults[ci].active == 1U) active_cults[cult_cnt++] = ci;
    }
    uint8_t sig_slots = static_cast<uint8_t>(6U - cult_cnt);
    for (uint8_t i = 0; i < sig_slots; ++i) {
        int16_t bx = static_cast<int16_t>(12 + i * 50);
        bool sel = (s_kill_is_sig && s_selected_sig == i);
        drawPanelBox(bx, 193, 46, 22, sel ? ui_col::BG_BTN_ACT : ui_col::BG_BTN,
                     sel ? ui_col::ACCENT_CYAN : ui_col::BORDER_DIM);
        drawSignalIcon6x6(static_cast<int16_t>(bx + 5), 201, i, ui_col::ACCENT_CYAN);
        drawText5x7(static_cast<int16_t>(bx + 15), 201, kSigNames[i], ui_col::TEXT_MAIN);
    }
    for (uint8_t k = 0; k < cult_cnt; ++k) {
        uint8_t ci = active_cults[k];
        int16_t bx = static_cast<int16_t>(12 + (sig_slots + k) * 50);
        uint8_t sig_code = static_cast<uint8_t>(0x80U | ci);
        bool sel = (s_kill_is_sig && s_selected_sig == sig_code);
        drawPanelBox(bx, 193, 46, 22, sel ? ui_col::BG_BTN_ACT : ui_col::BG_BTN,
                     sel ? ui_col::ACCENT_MAG : ui_col::BORDER_DIM);
        drawSigil9x9(static_cast<int16_t>(bx + 4), 199, s_cult_sigil_cache[ci],
                     ui_col::ACCENT_GOLD, false, 0, 1);
        char clbl[8];
        snprintf(clbl, sizeof(clbl), "C%u", static_cast<unsigned>(ci + 1U));
        drawText5x7(static_cast<int16_t>(bx + 20), 201, clbl, ui_col::ACCENT_MAG);
    }
}

// 4. SYS Menu Modal (TOOL_SYS)
void renderSysModal() {
    drawPanelBox(22, 24, 276, 194, ui_col::BG_PANEL, ui_col::BORDER_HI);
    drawText5x7(34, 32, "SYSTEM & WIFI WEB PORTAL", ui_col::ACCENT_GOLD);

    // Row 1: UPLINK ON/OFF full-width button (34..286, 46..84)
    uint16_t up_col = g_uplink.enabled ? ui_col::ACCENT_CYAN : ui_col::BORDER_HI;
    drawPanelBox(34, 46, 252, 38, g_uplink.enabled ? ui_col::BG_BTN_ACT : ui_col::BG_BTN, up_col);
    char line1[48];
    char line2[48];
    if (g_uplink.enabled) {
        if (g_uplink.sta_connected && g_uplink.ip_str[0] != '\0') {
            snprintf(line1, sizeof(line1), "UPLINK: ON (WIFI STA)  TAP OFF");
            snprintf(line2, sizeof(line2), "OPEN HTTP://%.20s", g_uplink.ip_str);
        } else if (g_uplink.ap_active) {
            snprintf(line1, sizeof(line1), "WIFI: %.24s",
                     g_uplink.ssid_str[0] ? g_uplink.ssid_str : "NULLGARDEN_UPLINK");
            snprintf(line2, sizeof(line2), "HTTP://%.15s  CLIENTS:%u",
                     g_uplink.ip_str[0] ? g_uplink.ip_str : "192.168.4.1",
                     static_cast<unsigned>(WiFi.softAPgetStationNum()));
        } else {
            snprintf(line1, sizeof(line1), "UPLINK: STARTING WIFI AP...");
            snprintf(line2, sizeof(line2), "PLEASE WAIT 1 SEC...");
        }
        drawText5x7(44, 52, line1, up_col, 1, 39);
        drawText5x7(44, 67, line2, ui_col::TEXT_MAIN, 1, 39);
    } else {
        drawText5x7(44, 52, "UPLINK: OFF  (TAP TO ENABLE)", up_col);
        drawText5x7(44, 67, "STARTS WIFI: NULLGARDEN_UPLINK", ui_col::TEXT_MUTED);
    }

    // Row 2: QUICK SAVE (34..154, 92..126) & SLEEP NOW (166..286, 92..126)
    drawPanelBox(34, 92, 120, 34, ui_col::BG_BTN, ui_col::ACCENT_GREEN);
    drawText5x7(58, 106, "QUICK SAVE", ui_col::ACCENT_GREEN);

    drawPanelBox(166, 92, 120, 34, ui_col::BG_BTN, ui_col::ACCENT_AMBER);
    drawText5x7(194, 106, "SLEEP NOW", ui_col::ACCENT_AMBER);

    // Row 3: CALIBRATE (34..154, 134..168) & SPEED 1x/4x (166..286, 134..168)
    drawPanelBox(34, 134, 120, 34, ui_col::BG_BTN, ui_col::ACCENT_MAG);
    drawText5x7(62, 148, "CALIBRATE", ui_col::ACCENT_MAG);

    const char* spd_lbl = (s_fstats.time_scale == 0U) ? "SPEED: PAUSE" :
                          (s_fstats.time_scale == 1U) ? "SPEED: 1X"    :
                          (s_fstats.time_scale == 4U) ? "SPEED: 4X"    : "SPEED: 10X";
    drawPanelBox(166, 134, 120, 34, ui_col::BG_BTN, ui_col::ACCENT_CYAN);
    drawText5x7(184, 148, spd_lbl, ui_col::ACCENT_CYAN);

    // Row 4: CLOSE (96..224, 178..208)
    drawPanelBox(96, 178, 128, 30, ui_col::BG_BTN, ui_col::BORDER_HI);
    drawText5x7(142, 190, "CLOSE", ui_col::TEXT_MAIN);
}

// 5. Wake-Up Absence Report (g_absence.pending == true)
// Displays INTERNAL CYCLES PASSED, discoveries, cults, crises, and headline.
void renderAbsenceReport() {
    drawPanelBox(16, 26, 288, 186, ui_col::BG_DARK, ui_col::ACCENT_GOLD);
    drawText5x7(62, 38, "WHILE YOU WERE AWAY", ui_col::ACCENT_GOLD);
    drawHLineClipped(28, 52, 264, ui_col::BORDER_HI);

    char buf[48];
    snprintf(buf, sizeof(buf), "INTERNAL CYCLES PASSED: %lu",
             static_cast<unsigned long>(g_absence.cycles_passed));
    drawText5x7(30, 64, buf, ui_col::ACCENT_CYAN);

    snprintf(buf, sizeof(buf), "DISCOVERIES: %-3u  NEW CULTS: %u",
             static_cast<unsigned>(g_absence.new_discoveries),
             static_cast<unsigned>(g_absence.new_cults));
    drawText5x7(30, 84, buf, ui_col::TEXT_MAIN);

    snprintf(buf, sizeof(buf), "CRISES / CONFLICTS: %u",
             static_cast<unsigned>(g_absence.wars_or_crises));
    drawText5x7(30, 102, buf, (g_absence.wars_or_crises > 0U) ? ui_col::ACCENT_CORAL : ui_col::ACCENT_GREEN);

    drawHLineClipped(28, 120, 264, ui_col::BORDER_DIM);

    // Print headline split neatly across up to 2 lines (42 chars/line)
    if (g_absence.headline[0] != '\0') {
        drawText5x7(30, 132, g_absence.headline, ui_col::TEXT_MAIN, 1, 42);
        if (strlen(g_absence.headline) > 42U) {
            drawText5x7(30, 146, g_absence.headline + 42, ui_col::TEXT_MAIN, 1, 42);
        }
    } else {
        drawText5x7(30, 136, "THE GARDEN DRIFTED IN SILENCE.", ui_col::TEXT_MUTED);
    }

    uint16_t prompt_col = ((s_frame_count >> 3) & 1U) ? ui_col::ACCENT_GOLD : ui_col::TEXT_MAIN;
    drawText5x7(58, 188, "[ TAP ANYWHERE TO CONTINUE ]", prompt_col);
}

// 6. Floating Toast Notification Bar
void renderToastOverlay() {
    if (s_toast_msg[0] == '\0') return;
    if (static_cast<int32_t>(millis() - s_toast_until_ms) >= 0) {
        s_toast_msg[0] = '\0';
        return;
    }
    int16_t len = static_cast<int16_t>(strlen(s_toast_msg));
    int16_t w = static_cast<int16_t>(len * 6 + 16);
    if (w > 304) w = 304;
    int16_t x = static_cast<int16_t>((TFT_SCREEN_W - w) / 2);
    drawPanelBox(x, 20, w, 15, ui_col::BG_DARK, ui_col::ACCENT_GOLD);
    drawText5x7(static_cast<int16_t>(x + 8), 24, s_toast_msg, ui_col::ACCENT_GOLD, 1, 46);
}

// ============================================================================
// Bottom 16 px of Strip 7 (y = 224..239): Bottom Control Dock
// ============================================================================
void renderBottomDockStrip() {
    fillRectClipped(0, TFT_DOCK_Y, TFT_SCREEN_W, TFT_DOCK_H, ui_col::BG_DARK);
    drawHLineClipped(0, TFT_DOCK_Y, TFT_SCREEN_W, ui_col::BORDER_HI);

    // Always use crisp, sunlit icon palette for Bottom Dock legibility (even during Eclipse)
    uint16_t dock_lut[16];
    resolveActivePalette(BIOME_MEADOW, 0U, false, dock_lut);

    static constexpr int16_t kSlotX[6] = { 0, 53, 106, 160, 213, 266 };
    static constexpr int16_t kSlotW[6] = { 53, 53, 54, 53, 53, 54 };

    for (uint8_t i = 0; i < 6U; ++i) {
        bool active = (static_cast<uint8_t>(s_selected_tool) == i);
        int16_t sx = kSlotX[i];
        int16_t sw = kSlotW[i];

        if (active) {
            fillRectClipped(sx, static_cast<int16_t>(TFT_DOCK_Y + 1), sw, 15, ui_col::BG_BTN_ACT);
            drawHLineClipped(sx, TFT_DOCK_Y, sw, ui_col::ACCENT_CYAN);
        }
        if (i > 0U) {
            drawVLineClipped(sx, static_cast<int16_t>(TFT_DOCK_Y + 1), 15, ui_col::BORDER_DIM);
        }

        // 12x12 4-bit PROGMEM pixel-art icon
        blit4bitSprite(static_cast<int16_t>(sx + 4), static_cast<int16_t>(TFT_DOCK_Y + 2),
                       12, 12, DOCK_ICONS_12X12[i], dock_lut);

        // Crisp 5x7 label next to icon
        uint16_t lcol = active ? ui_col::ACCENT_GOLD : ui_col::TEXT_MAIN;
        drawText5x7(static_cast<int16_t>(sx + 19), static_cast<int16_t>(TFT_DOCK_Y + 5),
                    kDockLabels[i], lcol);
    }
}

// ============================================================================
// Helper: Dispatch Bridge Toggle from Edge Bridge Tile Coordinates
// ============================================================================
int8_t resolveBridgeForEdgeTile(uint8_t sec, uint8_t tx, uint8_t ty) {
    uint8_t row = sec / 3U;
    uint8_t col = sec % 3U;
    if (tx == 0U && col > 0U)                return bridgeIndexBetween(sec, static_cast<uint8_t>(sec - 1U));
    if (tx == SECTOR_W - 1U && col < 2U)     return bridgeIndexBetween(sec, static_cast<uint8_t>(sec + 1U));
    if (ty == 0U && row > 0U)                return bridgeIndexBetween(sec, static_cast<uint8_t>(sec - 3U));
    if (ty == SECTOR_H - 1U && row < 2U)     return bridgeIndexBetween(sec, static_cast<uint8_t>(sec + 3U));
    return -1;
}

} // namespace

// ============================================================================
// Public Renderer & On-Device Touch UI API (include/sim_api.h)
// ============================================================================

void gfxInit(NullGardenLGFX& tft) {
    // Display hardware is already initialized once in setup() via tft.initWithProfile().
    // Ensure color depth and byte swap match our host-endian RGB565 strip buffer.
    tft.setColorDepth(16);
    tft.setSwapBytes(true);

    if (s_strip_buf == nullptr) {
        const size_t strip_bytes = static_cast<size_t>(TFT_STRIP_W) *
                                   static_cast<size_t>(TFT_STRIP_H) * sizeof(uint16_t); // 20,480 bytes
        s_strip_buf = static_cast<uint16_t*>(heap_caps_malloc(strip_bytes, MALLOC_CAP_DMA));
        if (s_strip_buf != nullptr) {
            memset(s_strip_buf, 0, strip_bytes);
        }
    }

    memset(s_footprints, 0, sizeof(s_footprints));
    memset(s_prev_cr_xy, 0, sizeof(s_prev_cr_xy));
    memset(s_cult_sigil_seed_tag, 0, sizeof(s_cult_sigil_seed_tag));
    memset(s_cult_sigil_flag_tag, 0xFF, sizeof(s_cult_sigil_flag_tag));
}

void gfxRenderFrame(NullGardenLGFX& tft) {
    if (s_strip_buf == nullptr) return;
    ++s_frame_count;

    // Refresh lightweight per-frame caches under short mutex hold
    if (g_world_mutex != nullptr) {
        if (xSemaphoreTake(g_world_mutex, pdMS_TO_TICKS(15)) == pdTRUE) {
            refreshFrameCaches();
            xSemaphoreGive(g_world_mutex);
        }
    } else {
        refreshFrameCaches();
    }

    tft.startWrite();
    for (uint8_t s = 0; s < NUM_STRIPS; ++s) {
        s_cur_strip_y = kStripY[s];
        s_cur_strip_h = kStripH[s];

        bool locked = false;
        if (g_world_mutex != nullptr) {
            locked = (xSemaphoreTake(g_world_mutex, pdMS_TO_TICKS(15)) == pdTRUE);
        }

        if (s == 0U) {
            renderTopHudStrip();
        } else {
            renderViewportStrip();

            // Active modals rasterized directly into the same 320x32 strip buffer
            if (g_absence.pending) {
                renderAbsenceReport();
            } else if (s_selected_tool == TOOL_MAP) {
                renderMapModal();
            } else if (s_selected_tool == TOOL_SYS) {
                renderSysModal();
            } else if (s_inspect_open) {
                renderInspectCard();
            } else if (s_selected_tool == TOOL_SIG && s_sig_picker_open) {
                renderSigPicker();
            }

            renderToastOverlay();

            if (s == NUM_STRIPS - 1U) {
                renderBottomDockStrip();
            }

            // Brief visual tap feedback ring wherever resistive touch registers
            uint32_t now_fx = millis();
            if (s_tap_fx_x >= 0 && static_cast<int32_t>(s_tap_fx_until_ms - now_fx) > 0) {
                uint32_t rem = s_tap_fx_until_ms - now_fx;
                int16_t r = static_cast<int16_t>(2 + ((260U - (rem > 260U ? 260U : rem)) / 32U));
                drawCircleClipped(s_tap_fx_x, s_tap_fx_y, r, ui_col::ACCENT_CYAN, false);
                putPx(s_tap_fx_x, s_tap_fx_y, ui_col::ACCENT_GOLD);
            }
        }

        if (locked) {
            xSemaphoreGive(g_world_mutex);
        }

        // Push completed 320x32 (or 320x16) strip via SPI DMA and wait before reusing buffer
        tft.pushImageDMA(0, s_cur_strip_y, TFT_STRIP_W, s_cur_strip_h, s_strip_buf);
        tft.waitDMA();
    }
    tft.endWrite();
}

void gfxHandleTouch(const TouchPoint& pt) {
    if (!pt.pressed) {
        s_touch_was_down = false;
        return;
    }
    if (s_touch_was_down) return; // Rising-edge single tap dispatch
    s_touch_was_down = true;

    const int16_t px = pt.x;
    const int16_t py = pt.y;
    if (px < 0 || px >= TFT_SCREEN_W || py < 0 || py >= TFT_SCREEN_H) return;

    // Show immediate tap feedback ring and log to Serial for easy verification
    s_tap_fx_x = px;
    s_tap_fx_y = py;
    s_tap_fx_until_ms = millis() + 260UL;
    Serial.printf("[TOUCH] tap=(%d,%d) raw=(%u,%u)\n",
                  static_cast<int>(px), static_cast<int>(py),
                  static_cast<unsigned>(pt.raw_x), static_cast<unsigned>(pt.raw_y));

    // 1. Dismiss Wake-Up Absence Report on any tap
    if (g_absence.pending) {
        g_absence.pending = false;
        return;
    }

    // 1.5 Top HUD Zoom Button [1X+] / [2X-] (generous hitbox: x=228..274, y=0..22)
    if (py < 22 && px >= 228 && px < 274 &&
        s_selected_tool != TOOL_MAP && s_selected_tool != TOOL_SYS) {
        s_zoom_2x = !s_zoom_2x;
        s_inspect_open = false;
        s_sig_picker_open = false;
        if (s_cam_wx < 0) s_cam_wx = 0;
        if (s_cam_wx > 160) s_cam_wx = 160;
        if (s_cam_wy < 0) s_cam_wy = 0;
        if (s_cam_wy > 104) s_cam_wy = 104;
        gfxShowToast(s_zoom_2x ? "ZOOM 2X (TAP EDGES TO PAN)" : "ZOOM 1X (FULL SECTOR)", 1500);
        return;
    }

    // 2. Bottom Control Dock (generous finger hit-zone: y >= 212 when no modal covers it)
    const bool modal_covers_lower = (s_selected_tool == TOOL_SMITE && s_sig_picker_open) ||
                                    (s_zoom_2x && s_cam_wy < 104 && px >= 136 && px < 184);
    const int16_t dock_hit_y = modal_covers_lower ? TFT_DOCK_Y : static_cast<int16_t>(TFT_DOCK_Y - 12);
    if (py >= dock_hit_y) {
        uint8_t slot = static_cast<uint8_t>((px * 6) / TFT_SCREEN_W);
        if (slot > 5U) slot = 5U;
        DockTool tapped = static_cast<DockTool>(slot);

        if (tapped == TOOL_DROP) {
            s_inspect_open = false;
            s_sig_picker_open = false;
            if (s_selected_tool == TOOL_DROP) {
                s_care_mode = static_cast<uint8_t>((s_care_mode + 1U) % 4U);
            } else {
                s_selected_tool = TOOL_DROP;
            }
            const char* msg = (s_care_mode == 0U) ? "CARE: DROP FOOD" :
                              (s_care_mode == 1U) ? "CARE: HEAL & BLESS" :
                              (s_care_mode == 2U) ? "CARE: SPAWN SETTLER" : "CARE: BLOOM RAIN";
            gfxShowToast(msg, 1500);
        } else if (tapped == TOOL_MAP) {
            s_inspect_open = false;
            s_sig_picker_open = false;
            s_selected_tool = (s_selected_tool == TOOL_MAP) ? TOOL_EYE : TOOL_MAP;
        } else if (tapped == TOOL_SYS) {
            s_inspect_open = false;
            s_sig_picker_open = false;
            s_selected_tool = (s_selected_tool == TOOL_SYS) ? TOOL_EYE : TOOL_SYS;
        } else if (tapped == TOOL_SMITE) {
            s_inspect_open = false;
            if (s_selected_tool == TOOL_SMITE) {
                s_sig_picker_open = !s_sig_picker_open;
            } else {
                s_selected_tool = TOOL_SMITE;
                s_sig_picker_open = true;
            }
        } else if (tapped == TOOL_EDIT) {
            s_inspect_open = false;
            s_sig_picker_open = false;
            s_selected_tool = TOOL_EDIT;
            gfxShowToast("EDIT: WALL OR BORDER BRIDGE", 1500);
        } else { // TOOL_EYE
            s_sig_picker_open = false;
            if (s_selected_tool == TOOL_EYE && s_inspect_open) {
                s_inspect_open = false;
            }
            s_selected_tool = TOOL_EYE;
        }
        return;
    }

    // Ignore other taps on Top HUD Bar
    if (py < TFT_VIEW_Y) return;

    // 3. Active Modal: 3x3 World Map (TOOL_MAP)
    if (s_selected_tool == TOOL_MAP) {
        static constexpr int16_t kColX[3] = { 28, 118, 208 };
        static constexpr int16_t kRowY[3] = { 40, 98, 156 };

        // Check taps on 9 sector cards
        for (uint8_t s = 0; s < WORLD_SECTORS; ++s) {
            int16_t x = kColX[s % 3U];
            int16_t y = kRowY[s / 3U];
            if (px >= x && px < x + 80 && py >= y && py < y + 48) {
                SimCommand cmd = {};
                cmd.type = CMD_SELECT_SECTOR;
                cmd.arg0 = s;
                simEnqueueCommand(cmd);
                s_selected_tool = TOOL_EYE;
                s_cam_wx = 80;
                s_cam_wy = 52;
                char msg[24];
                snprintf(msg, sizeof(msg), "SECTOR S%u", static_cast<unsigned>(s + 1U));
                gfxShowToast(msg, 1200);
                return;
            }
        }
        // Check taps on 12 bridge gaps between cards
        for (uint8_t b = 0; b < NUM_BRIDGES; ++b) {
            uint8_t sA, sB;
            bridgeEndpoints(b, sA, sB);
            uint8_t r = sA / 3U;
            uint8_t c = sA % 3U;
            int16_t bx, by, bw, bh;
            if (b < 6U) {
                bx = static_cast<int16_t>(kColX[c] + 78);
                by = static_cast<int16_t>(kRowY[r] + 12);
                bw = 14; bh = 24;
            } else {
                bx = static_cast<int16_t>(kColX[c] + 24);
                by = static_cast<int16_t>(kRowY[r] + 46);
                bw = 32; bh = 14;
            }
            if (px >= bx && px < bx + bw && py >= by && py < by + bh) {
                SimCommand cmd = {};
                cmd.type = CMD_TOGGLE_BRIDGE;
                cmd.arg0 = b;
                simEnqueueCommand(cmd);
                gfxShowToast("BRIDGE TOGGLED", 1300);
                return;
            }
        }
        // Tap outside map panel closes it
        if (px < 18 || px >= 302 || py < 20 || py >= 220) {
            s_selected_tool = TOOL_EYE;
        }
        return;
    }

    // 4. Active Modal: SYS Menu (TOOL_SYS)
    if (s_selected_tool == TOOL_SYS) {
        SimCommand cmd = {};
        if (px >= 34 && px < 286 && py >= 46 && py < 84) {
            cmd.type = CMD_TOGGLE_UPLINK;
            cmd.arg0 = 2U; // toggle
            simEnqueueCommand(cmd);
            gfxShowToast(g_uplink.enabled ? "UPLINK DISABLING..." : "WIFI AP STARTING...", 1800);
        } else if (px >= 34 && px < 154 && py >= 92 && py < 126) {
            cmd.type = CMD_QUICK_SAVE;
            cmd.arg0 = 1U;
            simEnqueueCommand(cmd);
            gfxShowToast("QUICK SAVING...", 1600);
        } else if (px >= 166 && px < 286 && py >= 92 && py < 126) {
            cmd.type = CMD_FORCE_SLEEP;
            cmd.arg0 = 1U;
            simEnqueueCommand(cmd);
            s_selected_tool = TOOL_EYE;
        } else if (px >= 34 && px < 154 && py >= 134 && py < 168) {
            gfxTriggerCalibrationRequest();
            cmd.type = CMD_START_CALIBRATION;
            simEnqueueCommand(cmd);
            s_selected_tool = TOOL_EYE;
        } else if (px >= 166 && px < 286 && py >= 134 && py < 168) {
            uint8_t cur_spd = g_world.header.time_scale;
            uint8_t nxt_spd = (cur_spd == 1U) ? 4U : (cur_spd == 4U) ? 10U : (cur_spd == 10U) ? 0U : 1U;
            cmd.type = CMD_SET_TIME_SCALE;
            cmd.arg0 = nxt_spd;
            simEnqueueCommand(cmd);
        } else if ((px >= 96 && px < 224 && py >= 178 && py < 208) ||
                   px < 22 || px >= 298 || py < 24 || py >= 218) {
            s_selected_tool = TOOL_EYE;
        }
        return;
    }

    // 5. Active Modal: Inspect Card (TOOL_EYE)
    if (s_inspect_open) {
        // Close [X] or outside card
        if ((px >= 274 && px < 302 && py >= 36 && py < 62) ||
            px < 16 || px >= 304 || py < 36 || py >= 188) {
            s_inspect_open = false;
            return;
        }
        if (s_inspect_kind == INSP_CREATURE) {
            if (py >= 146 && py < 176) {
                if (px >= 26 && px < 114) { // [ENVOY]
                    SimCommand cmd = {};
                    cmd.type  = CMD_SET_ENVOY;
                    cmd.arg16 = s_inspect_id;
                    simEnqueueCommand(cmd);
                    gfxShowToast("ENVOY APPOINTED", 1600);
                    return;
                }
                if (px >= 120 && px < 204) { // [SMITE]
                    SimCommand cmd = {};
                    cmd.type   = CMD_SMITE;
                    cmd.sector = s_inspect_sec;
                    cmd.x      = s_inspect_tx;
                    cmd.y      = s_inspect_ty;
                    cmd.arg0   = SMITE_LIGHTNING;
                    cmd.arg16  = s_inspect_id;
                    simEnqueueCommand(cmd);
                    s_inspect_open = false;
                    gfxShowToast("CITIZEN SMITTEN", 1400);
                    return;
                }
                if (px >= 210 && px < 294) { // [CLOSE]
                    s_inspect_open = false;
                    return;
                }
            }
        } else if (px >= 174 && px < 294 && py >= 146 && py < 176) {
            s_inspect_open = false;
            return;
        }
        return;
    }

    // 6. Active God-Power / Signal Picker Overlay (y = 148..222)
    if (s_selected_tool == TOOL_SMITE && s_sig_picker_open && py >= 148) {
        // Row 1: 6 Smite / War / Peace powers (y = 164..190)
        if (py >= 164 && py < 191) {
            for (uint8_t i = 0; i < 6U; ++i) {
                int16_t bx = static_cast<int16_t>(12 + i * 50);
                if (px >= bx && px < bx + 46) {
                    s_kill_is_sig = false;
                    s_smite_mode = i;
                    s_sig_picker_open = false;
                    const char* msg = (i == 0U) ? "SMITE: LIGHTNING BOLT" :
                                      (i == 1U) ? "SMITE: PLAGUE OUTBREAK" :
                                      (i == 2U) ? "SMITE: METEOR STRIKE" :
                                      (i == 3U) ? "SMITE: VOID ERASE" :
                                      (i == 4U) ? "WAR: PROVOKE BORDER RAID" :
                                                  "PEACE: FORCE TRUCE";
                    gfxShowToast(msg, 1500);
                    return;
                }
            }
        }
        // Row 2: Neutral Signals + Active Cult Sigils (y = 191..220)
        if (py >= 191 && py < 220) {
            uint8_t active_cults[2] = { 0xFFU, 0xFFU };
            uint8_t cult_cnt = 0U;
            for (uint8_t ci = 0; ci < MAX_CULTS && cult_cnt < 2U; ++ci) {
                if (g_world.cults[ci].active == 1U) active_cults[cult_cnt++] = ci;
            }
            uint8_t sig_slots = static_cast<uint8_t>(6U - cult_cnt);
            for (uint8_t i = 0; i < 6U; ++i) {
                int16_t bx = static_cast<int16_t>(12 + i * 50);
                if (px >= bx && px < bx + 46) {
                    s_kill_is_sig = true;
                    s_sig_picker_open = false;
                    if (i < sig_slots) {
                        s_selected_sig = i;
                        char msg[24];
                        snprintf(msg, sizeof(msg), "SIGNAL: %s", kSigNames[i]);
                        gfxShowToast(msg, 1200);
                    } else {
                        uint8_t ci = active_cults[i - sig_slots];
                        s_selected_sig = static_cast<uint8_t>(0x80U | ci);
                        char msg[24];
                        snprintf(msg, sizeof(msg), "SIGIL: CULT C%u", static_cast<unsigned>(ci + 1U));
                        gfxShowToast(msg, 1200);
                    }
                    return;
                }
            }
        }
        return;
    }

    // 6.5 2x Zoom Directional Edge Panning
    if (s_zoom_2x) {
        if (px < 22 && s_cam_wx > 0) {
            s_cam_wx = (s_cam_wx >= 40) ? static_cast<int16_t>(s_cam_wx - 40) : 0;
            return;
        }
        if (px >= 298 && s_cam_wx < 160) {
            s_cam_wx = (s_cam_wx + 40 <= 160) ? static_cast<int16_t>(s_cam_wx + 40) : 160;
            return;
        }
        if (py < TFT_VIEW_Y + 20 && px >= 120 && px < 200 && s_cam_wy > 0) {
            s_cam_wy = (s_cam_wy >= 32) ? static_cast<int16_t>(s_cam_wy - 32) : 0;
            return;
        }
        if (py >= TFT_DOCK_Y - 20 && px >= 120 && px < 200 && s_cam_wy < 104) {
            s_cam_wy = (s_cam_wy + 32 <= 104) ? static_cast<int16_t>(s_cam_wy + 32) : 104;
            return;
        }
    }

    // 7. Playable 20x13 Viewport Tap (supports both 1x and 2x zoom coordinates)
    int16_t world_px = s_zoom_2x ? static_cast<int16_t>(s_cam_wx + (px >> 1)) : px;
    int16_t world_py = s_zoom_2x ? static_cast<int16_t>(s_cam_wy + ((py - TFT_VIEW_Y) >> 1))
                                 : static_cast<int16_t>(py - TFT_VIEW_Y);
    if (world_px < 0) world_px = 0;
    if (world_py < 0) world_py = 0;
    uint8_t tx  = static_cast<uint8_t>(world_px / 16);
    uint8_t ty  = static_cast<uint8_t>(world_py / 16);
    if (tx >= SECTOR_W) tx = SECTOR_W - 1U;
    if (ty >= SECTOR_H) ty = SECTOR_H - 1U;
    const uint8_t sec = g_world.header.active_sector < WORLD_SECTORS ? g_world.header.active_sector : 4U;

    SimCommand cmd = {};
    cmd.sector = sec;
    cmd.x      = tx;
    cmd.y      = ty;

    switch (s_selected_tool) {
        case TOOL_EYE: {
            // Find entity near tapped tile (within Manhattan distance <= 1 for easy finger tapping)
            s_inspect_sec  = sec;
            s_inspect_tx   = tx;
            s_inspect_ty   = ty;
            s_inspect_kind = INSP_TILE;
            s_inspect_id   = 0U;

            bool locked = (g_world_mutex != nullptr) &&
                          (xSemaphoreTake(g_world_mutex, pdMS_TO_TICKS(10)) == pdTRUE);

            uint8_t best_dist = 2U;
            for (uint8_t i = 0; i < MAX_CREATURES; ++i) {
                const Creature& c = g_world.creatures[i];
                if (c.id == 0U || c.sector != sec) continue;
                uint8_t dx = (c.x >= tx) ? static_cast<uint8_t>(c.x - tx) : static_cast<uint8_t>(tx - c.x);
                uint8_t dy = (c.y >= ty) ? static_cast<uint8_t>(c.y - ty) : static_cast<uint8_t>(ty - c.y);
                uint8_t d  = static_cast<uint8_t>(dx + dy);
                if (d < best_dist) {
                    best_dist      = d;
                    s_inspect_kind = INSP_CREATURE;
                    s_inspect_id   = c.id;
                    s_inspect_tx   = c.x;
                    s_inspect_ty   = c.y;
                }
            }
            if (s_inspect_kind == INSP_TILE) {
                for (uint8_t fi = 0; fi < MAX_FAUNA; ++fi) {
                    const MicroFauna& f = g_world.fauna[fi];
                    if (!f.active || f.sector != sec) continue;
                    if (f.x == tx && f.y == ty) {
                        s_inspect_kind = INSP_FAUNA;
                        s_inspect_id   = fi;
                        break;
                    }
                }
            }
            if (s_inspect_kind == INSP_TILE) {
                if (g_world.tiles[sec][tileIndex(tx, ty)].bldgId() != BLDG_NONE) {
                    s_inspect_kind = INSP_BUILDING;
                }
            }
            if (locked) xSemaphoreGive(g_world_mutex);

            s_inspect_open = true;

            // Also notify simulation of the Observer's tactile presence on the tile
            cmd.type = CMD_TOUCH_TILE;
            simEnqueueCommand(cmd);
            break;
        }
        case TOOL_DROP: {
            if (s_care_mode == 0U) {
                cmd.type = CMD_DROP_RESOURCE;
                cmd.arg0 = RES_ORGANIC;
            } else if (s_care_mode == 1U) {
                cmd.type = CMD_SMITE;
                cmd.arg0 = SMITE_HEAL_BLESS;
            } else if (s_care_mode == 2U) {
                cmd.type = CMD_SMITE;
                cmd.arg0 = SMITE_SPAWN_SETTLER;
            } else {
                cmd.type = CMD_TRIGGER_WEATHER;
                cmd.arg0 = WEATHER_BLOOM;
            }
            simEnqueueCommand(cmd);
            break;
        }
        case TOOL_SMITE: {
            if (s_kill_is_sig) {
                cmd.type = CMD_EMIT_SIGNAL;
                cmd.arg0 = s_selected_sig;
            } else {
                cmd.type = CMD_SMITE;
                cmd.arg0 = (s_smite_mode == 5U) ? static_cast<uint8_t>(SMITE_FORCE_PEACE)
                                                : s_smite_mode;
            }
            simEnqueueCommand(cmd);
            break;
        }
        case TOOL_EDIT: {
            uint8_t terr = g_world.tiles[sec][tileIndex(tx, ty)].terrain();
            if (terr == TERRAIN_BRIDGE_LOCK || terr == TERRAIN_BRIDGE_OPEN) {
                int8_t bidx = resolveBridgeForEdgeTile(sec, tx, ty);
                if (bidx >= 0) {
                    cmd.type = CMD_TOGGLE_BRIDGE;
                    cmd.arg0 = static_cast<uint8_t>(bidx);
                    simEnqueueCommand(cmd);
                    gfxShowToast("BRIDGE TOGGLED", 1200);
                    break;
                }
            }
            cmd.type = CMD_TOGGLE_WALL;
            simEnqueueCommand(cmd);
            break;
        }
        default:
            break;
    }
}

void gfxSpawnVisualFx(uint8_t sector, uint8_t x, uint8_t y, VisualFxKind kind) {
    if (kind == VFX_NONE) return;
    VisualFx& fx = s_vfx[s_vfx_head];
    s_vfx_head = static_cast<uint8_t>((s_vfx_head + 1U) % 10U);
    uint8_t dur = 20U;
    switch (kind) {
        case VFX_LIGHTNING: dur = 16U; break;
        case VFX_PLAGUE:    dur = 28U; break;
        case VFX_METEOR:    dur = 24U; break;
        case VFX_ERASE:     dur = 20U; break;
        case VFX_BLESS:     dur = 22U; break;
        case VFX_CLASH:     dur = 14U; break;
        case VFX_DEATH:     dur = 22U; break;
        case VFX_CONQUER:   dur = 26U; break;
        default:            dur = 18U; break;
    }
    fx.active  = 1U;
    fx.sector  = sector;
    fx.x       = x;
    fx.y       = y;
    fx.kind    = kind;
    fx.ttl     = dur;
    fx.max_ttl = dur;
}

void gfxShowToast(const char* msg, uint16_t duration_ms) {
    if (msg == nullptr) {
        s_toast_msg[0] = '\0';
        return;
    }
    strncpy(s_toast_msg, msg, sizeof(s_toast_msg) - 1U);
    s_toast_msg[sizeof(s_toast_msg) - 1U] = '\0';
    s_toast_until_ms = millis() + duration_ms;
}

void gfxTriggerCalibrationRequest() {
    s_cal_request = true;
}

bool gfxConsumeCalibrationRequest() {
    if (!s_cal_request) return false;
    s_cal_request = false;
    return true;
}

DockTool gfxGetSelectedTool() {
    return s_selected_tool;
}
