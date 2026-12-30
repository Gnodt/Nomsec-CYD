# NOMSEC

A snack-powered BLE sniffer for the Cheap Yellow Display (ESP32-32E).

NOMSEC is a Tamagotchi-style virtual pet (a pig or a French bulldog) that lives on a
2.8" ESP32-32E display and passively listens for Bluetooth Low Energy advertisements,
flagging patterns commonly associated with card-skimmer modules and item trackers
(AirTag, Tile, Samsung Tag, Chipolo, Google Tag). It also listens passively to
2.4 GHz Wi-Fi to find Flock cameras, Axon devices, Meta glasses, Raven sensors,
drones, and hacker tools. The default firmware is **receive-only**, except for the optional,
off-by-default [friendly Pwnagotchi beacon](#say-hi-to-pwnagotchi).
NOMSEC never sends deauthentication or disassociation frames, jams, or spams. Think of it as a cute, wearable BLE screening tool.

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
- **Daily feeding** — each MAC address feeds the pet at most once every 24 hours. Devices on cooldown still appear in Detections and can be hunted, but give no food or XP and trigger no popup.
- **Eating popups** — a popup shows each eligible detection for 2.8 seconds, then the pet eats it. Up to five meals are queued.
- **Pet the pet** — tap it for hearts, a happy face, and a happiness boost.
- **Hunt mode** — lock onto a detected device and walk it down with a hotter/colder signal gauge and an LED that ramps blue → green → red.
- **Clean touch UI** — four tabs: Pet, Detections, Hunt, Settings.
- **Optional microSD** — a FAT32 card remembers devices the pet has eaten, permanently, and logs meals. Without a card, the 24-hour RAM limit applies.
- **Tracker alerts** — a red alert warns when Tile, Samsung, or Google trackers (or Apple Find My when tracking is enabled) appear across different places over 20 minutes.
- **Hacker snacks** — passive detection of deauthentication floods, possible evil twins, beacon spam, and Karma-style access points, worth 20 XP each.
- **Apple Find My filter** — **Settings > Apple Find My** defaults to **Ignore**, so AirTags and other Apple Find My devices don't feed the pet or appear in Detections or Hunt. Switch to **Track** to hunt a suspected AirTag. The choice is saved across reboots; other trackers and skimmers are unaffected.

## Evolution

Both pets grow through five stages as they eat skimmers and trackers.

| Stage | Required XP |
| --- | --- |
| Baby | 0 |
| Script Kid | 1,000 |
| Bit Scout | 5,000 |
| Cyber Guard | 15,000 |
| Elite | 40,000 |

Updating with the app-only firmware preserves the pet's current stage, even if its XP is below the new threshold. Without a microSD card, feeding cooldowns are kept in RAM only and reset after a reboot; XP and evolution remain saved.

<p align="center"><img src="docs/evolution.png" alt="Snort and Sudo across all five evolution stages" width="90%"></p>

## New in v5

Open **Settings** and tap the **SD: on / SD: off** button in the header to reach the microSD controls and the Pwnagotchi greeting. See the detailed documentation for [microSD storage](nomsec/README.md#optional-microsd-storage), [tracker alerts](nomsec/README.md#possible-tracker-following-you), and [hacker snacks](nomsec/README.md#additional-hacker-snacks).

The microSD card uses SCK 18, MOSI 23, MISO 19, and CS 5. `/nomsec/eaten.csv` records MAC addresses; devices that change their MAC address appear as new devices. `/nomsec/log.csv` records time since boot because the board has no real-time clock. **Forget eaten list** clears the feeding history after confirmation.

### Say hi to Pwnagotchi

**Settings > SD / More > Say hi to Pwnagotchi: Off/On** defaults to **Off** and is saved in NVS. Only while it is On and Wi-Fi is enabled, NOMSEC broadcasts one friendly pwngrid-style Wi-Fi beacon at most every 150 ms on its current channel. The beacon announces the name **NOMSEC**, the active pet's face, and a short ASCII message that changes every three minutes. It also carries a random identity, a random locally administered session address, an uptime counter, and the version `nomsec`. It does not include detected devices or personal settings. When a Pwnagotchi is heard, the pet wiggles and shows a greeting popup, without extra XP. See [the full beacon description](nomsec/README.md#say-hi-to-pwnagotchi).

<p align="center">
<img src="docs/following_alert.png" alt="Possible tracker following you alert" width="49%">
<img src="docs/pwnagotchi_hi.png" alt="Snort greeting a Pwnagotchi" width="49%">
</p>
<p align="center"><img src="docs/hacker_snacks.png" alt="Hacker snacks in Detections and an eating popup" width="90%"></p>

## Repo layout
- `nomsec/` — the Arduino sketch (`nomsec.ino` and all of its header files).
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
`pet_sprites.h`, `brand_font.h`, `extra_detection.h`, `sd_storage.h`, `monitor.h`,
and `pwn_greeting.h` next to the `.ino`. The display driver toggle lives in `tft_setup.h`.

See `nomsec/README.md` for full build and wiring notes.

## Credits and license

The additional food categories were inspired by [SquachWatch-CYD](https://github.com/skizzophrenic/SquachWatch-CYD),
from which selected detection signatures and the friendly Pwnagotchi greeting were adapted. SquachWatch-CYD is
GPL-3.0, and **NOMSEC v4 and later are distributed under GPL-3.0**.
See [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
Detection details and reliability notes are in [the firmware README](nomsec/README.md#more-food-and-eating-popups).

![Detection popup](docs/popup_example.png)
![Detections](docs/detections_v4.png)
