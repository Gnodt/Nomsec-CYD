# NOMSEC

A snack-powered BLE sniffer for the Cheap Yellow Display (ESP32-32E).

NOMSEC is a Tamagotchi-style virtual pet (a pig or a French bulldog) that lives on a
2.8" ESP32-32E display and passively listens for Bluetooth Low Energy advertisements,
flagging patterns commonly associated with card-skimmer modules and item trackers
(AirTag, Tile, SmartTag, Chipolo, Google Find My). It is **receive-only** — it never
transmits, jams, or spams. Think of it as a cute, wearable BLE screening tool.

> Detection signatures are best-effort. Many classic-Bluetooth-only skimmer modules do
> not advertise over BLE and won't appear. Treat NOMSEC as a fun screening aid, not a
> guarantee.

## Features
- **The pet** — a bitmap pig or Frenchie that wanders the screen, bobs, and faces where it walks.
- **Evolution** — 5 stages, from baby to elite, where it earns a crown, visor, and purple aura. Skimmers give 25 XP, trackers 10. Progress saves to NVS.
- **Pet the pet** — tap it for hearts, a happy face, and a happiness boost.
- **Hunt mode** — lock onto a detected device and walk it down with a hotter/colder signal gauge and an LED that ramps blue → green → red.
- **Clean touch UI** — four tabs: Pet, Detections, Hunt, Settings.

## Repo layout
- `skimmer_muncher/` — the Arduino sketch (`skimmer_muncher.ino`, `tft_setup.h`, `pet_sprites.h`).
- `firmware/` — ready-to-flash merged binaries for a browser flasher (flash at `0x0`), plus `FLASH_WEB.md`.
- `assets/` — the source pig/Frenchie reference art.
- `convert_pets.py` — regenerates `pet_sprites.h` from the art.

## Flashing (easiest: browser)
1. In desktop Chrome/Edge, open the Adafruit WebSerial ESPTool or esptool-js.
2. Connect to the CYD, flash `firmware/NOMSEC_ESP32-32E_ILI9341_merged.bin` at offset `0x0`.
3. If the screen looks garbled, flash the `_ST7789_` file instead.

## Building from source
Install Arduino ESP32 core 3.3.13 plus TFT_eSPI 2.5.43, XPT2046_Touchscreen 1.4, and
NimBLE-Arduino 2.5.1. Board: **ESP32 Dev Module**, default partition. Keep `tft_setup.h`
and `pet_sprites.h` next to the `.ino`. The display driver toggle lives in `tft_setup.h`.

See `skimmer_muncher/README.md` for full build and wiring notes.
