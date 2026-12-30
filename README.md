# NOMSEC

A snack-powered BLE sniffer for the Cheap Yellow Display (ESP32-32E).

NOMSEC is a Tamagotchi-style virtual pet (a pig or a French bulldog) that lives on a
2.8" ESP32-32E display and passively listens for Bluetooth Low Energy advertisements,
flagging patterns commonly associated with card-skimmer modules and item trackers
(AirTag, Tile, Samsung Tag, Chipolo, Google Tag). It also listens passively to
2.4 GHz Wi-Fi to find Flock cameras, Axon devices, Meta glasses, Raven sensors,
drones, and hacker tools. It is **receive-only** — it never
transmits, jams, or spams. Think of it as a cute, wearable BLE screening tool.

> Detection signatures are best-effort. Many classic-Bluetooth-only skimmer modules do
> not advertise over BLE and won't appear. Treat NOMSEC as a fun screening aid, not a
> guarantee.


<p align="center">
  <img src="docs/snort.png" alt="Snort the pig on the NOMSEC Pet screen" width="45%">
  &nbsp;
  <img src="docs/sudo.png" alt="Sudo the French bulldog on the NOMSEC Pet screen" width="45%">
</p>

## Features
- **The pets** — choose **Snort**, a pig named after the Snort intrusion-detection system, or **Sudo**, a French bulldog. Both wander the screen, bob, and face where they walk.
- **Evolution** — 5 stages, from baby to elite, where it earns a crown, visor, and purple aura. XP depends on the food category, from 10 for trackers to 25 for skimmers. Progress saves to NVS.
- **Eating popups** — a popup shows each new detection for 2.8 seconds, then the pet eats it. Up to five meals are queued.
- **Pet the pet** — tap it for hearts, a happy face, and a happiness boost.
- **Hunt mode** — lock onto a detected device and walk it down with a hotter/colder signal gauge and an LED that ramps blue → green → red.
- **Clean touch UI** — four tabs: Pet, Detections, Hunt, Settings.
- **Apple Find My filter** — **Settings > Apple Find My** defaults to **Ignore**, so AirTags and other Apple Find My devices don't feed the pet or appear in Detections or Hunt. Switch to **Track** to hunt a suspected AirTag. The choice is saved across reboots; other trackers and skimmers are unaffected.

## Evolution

Both pets grow through five stages as they eat skimmers and trackers.

<p align="center"><img src="docs/evolution.png" alt="Snort and Sudo across all five evolution stages" width="90%"></p>

## Repo layout
- `skimmer_muncher/` — the Arduino sketch (`skimmer_muncher.ino`, `tft_setup.h`, `pet_sprites.h`, `brand_font.h`, `extra_detection.h`).
- `firmware/` — merged binaries for a first installation (`0x0`), app-only binaries for updates (`0x10000`), and `FLASH_WEB.md`.
- `assets/` — the source art for Snort and Sudo.
- `docs/` — screenshots used in this README.
- `convert_pets.py` — regenerates `pet_sprites.h` from the art.

## Flashing (easiest: browser)
1. In desktop Chrome/Edge, open the Adafruit WebSerial ESPTool or esptool-js.
2. Connect to the CYD and choose one file:
   - **Update and keep progress:** flash `firmware/NOMSEC_ESP32-32E_ILI9341_app.bin` at offset **`0x10000`**. App-only binaries keep saved XP, evolution progress, and settings. Do not erase the flash. Requires an existing NOMSEC installation with the default partition layout.
   - **First installation or clean start:** flash `firmware/NOMSEC_ESP32-32E_ILI9341_merged.bin` at offset **`0x0`**. This resets saved progress and settings.
3. If the screen looks garbled, flash the corresponding `_ST7789_` file at the same offset.

See [firmware/FLASH_WEB.md](firmware/FLASH_WEB.md) for details.

## Building from source
Install Arduino ESP32 core 3.3.13 plus TFT_eSPI 2.5.43, XPT2046_Touchscreen 1.4, and
NimBLE-Arduino 2.5.1. Board: **ESP32 Dev Module**, default partition. Keep `tft_setup.h`,
`pet_sprites.h`, `brand_font.h`, and `extra_detection.h` next to the `.ino`. The display driver toggle lives in `tft_setup.h`.

See `skimmer_muncher/README.md` for full build and wiring notes.

## Credits and license

The additional food categories were inspired by [SquachWatch-CYD](https://github.com/skizzophrenic/SquachWatch-CYD),
from which selected detection signatures were adapted. SquachWatch-CYD is
GPL-3.0, and **NOMSEC v4 and later are distributed under GPL-3.0**.
See [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
Detection details and reliability notes are in [the firmware README](skimmer_muncher/README.md#more-food-and-eating-popups).

![Detection popup](docs/popup_example.png)
![Detections](docs/detections_v4.png)
