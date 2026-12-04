# CYD Smart Aquarium (ESP32 CYD)

An interactive living aquarium for **ESP32 Cheap Yellow Display (CYD)** boards (**2.4", 2.8", 3.2", 3.5", 4.0"**) powered by **AMK_CYD_Universal_TFT** and a dual-core RGB565 dithered strip renderer.

![CYD Smart Aquarium Daylight](shots/01_daylight.png)

## Web Installer (1-Click Browser Flash)
Connect your ESP32 CYD via USB and flash directly in **Google Chrome** or **Microsoft Edge** using the GitHub Pages Web Installer (`index.html` + `manifest.json` + `CYD_Smart_Aquarium.ino.merged.bin`).

---

## Features
- **10 Aquarium Species (Baked RGBA Sprites):** Fantail, Angelfish, Neon Tetra (loose schooling), Clownfish, Corydoras, Tiger Barb, Yuanbao Goldfish, Red Cherry Shrimp, Otocinclus, and Super Red Dragon Arowana.
- **3D Depth & Smooth Motion:** Z-depth perspective scaling & water fog, back-to-front depth sorting, smooth 3D yaw turn compression + U-turn tail curve, and gentle tail-only wave motion.
- **Interactive Touch Dock:**
  - `FEED`: Drop slow-sinking pellets; fish chase, eat, and produce waste.
  - `TAP`: Press, hold & drag to make fish follow your finger; quick tap / tap-tap startles nearby fish to dart away.
  - `SIPHN`: Vacuum bottom fish waste and boost water clarity.
  - `SCRAP`: Scrub green algae directly from the 2D glass grid (`8x16`).
  - `PRUNE`: Trim plants down to shortest (`0.50`) where they stop and gradually regrow over time.
  - `MENU`: `WATER CHG` (`+30%` clarity), `HEATER`, `O2 PUMP`, `LIGHT` (`AUTO` / `DAY` / `SUNSET` / `MOON`), `PACE` (`1X` / `24X` / `480X`), and `-`/`+` stock controls for all 10 species.
- **Living Ecosystem:**
  - **Heater (`ON/OFF`):** Keeps `25.4°C` day / `24.8°C` night; cools toward `19.5°C` when off (`< 22.0°C` slows fish to 45%, `< 21.5°C` makes fish huddle near the heater with red temp alert).
  - **O2 Pump (`ON/OFF`):** Drives air-stone bubbles, surface wave motion, and oxygen (`< 75%` triggers surface-breathing behavior and red O2 alert).
  - **80/20 Cleaners:** Otocinclus grazes glass algae down to `20%`; Shrimp rest near left/right plant clusters and clean `80%` of waste (clarity capped at `80%`), leaving the final `20%` for the owner.
- **Auto Lighting, NTP & Persistence:**
  - `AUTO` schedule: `07:00–16:59` Daylight, `17:00–20:59` & `06:00–06:59` Sunset, `21:00–05:59` Moonlight + Fish Sleep (with LDR fallback if offline).
  - Boot-time Wi-Fi/NTP sync (3 retries, Wi-Fi turned off afterward for smooth FPS).
  - NVS persistence for fish counts, equipment, light/pace modes, debounced ecology, brightness, and timezone.
  - Dynamic backlight pin detection & LDR auto-dimming via `AMK_CYD_Universal_TFT`.

---

## Building from Source (`CYD_Smart_Aquarium/`)
1. Install **`AMK_CYD_Universal_TFT` (v1.8.3+)**, **`WiFiManager`**, and **`ESP32` Arduino Core**.
2. Open `CYD_Smart_Aquarium/CYD_Smart_Aquarium.ino`.
3. Select **Board:** `ESP32 Dev Module` and **Partition Scheme:** `Huge APP (3MB No OTA/1MB SPIFFS)`.
4. Compile & Upload!
