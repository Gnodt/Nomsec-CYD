# Third-party notices

## SquachWatch-CYD

- Project: SquachWatch-CYD — https://github.com/skizzophrenic/SquachWatch-CYD
- Copyright (C) the SquachWatch-CYD authors (skizzophrenic)
- Source revision: 0f626b1c12a4dfffd6fa21ebaa8ea90b2a7663bd
- Upstream files: src/signatures.cpp, src/detection.cpp, src/remote_id.cpp, docs/DETECTIONS.md, src/say_hi.cpp, and include/say_hi.h
- License: GNU General Public License, version 3 (GPL-3.0)

NOMSEC adapted selected detection signatures and the definitions of the Flock, Axon, Meta, Raven, drone, and hacker categories from SquachWatch-CYD on December 30, 2026. The signatures were reduced to omit many low-confidence shared prefixes. The resulting detection, Wi-Fi, and user-interface code is included in nomsec/extra_detection.h and nomsec/nomsec.ino.

The optional friendly Pwnagotchi greeting in nomsec/pwn_greeting.h was adapted from src/say_hi.cpp and include/say_hi.h on December 30, 2026.

The upstream project credits flock-you (NitekryDPaul), DeFlock, OpenDroneID, IEEE and Bluetooth SIG registries, and other sources listed in its detection documentation.

**The combined NOMSEC firmware is distributed under GPL-3.0. The full license is in [LICENSE](LICENSE). This software comes with ABSOLUTELY NO WARRANTY.**

## Other components

- Arduino-ESP32 core and ESP-IDF: LGPL-2.1 / Apache-2.0 and component-specific licenses.
- TFT_eSPI: BSD-style license.
- NimBLE-Arduino: Apache-2.0.
- XPT2046_Touchscreen: MIT.
- Fredoka: SIL Open Font License 1.1, used for the pre-rendered title lettering.
