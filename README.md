# SocialSign

Clock, weather and TikTok follower sign for one 64x64 HUB75 panel, an ESP-32D and a SeenGreat RGB Matrix adapter.

Status: firmware 20261221c compiles but has not yet run on hardware. The relay is tested only against a simulated TikTok and is not deployed.

![Screens](docs/SocialSign_screens_20261221c.png)

| Folder | What is in it |
| --- | --- |
| `firmware/` | Arduino sketch and compiled binaries |
| `relay/` | Vercel functions that hold the TikTok app secret and return the follower count |
| `docs/` | Screen previews |

## Build

Arduino ESP32 core 3.3.0, board "ESP32 Dev Module", partition scheme "Minimal SPIFFS (1.9MB APP with OTA)".
Libraries: ESP32 HUB75 LED MATRIX PANEL DMA Display, Adafruit GFX, ArduinoJson 7.

## Flash

First time: `firmware/bin/SocialSign_20261221c.ino.merged.bin` at address 0x0. Later: upload the `.ino.bin` on the sign's Update page.

## Relay test

    cd relay && node test.js

Copyright (c) 2026 Shane Curd, shaneonthemoon.com. GPL-3.0-or-later.

## Older builds

`archive/a` and `archive/b` are the earlier builds with iPhone message alerts, since removed. `tools/` holds the script that generated the screen previews; their file paths point at the original workspace.
