# SocialSign

Clock, weather and TikTok follower sign for one 64x64 HUB75 panel, with an optional Bitcoin lottery miner. One sketch builds for two boards: an ESP-32D with a SeenGreat RGB Matrix adapter, or the SeenGreat RGB Matrix HUB75 S3 board (ESP32-S3 with a speaker and two microphones).

Status: firmware 20261221e compiles for both boards but has not yet run on hardware. The relay is hosted at https://signhq.app (TikTok sandbox mode), but a real TikTok login on a sign has not been confirmed yet; it was tested against a simulated TikTok. The miner core is tested on a PC against a simulated pool, and the sound code (chimes, clap detector, spectrum) on a PC with synthetic audio; neither has run on a real chip. The speaker and microphone chip setup was compared register by register with Espressif's reference drivers on a fake I2C bus, but not on the board.

![Screens](docs/SocialSign_screens_20261221c.png)

![Miner screens](docs/SocialSign_screens_20261221d.png)

![Sound screens](docs/SocialSign_screens_20261221e.png)

| Folder | What is in it |
| --- | --- |
| `firmware/` | Arduino sketch, compiled binaries (a regular and an `_S3` set for each release) and the PC tests for the miner and sound code |
| `relay/` | Vercel functions that hold the TikTok app secret and return the follower count |
| `docs/` | Screen previews |

## SignHQ app and relay
[SignHQ](https://apps.apple.com/us/app/signhq/id6850167449) is a free iPhone app for managing open source LED signs, and [signhq.app](https://signhq.app) hosts this sign's TikTok relay. On the sign's Settings page, set the Relay address to `https://signhq.app` so it calls `/api/connect` and `/api/followers` there.

The app can already find signs on your Wi-Fi, put a new sign on Wi-Fi, change settings and update firmware for [FlyoverWall](https://github.com/ShaneOPX/flyover-wall). Support for SocialSign settings in the app is planned and is not available yet. Until then, change this sign's settings in its web page.

## Build

Open `firmware/SocialSign_20261221e/SocialSign_20261221e.ino` (the folder name must match the sketch name). Arduino ESP32 core 3.3.0. Libraries: ESP32 HUB75 LED MATRIX PANEL DMA Display, Adafruit GFX, ArduinoJson 7. The sketch checks the chip at build time, so the board you pick decides the build:

| Board | Arduino settings |
| --- | --- |
| ESP-32D with a SeenGreat adapter | Board "ESP32 Dev Module", Partition Scheme "Minimal SPIFFS (1.9MB APP with OTA)" |
| SeenGreat RGB Matrix HUB75 S3 | Board "ESP32S3 Dev Module", Flash Size 16MB, Partition Scheme "16M Flash (3MB APP/9.9MB FATFS)", USB CDC On Boot Enabled, PSRAM Disabled |

## Flash

First time, with USB: the `.ino.merged.bin` for your board at address 0x0 (`SocialSign_20261221e.ino.merged.bin` for the ESP-32D, `SocialSign_20261221e_S3.ino.merged.bin` for the S3 board). Later: upload the matching `.ino.bin` on the sign's Update page. Do not mix the two boards' files.

## Sound (S3 board only)

The S3 build drives the board's ES8311 speaker codec and ES7210 microphone ADC over one shared I2S bus (16 kHz, 16-bit). Pins from the [SeenGreat wiki](https://seengreat.com/wiki/214/rgb-matrix-hub75-s3): I2C SDA 1 / SCL 2; I2S MCLK 38, BCLK 48, LRCK 21, speaker data 14, microphone data 47; speaker amplifier enable 3; panel R1 5, G1 4, B1 6, R2 15, G2 7, B2 17, A 8, B 18, C 10, D 9, E 16, CLK 12, LAT 11, OE 13.

- A rising chime when a follower arrives, an optional chime on the hour, a volume setting (the ES8311 volume register on a log curve), and quiet hours that follow the night-dimming hours.
- A sound screen (15-band spectrum) that a double clap can show, or that appears when the room gets loud. A double clap can instead show the follower screen.
- Status page: codec detection, a test chime button, and a live microphone level to tune the clap and loudness settings.
- If the speaker is silent, Settings has a swap for the speaker and microphone data pins, in case the wiki's pin names are the other way round.
- Limits: the clap detector is tuned on synthetic sound only. `firmware/audio-test/speech_test.cpp` shows that fast, loud, syllable-like noise can false-trigger it at sensitivity 7 or higher, so the default is 4.
- Not included: voice commands and wake words.

The register sequences are a reduced port of the ES8311 and ES7210 drivers in [arduino-audio-driver](https://github.com/pschatzmann/arduino-audio-driver) (GPL-3.0), which carry Espressif's MIT-licensed code. Test the sound code on a PC:

    cd firmware/audio-test && ./sync_core.sh
    g++ -O2 -std=c++17 -o test_audio test_audio.cpp && ./test_audio

## Relay test

    cd relay && node test.js

Copyright (c) 2026 Shane Curd, shaneonthemoon.com. GPL-3.0-or-later.

## Bitcoin miner (optional, off by default)

A lottery ticket, not income: an ESP32 manages tens of KH/s, so a block is essentially out of reach, and the chip runs warmer. Settings has a Bitcoin miner block:

- Pool (default public-pool.io, port 3333), your Bitcoin address (add `.name` for a worker name) and the share difficulty to ask for.
- CPU throttle: mining duty 10-100 percent and the processor core (0 shares with Wi-Fi, 1 shares with the sign's loop).
- Display throttle, used only while mining: screen redraws per second (1-5), panel color depth (3-5 bits), and how often and how long the miner screen shows.

The SHA-256 and Stratum v1 core sits between the `MINER CORE` markers in the sketch, follows the byte-order conventions of [NerdMiner v2](https://github.com/BitMaker-hub/NerdMiner_v2) (GPL-3.0), and runs in its own task.

Test the core on a PC (needs g++, Python 3 and the ArduinoJson source folder):

    cd firmware/miner-test && ./sync_core.sh
    g++ -O2 -std=c++17 -I/path/to/ArduinoJson/src -o test test.cpp
    python3 fakepool.py

It checks SHA-256, a real Bitcoin block header, and a full pool session in which every share the sign finds is re-validated by independent Python.

## Older builds

`archive/a` and `archive/b` are the earlier builds with iPhone message alerts, since removed. `archive/c` is the build before the miner was added. `archive/d` is the build before the S3 board and sound were added. `tools/` holds the script that generated the screen previews; their file paths point at the original workspace.
