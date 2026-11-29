# NULLGARDEN

**A self‑contained, emergent civilization simulation** running on a **Cheap Yellow Display (CYD)** powered by an ESP32‑WROOM‑32. The project is a fully open‑source, audio‑free experience designed for visual, tactile, and network interaction only.

---

## Wiring Diagram (Horizontally Mirrored)

The wiring diagram for the ESP32‑CYD setup, mirrored horizontally for easier reading.

![Flipped wiring diagram](media_1795991810302_f02058a0.jpg)

---

## Table of Contents

- [Overview](#overview)
- [Features](#features)
- [Quick Start (Build & Flash)](#quick-start-build--flash)
- [Hardware Setup](#hardware-setup)
- [Configuration](#configuration)
- [Web Dashboard & API](#web-dashboard--api)
- [Simulation Mechanics](#simulation-mechanics)
  - [World Structure](#world-structure)
  - [Tribes & Diplomacy](#tribes--diplomacy)
  - [Resource & Trade System](#resource--trade-system)
  - [Speciation & Micro‑fauna](#speciation--micro‑fauna)
  - [Cyber‑Occult & Sigils](#cyber‑occult--sigils)
  - [Observer Layer](#observer-layer)
  - [God‑Power Controls](#god‑power-controls)
- [User Interface](#user-interface)
- [Saving & Persistence](#saving--persistence)
- [Known Limitations & Future Work](#known-limitations--future-work)
- [Contributing](#contributing)
- [License](#license)

---

## Wiring Diagram (Horizontally Mirrored)

The wiring diagram for the ESP32‑CYD setup, mirrored horizontally for easier reading.

![Flipped wiring diagram](media_1795991810302_f02058a0.jpg)

---

## Overview

NULLGARDEN is a long‑running artificial‑civilization experiment that lives inside a 320×240 TFT display. The simulation runs autonomously 24/7, reacting to real‑world light via an ambient LDR and signalling status with a rear RGB LED.

The device boots into a vibrant 16‑bit pixel‑art world divided into nine sectors. Each sector evolves independently but shares a global timeline. The world persists across power cycles via LittleFS, a MicroSD card, and ESP‑32 NVS meta‑memory.

---

## Wiring Diagram (Horizontally Mirrored)

The wiring diagram for the ESP32‑CYD setup, mirrored horizontally for easier reading.

![Flipped wiring diagram](media_1795991810302_f02058a0.jpg)

---

## Features

- **Zero‑audio design** – all feedback is visual (LCD, LED) or network based.
- **Dual‑core architecture** – core 0 runs the simulation and Wi‑Fi server; core 1 handles rendering at a stable 30 FPS.
- **Procedural 4‑bit indexed pixel art** – all sprites, tiles and UI icons stored in `PROGMEM` (2 pixels per byte) with dynamic 16‑color palettes.
- **Touch‑screen UI** – resistive XPT2046 driver with calibration stored in NVS.
- **Ambient‑light awareness** – LDR‑driven palette swaps; darkness triggers RGB‑LED “semaphore” signals.
- **On‑demand Wi‑Fi Access Point** – SSID `NULLGARDEN_UPLINK`, captive portal serves `index.html` with a live‑WebSocket UI.
- **Web‑socket API** – remote control, debugging, and data export (JSON, TXT chronicles).
- **Three‑tier persistence** – LittleFS autosave, MicroSD unlimited archives, NVS meta‑memory.
- **Rich emergent systems**:
  - Proto‑science & alchemy
  - Governance & spatial politics
  - Urban aesthetics & memetic fashion
  - Trade, smuggling & espionage
  - Biological speciation & micro‑fauna
  - Cyber‑occult sigils & hyperstition
- **Observer layer** – entities can perceive the screen bezel, react to room light, and communicate via the rear RGB LED.
- **God‑Power panel** – direct commands (kill, smite, trigger events) for developer or player control.
- **Zoom / Pan** – map can be zoomed in/out for macro‑view.

---

## Wiring Diagram (Horizontally Mirrored)

The wiring diagram for the ESP32‑CYD setup, mirrored horizontally for easier reading.

![Flipped wiring diagram](media_1795991810302_f02058a0.jpg)

---

## Quick Start (Build & Flash)

1. **Install prerequisites**
   ```powershell
   pip install -U platformio
   # or install the PlatformIO VSCode extension
   ```
2. **Clone the repository** (or copy the local folder `e:\Projects\NULLGARDEN`).
3. **Select the correct build environment** – the project ships two environments in `platformio.ini`:
   - `cyd_ili9341` – for CYD boards with an ILI9341 display driver (default).
   - `cyd_st7789` – for CYD boards using the ST7789 driver.
   Choose the one that matches your hardware.
4. **Build**
   ```powershell
   pio run -e cyd_st7789   # replace with the environment you need
   ```
   The build should succeed in ~70 s and produce a binary under `.pio/build/<env>/firmware.bin`.
5. **Flash**
   ```powershell
   pio run -t upload -e cyd_st7789
   ```
   The ESP32 will reset and start the simulation.
6. **Connect**
   - The device creates a Wi‑Fi AP named **`NULLGARDEN_UPLINK`** (no password).
   - Connect a phone/laptop to this SSID.
   - Open a browser and go to `http://192.168.4.1` (captive portal redirects automatically).
   - The web dashboard will appear.

---

## Wiring Diagram (Horizontally Mirrored)

The wiring diagram for the ESP32‑CYD setup, mirrored horizontally for easier reading.

![Flipped wiring diagram](media_1795991810302_f02058a0.jpg)

---

## Hardware Setup

| Component | Pin | Description |
|---

## Wiring Diagram (Horizontally Mirrored)

The wiring diagram for the ESP32‑CYD setup, mirrored horizontally for easier reading.

![Flipped wiring diagram](media_1795991810302_f02058a0.jpg)

------

## Wiring Diagram (Horizontally Mirrored)

The wiring diagram for the ESP32‑CYD setup, mirrored horizontally for easier reading.

![Flipped wiring diagram](media_1795991810302_f02058a0.jpg)

------

## Wiring Diagram (Horizontally Mirrored)

The wiring diagram for the ESP32‑CYD setup, mirrored horizontally for easier reading.

![Flipped wiring diagram](media_1795991810302_f02058a0.jpg)

-----|---

## Wiring Diagram (Horizontally Mirrored)

The wiring diagram for the ESP32‑CYD setup, mirrored horizontally for easier reading.

![Flipped wiring diagram](media_1795991810302_f02058a0.jpg)

-----|---

## Wiring Diagram (Horizontally Mirrored)

The wiring diagram for the ESP32‑CYD setup, mirrored horizontally for easier reading.

![Flipped wiring diagram](media_1795991810302_f02058a0.jpg)

------

## Wiring Diagram (Horizontally Mirrored)

The wiring diagram for the ESP32‑CYD setup, mirrored horizontally for easier reading.

![Flipped wiring diagram](media_1795991810302_f02058a0.jpg)

------

## Wiring Diagram (Horizontally Mirrored)

The wiring diagram for the ESP32‑CYD setup, mirrored horizontally for easier reading.

![Flipped wiring diagram](media_1795991810302_f02058a0.jpg)

------

## Wiring Diagram (Horizontally Mirrored)

The wiring diagram for the ESP32‑CYD setup, mirrored horizontally for easier reading.

![Flipped wiring diagram](media_1795991810302_f02058a0.jpg)

----|
| **Display (ILI9341 / ST7789)** | SPI: MOSI=23, MISO=19, SCLK=18, CS=5, DC=2, RESET=4 | 320×240, 16‑bit colour via LovyanGFX.
| **Touch (XPT2046)** | SPI2: MOSI=32, MISO=39, SCLK=25, CS=33, IRQ=36 | Calibrated 4‑corner routine persisted in NVS.
| **Backlight PWM** | GPIO 21 | Auto‑dim, shuts‑off after idle timeout.
| **LDR (Ambient Light)** | GPIO 34 (ADC1‑6) | Smoothed moving average, drives palette swaps.
| **RGB LED (Active‑LOW)** | R = GPIO 4, G = GPIO 16, B = GPIO 17 | Semaphore signalling in darkness.
| **MicroSD (VSPI)** | MOSI=15, MISO=2, SCLK=14, CS=13 | Unlimited save slots, snapshots.
| **Power** | 5 V via USB‑C or micro‑USB | No audio hardware is used.

> **NOTE**: The board has both a **USB‑C** and a **micro‑USB** connector. Either can be used for power and flashing.

---

## Wiring Diagram (Horizontally Mirrored)

The wiring diagram for the ESP32‑CYD setup, mirrored horizontally for easier reading.

![Flipped wiring diagram](media_1795991810302_f02058a0.jpg)

---

## Configuration

All mutable configuration lives in **`src/config.cpp`** and is persisted to **NVS**. 
Keys you may want to adjust:

- `g_config.ssid` – Wi‑Fi AP SSID (default `NULLGARDEN_UPLINK`).
- `g_config.brightness` – backlight PWM duty (0‑255).
- `g_config.idleTimeoutSec` – seconds of inactivity before the screen dims to 0.
- `g_config.saveSlotCount` – number of quick‑save slots (default 3).

Configuration is exposed via the HTTP API `GET /api/config` and can be updated with `POST /api/config` (JSON body). No secret passwords are hard‑coded; the device stores Wi‑Fi credentials entered via the captive portal UI.

---

## Wiring Diagram (Horizontally Mirrored)

The wiring diagram for the ESP32‑CYD setup, mirrored horizontally for easier reading.

![Flipped wiring diagram](media_1795991810302_f02058a0.jpg)

---

## Web Dashboard & API

The built‑in web server runs on core 0 and serves two main resources:

1. **`/` – Dashboard** – a single‑page Vue/vanilla JS app that connects via WebSocket to receive live world state and send commands.
2. **`/api/*` – REST endpoints** – useful for automation or external tooling.

### Important End‑points

| Method | Path | Description |
|---

## Wiring Diagram (Horizontally Mirrored)

The wiring diagram for the ESP32‑CYD setup, mirrored horizontally for easier reading.

![Flipped wiring diagram](media_1795991810302_f02058a0.jpg)

------

## Wiring Diagram (Horizontally Mirrored)

The wiring diagram for the ESP32‑CYD setup, mirrored horizontally for easier reading.

![Flipped wiring diagram](media_1795991810302_f02058a0.jpg)

-----|---

## Wiring Diagram (Horizontally Mirrored)

The wiring diagram for the ESP32‑CYD setup, mirrored horizontally for easier reading.

![Flipped wiring diagram](media_1795991810302_f02058a0.jpg)

------

## Wiring Diagram (Horizontally Mirrored)

The wiring diagram for the ESP32‑CYD setup, mirrored horizontally for easier reading.

![Flipped wiring diagram](media_1795991810302_f02058a0.jpg)

---|---

## Wiring Diagram (Horizontally Mirrored)

The wiring diagram for the ESP32‑CYD setup, mirrored horizontally for easier reading.

![Flipped wiring diagram](media_1795991810302_f02058a0.jpg)

------

## Wiring Diagram (Horizontally Mirrored)

The wiring diagram for the ESP32‑CYD setup, mirrored horizontally for easier reading.

![Flipped wiring diagram](media_1795991810302_f02058a0.jpg)

------

## Wiring Diagram (Horizontally Mirrored)

The wiring diagram for the ESP32‑CYD setup, mirrored horizontally for easier reading.

![Flipped wiring diagram](media_1795991810302_f02058a0.jpg)

------

## Wiring Diagram (Horizontally Mirrored)

The wiring diagram for the ESP32‑CYD setup, mirrored horizontally for easier reading.

![Flipped wiring diagram](media_1795991810302_f02058a0.jpg)

----|
| `GET` | `/api/state` | Returns the full world state (JSON). |
| `GET` | `/api/tribes` | List of tribes with diplomacy scores. |
| `POST` | `/api/cmd` | Execute a **God‑Power** command. JSON body: `{ "cmd": "smite", "target": "tribe_id" }`. |
| `GET` | `/api/logs` | Chronology of events (plain‑text). |
| `GET` | `/api/config` | Current configuration (read‑only). |
| `POST` | `/api/config` | Update mutable config (see above). |

The WebSocket endpoint is at `ws://192.168.4.1/ws`. It streams incremental updates (tile changes, entity actions) at ~30 Hz.

---

## Wiring Diagram (Horizontally Mirrored)

The wiring diagram for the ESP32‑CYD setup, mirrored horizontally for easier reading.

![Flipped wiring diagram](media_1795991810302_f02058a0.jpg)

---

## Simulation Mechanics

### World Structure
- The world is a **9‑sector grid** (3×3). Each sector is a 20×13 tile map (16 px tiles).
- **Active sector** – the sector currently under the viewport is rendered at full fidelity; off‑screen sectors tick at a macro‑step level.
- **Tile Autotiling** – 4‑bit neighbor bitmask determines shorelines, walls, roads, etc.

### Tribes & Diplomacy
- Tribes are autonomous agents with **population**, **resource stockpiles**, and a **diplomacy matrix** (friendliness 0‑100).
- Diplomacy evolves based on trade, conflict, and cultural exchange.
- Players can modify diplomacy via the web UI or God‑Power commands.

### Resource & Trade System
- Primary resources: **Food**, **Stone**, **Metal**, **Alchemical Essence**.
- Trade routes are auto‑discovered; smuggling events spawn randomly.
- Resource scarcity triggers **speciation pressure** and **civil unrest**.

### Speciation & Micro‑fauna
- Micro‑fauna (mites, spores) evolve independently, affecting soil fertility and disease spread.
- Species can **mutate** when exposed to high LDR darkness or intense alchemical activity.

### Cyber‑Occult & Sigils
- Tribes may discover **Sigils** – procedurally generated 4‑bit symbols that grant buffs (e.g., faster growth, reduced conflict).
- Sigils are stored in a **hyperstition pool**; they can be combined to create **hyper‑artifacts**.

### Observer Layer
- The simulation monitors the LDR value. Sudden darkness triggers **“Eclipse”** events where the RGB LED flashes a secret pattern.
- Entities can **perceive the screen bezel** after a certain age, leading to meta‑behaviour (e.g., attempting to “escape” the display).

### God‑Power Controls
- Accessible via the **God‑Power panel** in the dashboard or via `/api/cmd`.
- Commands include:
  - `smite` – instantly reduce a tribe’s population.
  - `spawn` – create a new entity at a coordinate.
  - `event` – trigger a world‑wide occurrence (e.g., eclipse, flood).
  - `pause` / `resume` – halt or continue the simulation.

---

## Wiring Diagram (Horizontally Mirrored)

The wiring diagram for the ESP32‑CYD setup, mirrored horizontally for easier reading.

![Flipped wiring diagram](media_1795991810302_f02058a0.jpg)

---

## User Interface

- **Top telemetry bar** – sector ID, era badge, population count, awareness bar, Wi‑Fi/SD status icons.
- **Viewport** – 20×13 tiles, scrollable with touch drag.
- **Bottom dock** – 12 icons:
  - **EYE** – inspect tile/entity details.
  - **DROP** – open resource inventory.
  - **SIG** – open Sigil viewer.
  - **EDIT** – modify walls/bridges.
  - **MAP** – toggle full‑world map (zoomable).
  - **SYS** – access Wi‑Fi setup, save/load, sleep, calibrate.
- **Zoom** – pinch‑drag (on resistive touch) or + / ‑ buttons on the map view.
- **Animations** – 2‑frame idle, 4‑frame global (grass sway, smoke, obelisk pulse). All are 12 px sprites with depth‑sorting.

---

## Wiring Diagram (Horizontally Mirrored)

The wiring diagram for the ESP32‑CYD setup, mirrored horizontally for easier reading.

![Flipped wiring diagram](media_1795991810302_f02058a0.jpg)

---

## Saving & Persistence

- **LittleFS** – active world autosave every 30 seconds; three quick‑save slots are exposed in the UI.
- **MicroSD** – manual snapshots, named save files (`save_2023-09-01.json`). Unlimited space.
- **NVS Meta‑Memory** – stores calibration data, Wi‑Fi credentials, and cross‑timeline memory (e.g., total extinctions, “ghost” coordinates). This data is **isolated** from normal save files and survives firmware updates.

When flashing a new firmware version, the **NVS block** is retained, so your saves and configuration survive upgrades.

---

## Wiring Diagram (Horizontally Mirrored)

The wiring diagram for the ESP32‑CYD setup, mirrored horizontally for easier reading.

![Flipped wiring diagram](media_1795991810302_f02058a0.jpg)

---

## Known Limitations & Future Work

- **Audio ban** prohibits any sound feedback; future hardware revisions could add a visual‑only “buzzer” using the RGB LED.
- **Tile buffer** uses a single 320×32 strip; extremely large world maps would require redesign.
- **Performance** – heavy network traffic can cause occasional frame drops; optimisation in the JSON serializer is planned.
- **Procedural content** – currently limited to a fixed set of biomes; adding a biome‑generator would increase replayability.

---

## Wiring Diagram (Horizontally Mirrored)

The wiring diagram for the ESP32‑CYD setup, mirrored horizontally for easier reading.

![Flipped wiring diagram](media_1795991810302_f02058a0.jpg)

---

## Contributing

Contributions are welcome! Please follow these steps:

1. Fork the repository.
2. Create a feature branch (`git checkout -b feature/my‑feature`).
3. Ensure the project builds with `pio run` and passes the **gate validation script** (`tools/validate.sh`).
4. Open a Pull Request with a clear description of changes.

The repository includes a **GitHub Actions** workflow that runs the build and validation on every PR.

---

## Wiring Diagram (Horizontally Mirrored)

The wiring diagram for the ESP32‑CYD setup, mirrored horizontally for easier reading.

![Flipped wiring diagram](media_1795991810302_f02058a0.jpg)

---

## License

This project is released under the **MIT License**. See the `LICENSE` file for details.

---

## Wiring Diagram (Horizontally Mirrored)

The wiring diagram for the ESP32‑CYD setup, mirrored horizontally for easier reading.

![Flipped wiring diagram](media_1795991810302_f02058a0.jpg)

---

*Enjoy building your own tiny civilization on a cheap yellow display!*