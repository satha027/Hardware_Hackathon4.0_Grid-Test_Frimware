# GridTest — ESP-IDF Firmware (HH 4.0)

Firmware and host-side scan/simulation tools for the **GridTest** bare-PCB universal-grid continuity tester: **3× PCBCUPID Glyph-C6 (ESP32-C6)** boards (`U1`, `U2`, `U3`) + **3× PCF8574 I2C LCD backpacks** (`H1`, `H2`, `H3`) covering all **64 channels** (`8×8`, `2.54 mm` pitch).

- **Demo Video:** https://youtu.be/pIrQina_RH4?si=ijdruz-9N469hi0F

## All Project Repositories

| Repository | Contents |
| :--- | :--- |
| **Code & Web Workbench** | https://github.com/satha027/Hardware_Hackathon4.0_Grid-Test_Code |
| **3D CAD Models (STL)** | https://github.com/satha027/Hardware_Hackathon4.0_Grid-Test_CAD |
| **ESP-IDF Firmware (FirmGen)** *(this repo)* | https://github.com/satha027/Hardware_Hackathon4.0_Grid-Test_Frimware |
| **PCB & Schematic** | https://github.com/satha027/Hardware_Hackathon4.0_Grid-Test_PCB |

## Configuration Setup

`firmware/configs/app_config.h` is **gitignored** so local Wi-Fi credentials are never published. Before building:

1. Copy `firmware/configs/app_config.h.example` to `firmware/configs/app_config.h`.
2. Set `APP_BOARD_ID` (`1`, `2`, or `3`) and fill in `APP_WIFI_SSID` / `APP_WIFI_PASSWORD`.
3. Confirm `ENABLE_EXPANDER` (`1` on `U2`) and `ENABLE_SERVO` (`0` until mechanical pulse calibration is verified).

## Final Verified 8×8 Matrix Mapping (`64 / 64` Channels)

Compiled from the physical `8×8` matrix (`pin = (row - 1) × 8 + col`) and EasyEDA `Schematic4` (`tools/matrix.json`, `firmware/bsp/matrix_map.h`, `firmware/bsp/board.h`).

| Resource | Direct / Expanded Channels | Peripheral / Notes |
| :--- | :--- | :--- |
| **`U1` (`1g`)** | **11** direct GPIOs (`SCL, SDA, D6, D7, D8, D9, D19, MOSI, MISO, RX, TX`) | `A0–A3` (Z stepper), `D14/D15` (Red/Green LEDs), `D18` (Buzzer), `D20/D21` (Lid limit switches `U37/U36`) |
| **`U2` (`2g`)** | **16** direct GPIOs (`A0–A3, D6–D9, D14, D15, D18, D20, SCK, MOSI, MISO, RX`) | `SDA=GPIO4`, `SCL=GPIO5` (I2C @ `3.3 V` via `U13`), `D19` (MG90S servo). `TX/GPIO16` absent from matrix. |
| **`U3` (`3g`)** | **16** direct GPIOs (`SCL, SDA, D6–D9, D14, D15, D18–D20, SCK, MOSI, MISO, RX, TX`) | `A0–A3` (Y stepper) |
| **`H1` (`1*`)** | **7** I2C bits (`P0=RS, P1=RW, P2=EN, P4–P7=D4–D7`) | `A0` shorted → **`0x26`** (`0x3E` if `PCF8574A`); `P3` backlight unused |
| **`H2` (`2*`)** | **7** I2C bits (`P0=RS, P1=RW, P2=EN, P4–P7=D4–D7`) | `A1` shorted → **`0x25`** (`0x3D` if `PCF8574A`); `P3` backlight unused |
| **`H3` (`3*`)** | **7** I2C bits (`P0=RS, P1=RW, P2=EN, P4–P7=D4–D7`) | No shorts → **`0x27`** (`0x3F` if `PCF8574A`); `P3` backlight unused |

**Electrical interface:** `H1/H2/H3` are powered at **`3.3 V`** from `U13` pin 3 with common `GND` on pin 4 and direct `3.3 V` `SDA/SCL` pull-ups (no level shifter required). Every probe channel passes through a **`2.2 kΩ`** series protection resistor and idles `INPUT_PULLUP` / `0xFF`. Passive unpowered DUTs only. No external independent cutoff IC is fitted; active scanning relies on the software `80 ms` drive lease (`APP_DRIVE_LEASE_US`) and `E_STOP` release.

### Row-Major Grid (`R1C1–R8C8`)

```text
R1: 2rs    3d7    3d6    3d5    3d4    3en    3rw    3rs
R2: 3gmiso 3grx   3gtx   3gscl  3gsda  3gd8   3gd7   3gd6
R3: 3gd9   3gd15  3gd14  3gd18  3gd19  3gd20  3gsck  3gmosi
R4: 1gscl  1d7    1d6    1d5    1d4    1en    1rw    1rs
R5: 1gd6   1gsda  2d7    2d6    2d5    2d4    2en    2rw
R6: 1gd9   1gd19  1gmosi 1gmiso 1grx   1gtx   1gd8   1gd7
R7: 2gd9   2gd8   2gd7   2gd6   2ga0   2ga1   2ga2   2ga3
R8: 2gd14  2grx   2gd15  2gd18  2gd20  2gsck  2gmosi 2gmiso
```

## Folder / File Guide

- `firmware/bsp/matrix_map.h`, `firmware/bsp/board.h`: 64-entry C matrix map and compile-time uniqueness / peripheral / count checks.
- `firmware/configs/app_config.h.example`: local configuration template (copy to gitignored `app_config.h`).
- `firmware/interfaces/` & `firmware/platforms/esp32/`: `board_hal`, `pcf_port` (discovery, release, single-bit LOW, readback, retry, 9-clock recovery), `gridtest_port`, `discovery`, `runtime_config`, `maintenance`, `entry`.
- `firmware/modules/`: portable `protocol_engine`, `self_test`, `motion` planner, and lexical `frame_guard`.
- `firmware/tests/`: deterministic C unit tests and host CMake target.
- `firmware/docs/`: `matrix-bringup.md` and `matrix-review.md` take precedence over earlier commissioning notes (`overview.md`, `pinout.md`, `protocol.md`, `file-audit.md`, `implementation-status.md`).
- `tools/`: `matrix.json`, `matrix_map.py`, `matrix_scanner.py` (64-row Union-Find coordinator + mock nodes), `gridtest_server.py`, `scan_cli.py`, `test_matrix.py`, `test_scan_model.py`, `run_host_tests.py`.
- `GridTest_Chat_Export.md`: condensed record of the FirmGen session and subsequent local repository updates.
- `sources/`: hardware specification PDF and extracted text.

## Build & Test Commands

With an activated **ESP-IDF 5.5** shell (`cmake`, `ninja`, and RISC-V compiler on `PATH`):

```text
idf.py set-target esp32c6
idf.py -B build_u1 build
```

Set `APP_BOARD_ID` (`1`, `2`, or `3`) in `firmware/configs/app_config.h` and isolate build directories/sdkconfig files per role.

Host-only checks:

```text
cmake -S firmware/tests -B build_host
cmake --build build_host
ctest --test-dir build_host --output-on-failure
python -m unittest discover -s tools -p test_*.py
python tools/gridtest_server.py
```

## Status & Caveats

- Target ESP-IDF builds in this FirmGen export were **not** compiled here (no `cmake` on `PATH` during export). Earlier non-flashing detection on `COM8` found one `ESP32-C6FH4` with **4 MB** embedded flash (role unknown; verify flash size on each board before dual-slot OTA).
- Motor stepper adapters, servo calibration, authenticated privileged commands/OTA, and scope-verified release timing remain open items in this ESP-IDF tree; see `firmware/docs/matrix-review.md` for details.
