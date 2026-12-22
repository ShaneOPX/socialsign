# SocialSign

Clock, weather and TikTok follower sign for one 64x64 HUB75 panel, an ESP-32D and a SeenGreat RGB Matrix adapter, with an optional Bitcoin lottery miner.

Status: firmware 20261221d compiles but has not yet run on hardware. The relay is tested only against a simulated TikTok and is not deployed. The miner core is tested on a PC against a simulated pool, not yet on a live pool or the ESP32.

![Screens](docs/SocialSign_screens_20261221c.png)

![Miner screens](docs/SocialSign_screens_20261221d.png)

| Folder | What is in it |
| --- | --- |
| `firmware/` | Arduino sketch, compiled binaries and the PC test for the miner core |
| `relay/` | Vercel functions that hold the TikTok app secret and return the follower count |
| `docs/` | Screen previews |

## Build

Open `firmware/SocialSign_20261221d/SocialSign_20261221d.ino` (the folder name must match the sketch name). Arduino ESP32 core 3.3.0, board "ESP32 Dev Module", partition scheme "Minimal SPIFFS (1.9MB APP with OTA)".
Libraries: ESP32 HUB75 LED MATRIX PANEL DMA Display, Adafruit GFX, ArduinoJson 7.

## Flash

First time: `firmware/bin/SocialSign_20261221d.ino.merged.bin` at address 0x0. Later: upload the `.ino.bin` on the sign's Update page.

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

`archive/a` and `archive/b` are the earlier builds with iPhone message alerts, since removed. `archive/c` is the build before the miner was added. `tools/` holds the script that generated the screen previews; their file paths point at the original workspace.
