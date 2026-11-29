# NULLGARDEN

**A self‑contained, emergent civilization simulation** running on a **Cheap Yellow Display (CYD)** powered by an ESP32‑WROOM‑32. The project is a fully open‑source, audio‑free experience designed for visual, tactile, and network interaction only.

---

## Screenshots

![Simulation Overview](assets/media_1795994081199_1a1bab75.jpg)
*High‑level view of the 9‑sector world.*

![UI Dashboard](assets/media_1795994091959_1d0fe1de.jpg)
*Web dashboard showing live state and controls.*

![Creature Detail](assets/media_1795994104232_142e5cd5.jpg)
*Detail view of a creature and its attributes.*

![Sigil Diagram](assets/media_1795994134575_583e13b9.png)
*Example of a cyber‑occult sigil.*

![New Image 1](assets/media_1795994651989_7653579a.jpg)
*Description of new image 1.*

![New Image 2](assets/media_1795994653709_38ee5e57.jpg)
*Description of new image 2.*

![New Image 3](assets/media_1795994654956_943f39de.jpg)
*Description of new image 3.*

![New Image 4](assets/media_1795994656060_1c94eecb.png)
*Description of new image 4.*

## Wiring Diagram (correct orientation)

The wiring diagram for the ESP32‑CYD setup, now rotated upright for accurate reference.

![Wiring diagram](wiring_diagram.png)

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

## Overview

NULLGARDEN is a long‑running artificial‑civilization experiment that lives inside a 320×240 TFT display. The simulation runs autonomously 24/7, reacting to real‑world light via an ambient LDR and signalling status with a rear RGB LED.

The device boots into a vibrant 16‑bit pixel‑art world divided into nine sectors. Each sector evolves independently but shares a global timeline. The world persists across power cycles via LittleFS, a MicroSD card, and ESP‑32 NVS meta‑memory.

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
4. **Build**
   ```powershell
   pio run -e cyd_st7789   # replace with the environment you need
   ```
5. **Flash**
   ```powershell
   pio run -t upload -e cyd_st7789
   ```
6. **Connect**
   - The device creates a Wi‑Fi AP named **`NULLGARDEN_UPLINK`** (no password).
   - Connect a phone/laptop to this SSID.
   - Open a browser and go to `http://192.168.4.1` (captive portal redirects automatically).
   - The web dashboard will appear.

---

## Hardware Setup

| Component | Pin | Description |
|---

## Configuration

All mutable configuration lives in **`src/config.cpp`** and is persisted to **NVS**. The default configuration is safe for public release. Keys you may want to adjust:

- `g_config.ssid` – Wi‑Fi AP SSID (default `NULLGARDEN_UPLINK`).
- `g_config.brightness` – backlight PWM duty (0‑255).
- `g_config.idleTimeoutSec` – seconds of inactivity before the screen dims to 0.
- `g_config.saveSlotCount` – number of quick‑save slots (default 3).

Configuration is exposed via the HTTP API `GET /api/config` and can be updated with `POST /api/config` (JSON body). No secret passwords are hard‑coded; the device stores Wi‑Fi credentials entered via the captive portal UI.

---

## Web Dashboard & API

The built‑in web server runs on core 0 and serves two main resources:

1. **`/` – Dashboard** – a single‑page Vue/vanilla JS app that connects via WebSocket to receive live world state and send commands.
2. **`/api/*` – REST endpoints** – useful for automation or external tooling.

### Important End‑points

| Method | Path | Description |
|---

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

## Saving & Persistence

- **LittleFS** – active world autosave every 30 seconds; three quick‑save slots are exposed in the UI.
- **MicroSD** – manual snapshots, named save files (`save_2023-09-01.json`). Unlimited space.
- **NVS Meta‑Memory** – stores calibration data, Wi‑Fi credentials, and cross‑timeline memory (e.g., total extinctions, “ghost” coordinates). This data is **isolated** from normal save files and survives firmware updates.

When flashing a new firmware version, the **NVS block** is retained, so your saves and configuration survive upgrades.

---

## Philosophical Overview of the Simulation Algorithm

NULLGARDEN is a tiny world that lives at the intersection of deterministic code and emergent chance.  
At each simulation tick the engine walks through every *creature* and evaluates a small set of **rules**:

1. **Life‑cycle** – an entity ages, consumes food, and may reproduce if enough resources are available.
2. **Environment pressure** – the current LDR darkness, tile fertility, and nearby sigils modify birth‑rate and mutation chance.
3. **Interaction** – creatures exchange resources, form alliances, or clash; the outcome updates the **diplomacy matrix** of the owning tribe.

Spawning follows a weighted probability table driven by:

- **Resource abundance** – more food → higher spawn weight.
- **Sector activity** – the sector under the viewport receives a *macro‑tick boost*; off‑screen sectors tick slower, so life concentrates where the player looks.
- **Sigil influence** – discovered sigils add modifiers (e.g., “growth”, “peace”) that shift the spawn distribution for that tribe.

All parameters are configurable in `src/config.cpp` and can be tweaked on‑the‑fly via the **God‑Power** panel (`/api/cmd`).  
The simulation is therefore a sandbox for philosophical experiments: the same deterministic rules can produce wildly different histories depending on light, player focus, and the random seed.

## Known Limitations & Future Work

- **Audio ban** prohibits any sound feedback; future hardware revisions could add a visual‑only “buzzer” using the RGB LED.
- **Tile buffer** uses a single 320×32 strip; extremely large world maps would require redesign.
- **Performance** – heavy network traffic can cause occasional frame drops; optimisation in the JSON serializer is planned.
- **Procedural content** – currently limited to a fixed set of biomes; adding a biome‑generator would increase replayability.

---

## Contributing

Contributions are welcome! Please follow these steps:

1. Fork the repository.
2. Create a feature branch (`git checkout -b feature/my‑feature`).
3. Ensure the project builds with `pio run` and passes the **gate validation script** (`tools/validate.sh`).
4. Open a Pull Request with a clear description of changes.

The repository includes a **GitHub Actions** workflow that runs the build and validation on every PR.

---

## License

This project is released under the **MIT License**. See the `LICENSE` file for details.

---

