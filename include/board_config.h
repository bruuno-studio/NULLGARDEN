#pragma once
// NULLGARDEN - CYD (ESP32-2432S028) Hardware Abstraction Layer
// Auto-detects ST7789 / ILI9341 / ILI9341_2 on CYD 1-USB, CYD 2-USB, and Wokwi,
// with software reset (0x01) for clean warm boots from CYD Launchers.
// Strictly visual, photonic, tactile, and network feedback only.

#include <stdint.h>
#include <Arduino.h>
#include <LovyanGFX.hpp>

// ============================================================================
// Display Revision & Color Inversion Flags
// ============================================================================
#if !defined(CYD_DRIVER_ILI9341) && !defined(CYD_DRIVER_ST7789)
#define CYD_DRIVER_ILI9341 1
#endif

#ifndef CYD_INVERT_COLORS
#define CYD_INVERT_COLORS 0
#endif

enum DisplayProfile : uint8_t {
    DISP_PROF_AUTO       = 0, // Hardware 0x04/0xD3 probe (ST7789 / ILI9341_2 / ILI9341 + Wokwi)
    DISP_PROF_ST7789     = 1, // Sunton CYD 2-USB ST7789 (normal)
    DISP_PROF_ST7789_INV = 2, // Alternate CYD 2-USB ST7789 (inverted)
    DISP_PROF_ILI9341    = 3, // Classic/2-USB ILI9341 & Wokwi
    DISP_PROF_ILI9341_2  = 4, // Alternate 2-USB / Guition ILI9341_2 (inverted)
    DISP_PROF_COUNT      = 5
};

// ============================================================================
// Display Geometry & Strip DMA Buffer Dimensions
// ============================================================================
constexpr int16_t TFT_SCREEN_W      = 320;
constexpr int16_t TFT_SCREEN_H      = 240;
constexpr int16_t TFT_HUD_H         = 16;   // Top telemetry bar: y = 0..15
constexpr int16_t TFT_VIEW_Y        = 16;   // Playable viewport: y = 16..223 (208 px = 13 x 16)
constexpr int16_t TFT_VIEW_H        = 208;
constexpr int16_t TFT_DOCK_Y        = 224;  // Bottom control dock: y = 224..239
constexpr int16_t TFT_DOCK_H        = 16;
constexpr int16_t TFT_STRIP_W       = 320;
constexpr int16_t TFT_STRIP_H       = 32;   // 320 * 32 * 2 = 20,480 bytes (20.48 KB)

// ============================================================================
// CYD Pinout (ESP32-2432S028)
// ============================================================================
// On-board BOOT button (active LOW, used to cycle display profile live if needed)
constexpr int8_t PIN_BOOT_BTN       = 0;

// TFT Display (HSPI)
constexpr int8_t PIN_TFT_SCLK       = 14;
constexpr int8_t PIN_TFT_MOSI       = 13;
constexpr int8_t PIN_TFT_MISO       = 12;
constexpr int8_t PIN_TFT_CS         = 15;
constexpr int8_t PIN_TFT_DC         = 2;
constexpr int8_t PIN_TFT_RST        = -1;
constexpr int8_t PIN_TFT_BL         = 21;

// Resistive Touch Controller (XPT2046 dedicated CYD touch bus)
constexpr int8_t PIN_TOUCH_CLK      = 25;
constexpr int8_t PIN_TOUCH_MOSI     = 32;
constexpr int8_t PIN_TOUCH_MISO     = 39;
constexpr int8_t PIN_TOUCH_CS       = 33;
constexpr int8_t PIN_TOUCH_IRQ      = 36;

// Built-in Ambient Light Sensor (LDR on ADC1_CH6)
// Standard CYD pulls GPIO 34 lower under bright light, higher in darkness.
constexpr int8_t PIN_LDR            = 34;
constexpr bool   LDR_BRIGHT_IS_LOW  = true;

// Built-in Rear RGB LED (Active LOW)
constexpr int8_t PIN_RGB_R          = 4;
constexpr int8_t PIN_RGB_G          = 16;
constexpr int8_t PIN_RGB_B          = 17;
constexpr bool   RGB_LED_ACTIVE_LOW = true;

// MicroSD Card Slot (VSPI)
constexpr int8_t PIN_SD_SCK         = 18;
constexpr int8_t PIN_SD_MOSI        = 23;
constexpr int8_t PIN_SD_MISO        = 19;
constexpr int8_t PIN_SD_CS          = 5;

// ============================================================================
// LEDC PWM Channel Assignments
// ============================================================================
constexpr uint8_t  LEDC_CH_BL       = 0;
constexpr uint8_t  LEDC_CH_RGB_R    = 1;
constexpr uint8_t  LEDC_CH_RGB_G    = 2;
constexpr uint8_t  LEDC_CH_RGB_B    = 3;
constexpr uint32_t LEDC_PWM_FREQ    = 5000;
constexpr uint8_t  LEDC_PWM_BITS    = 8;

// ============================================================================
// FreeRTOS Core & Timing Configuration
// ============================================================================
constexpr uint8_t  CORE_SIM_NET     = 0;
constexpr uint8_t  CORE_RENDER_UI   = 1;
constexpr uint32_t RENDER_TARGET_MS = 33;   // ~30 FPS
constexpr uint32_t SIM_BASE_TICK_MS = 100;  // 10 Hz base simulation rate
constexpr uint32_t DEFAULT_IDLE_SEC = 180;  // 3 minutes before sleep
constexpr uint32_t AUTOSAVE_SEC     = 300;  // 5 minutes between autosaves

// ============================================================================
// Universal Auto-Detecting CYD LovyanGFX Display Driver (HSPI + DMA Enabled)
// ============================================================================
class NullGardenLGFX : public lgfx::LGFX_Device {
    lgfx::Panel_ILI9341   _panel_ili9341;
    lgfx::Panel_ST7789    _panel_st7789;
    lgfx::Panel_ILI9341_2 _panel_ili9341_2;
    lgfx::Bus_SPI         _bus_instance;

    bool        _bus_ready   = false;
    uint32_t    _last_id04   = 0;
    uint32_t    _last_idD3   = 0;
    const char* _driver_name = "UNINIT";

    void configureBus() {
        auto cfg = _bus_instance.config();
        cfg.spi_host    = HSPI_HOST;
        cfg.spi_mode    = 0;
        cfg.freq_write  = 27000000; // Safe 27 MHz across all CYD 1-USB/2-USB panels & Wokwi
        cfg.freq_read   = 8000000;
        cfg.spi_3wire   = false;
        cfg.use_lock    = true;
        cfg.dma_channel = LGFX_ESP32_SPI_DMA_CH;
        cfg.pin_sclk    = PIN_TFT_SCLK;
        cfg.pin_mosi    = PIN_TFT_MOSI;
        cfg.pin_miso    = PIN_TFT_MISO;
        cfg.pin_dc      = PIN_TFT_DC;
        _bus_instance.config(cfg);
    }

    template <typename PanelT>
    void configurePanelBase(PanelT& panel, uint8_t dummy_px) {
        auto cfg = panel.config();
        cfg.pin_cs           = PIN_TFT_CS;
        cfg.pin_rst          = PIN_TFT_RST;
        cfg.pin_busy         = -1;
        cfg.panel_width      = 240;
        cfg.panel_height     = 320;
        cfg.memory_width     = 240;
        cfg.memory_height    = 320;
        cfg.offset_x         = 0;
        cfg.offset_y         = 0;
        cfg.offset_rotation  = 0;
        cfg.dummy_read_pixel = dummy_px;
        cfg.dummy_read_bits  = 1;
        cfg.readable         = true;
        // Keep panel base invert=false ALWAYS; inversion is controlled solely via
        // invertDisplay() to prevent LovyanGFX's (invert ^ _cfg.invert) double-XOR bug.
        cfg.invert           = false;
        cfg.rgb_order        = false;
        cfg.dlen_16bit       = false;
        cfg.bus_shared       = false;
        panel.config(cfg);
        panel.setBus(&_bus_instance);
    }

    uint32_t probeReadCmd(uint8_t cmd) {
        _bus_instance.beginTransaction();
        digitalWrite(PIN_TFT_CS, LOW);
        _bus_instance.writeCommand(cmd, 8);
        _bus_instance.beginRead(1);
        uint32_t val = _bus_instance.readData(32);
        _bus_instance.endRead();
        digitalWrite(PIN_TFT_CS, HIGH);
        _bus_instance.endTransaction();
        return val;
    }

    void softResetAndProbe() {
        pinMode(PIN_TOUCH_CS, OUTPUT);
        digitalWrite(PIN_TOUCH_CS, HIGH);
        pinMode(PIN_TFT_CS, OUTPUT);
        digitalWrite(PIN_TFT_CS, HIGH);

        configureBus();
        if (_bus_instance.init()) {
            // Send Software Reset (0x01) to wipe any leftover CYD Launcher registers
            _bus_instance.beginTransaction();
            digitalWrite(PIN_TFT_CS, LOW);
            _bus_instance.writeCommand(0x01, 8);
            _bus_instance.wait();
            digitalWrite(PIN_TFT_CS, HIGH);
            _bus_instance.endTransaction();
            delay(150);

            // Exit sleep briefly so ID registers respond reliably
            _bus_instance.beginTransaction();
            digitalWrite(PIN_TFT_CS, LOW);
            _bus_instance.writeCommand(0x11, 8);
            _bus_instance.wait();
            digitalWrite(PIN_TFT_CS, HIGH);
            _bus_instance.endTransaction();
            delay(20);

            _last_id04 = probeReadCmd(0x04); // RDDID (ST7789 -> 0x85.., Guition -> 0xB38100, ILI9341/Wokwi -> 0x00..)
            _last_idD3 = probeReadCmd(0xD3); // RDID4 (ILI9341 -> 0x009341..)
            _bus_instance.release();
        }
    }

public:
    NullGardenLGFX() {
        configureBus();
        configurePanelBase(_panel_ili9341, 8);
        configurePanelBase(_panel_st7789, 16);
        configurePanelBase(_panel_ili9341_2, 8);
#if defined(CYD_DRIVER_ST7789)
        setPanel(&_panel_st7789);
#else
        setPanel(&_panel_ili9341);
#endif
    }

    // Performs a clean single initialization with SWRESET and optional hardware auto-detection.
    bool initWithProfile(uint8_t profile, bool& out_recommended_invert) {
        if (_bus_ready) {
            _bus_instance.release();
            _bus_ready = false;
        }

        softResetAndProbe();

        lgfx::Panel_LCD* chosen = nullptr;
        out_recommended_invert = false;

        if (profile == DISP_PROF_ST7789) {
            chosen = &_panel_st7789;
            out_recommended_invert = false;
            _driver_name = "ST7789";
        } else if (profile == DISP_PROF_ST7789_INV) {
            chosen = &_panel_st7789;
            out_recommended_invert = true;
            _driver_name = "ST7789-INV";
        } else if (profile == DISP_PROF_ILI9341) {
            chosen = &_panel_ili9341;
            out_recommended_invert = false;
            _driver_name = "ILI9341";
        } else if (profile == DISP_PROF_ILI9341_2) {
            chosen = &_panel_ili9341_2;
            out_recommended_invert = true;
            _driver_name = "ILI9341_2";
        } else {
            // DISP_PROF_AUTO: Matches LovyanGFX Sunton ESP32-2432S028 detector logic
            const uint8_t b0 = static_cast<uint8_t>(_last_id04 & 0xFFU);
            const uint8_t b1 = static_cast<uint8_t>((_last_id04 >> 8) & 0xFFU);
            const bool is_st7789 = (b0 == 0x85U) || (b1 == 0x85U);
            const bool is_guition = ((_last_id04 & 0xFFFF00UL) == 0xB38100UL);
            const bool is_ili9341 = ((_last_idD3 & 0xFFFFUL) == 0x9341UL) ||
                                    (((_last_idD3 >> 8) & 0xFFFFUL) == 0x9341UL) ||
                                    ((_last_idD3 & 0xFFFFUL) == 0x4193UL) ||
                                    (_last_id04 == 0x00000000UL);

            if (is_st7789) {
                chosen = &_panel_st7789;
                out_recommended_invert = false;
                _driver_name = "ST7789(AUTO)";
            } else if (is_guition) {
                chosen = &_panel_ili9341_2;
                out_recommended_invert = true;
                _driver_name = "ILI9341_2(AUTO)";
            } else if (is_ili9341) {
                chosen = &_panel_ili9341;
                out_recommended_invert = false;
                _driver_name = "ILI9341(AUTO)";
            } else {
                // Floating/unreadable MISO fallback: honor build target
#if defined(CYD_DRIVER_ST7789)
                chosen = &_panel_st7789;
                out_recommended_invert = false;
                _driver_name = "ST7789(DEF)";
#else
                chosen = &_panel_ili9341;
                out_recommended_invert = false;
                _driver_name = "ILI9341(DEF)";
#endif
            }
        }

        configureBus();
        configurePanelBase(_panel_ili9341, 8);
        configurePanelBase(_panel_st7789, 16);
        configurePanelBase(_panel_ili9341_2, 8);
        setPanel(chosen);

        bool ok = init();
        _bus_ready = ok;
        if (ok) {
            setRotation(1);
            setColorDepth(16);
            setSwapBytes(true);
            invertDisplay(out_recommended_invert);
            fillScreen(0x0000);
        }
        return ok;
    }

    uint32_t    lastId04() const { return _last_id04; }
    uint32_t    lastIdD3() const { return _last_idD3; }
    const char* activeDriverName() const { return _driver_name; }
};
