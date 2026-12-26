# SocialSign

Clock, weather and TikTok follower sign for one 64x64 HUB75 panel, with an optional Bitcoin lottery miner. One sketch builds for two boards: an ESP-32D with a SeenGreat RGB Matrix adapter, or the SeenGreat RGB Matrix HUB75 S3 board (ESP32-S3 with a speaker and two microphones).

Status: firmware 20261223l compiles for both boards but has not yet run on hardware. TikTok and Instagram are read straight from the sign with the user's own developer app or token; neither has been tried against the live service from a sign yet. The miner core is tested on a PC against a simulated pool, and the sound code (chimes, clap detector, spectrum) on a PC with synthetic audio; neither has run on a real chip. The speaker and microphone chip setup was compared register by register with Espressif's reference drivers on a fake I2C bus, but not on the board.

![Screens](docs/SocialSign_screens_20261221c.png)

![Miner screens](docs/SocialSign_screens_20261221d.png)

![Sound screens](docs/SocialSign_screens_20261221e.png)

![New screens: splash, AM/PM, mining row, volume, analog clock](docs/SocialSign_screens_20261223a.png)

![Weather screens and radio screen (a Python drawing of the same layouts, not a photo of the panel)](docs/SocialSign_screens_20261223f.png)

| Folder | What is in it |
| --- | --- |
| `firmware/` | Arduino sketch, compiled binaries (a regular and an `_S3` set for each release) and the PC tests for the miner, sound, clip and radio-stream code |
| `docs/` | Screen previews |

## SignHQ app
[SignHQ](https://apps.apple.com/us/app/signhq/id6850167449) is a free iPhone app for managing open source LED signs. Its optional SignHQ Remote subscription uses signhq.app only as an encrypted mailbox for settings changes made away from home; follower counts never go through it.

The app can already find signs on your Wi-Fi, put a new sign on Wi-Fi, change settings and update firmware for [FlyoverWall](https://github.com/ShaneOPX/flyover-wall). Support for SocialSign settings in the app is planned and is not available yet. Until then, change this sign's settings in its web page.

## Build

Open `firmware/SocialSign_20261223l/SocialSign_20261223l.ino` (the folder name must match the sketch name). Arduino ESP32 core 3.3.0. Libraries: ESP32 HUB75 LED MATRIX PANEL DMA Display, Adafruit GFX, ArduinoJson 7. The sketch checks the chip at build time, so the board you pick decides the build:

| Board | Arduino settings |
| --- | --- |
| ESP-32D with a SeenGreat adapter | Board "ESP32 Dev Module", Partition Scheme "Minimal SPIFFS (1.9MB APP with OTA)" |
| SeenGreat RGB Matrix HUB75 S3 | Board "ESP32S3 Dev Module", Flash Size 16MB, USB CDC On Boot Enabled, PSRAM "OPI PSRAM" (needed for voice and MP3), Partition Scheme "16M Flash (3MB APP/7MB FATFS/2.9MB model)" (`esp_sr_16`) |

## Flash

First time, with USB: the `.ino.merged.bin` for your board at address 0x0 (`SocialSign_20261223l.ino.merged.bin` for the ESP-32D, `SocialSign_20261223l_S3.ino.merged.bin` for the S3 board). Later: upload the matching `.ino.bin` on the sign's Update page. Do not mix the two boards' files.

## Sound (S3 board only)

The S3 build drives the board's ES8311 speaker codec and ES7210 microphone ADC over one shared I2S bus (16 kHz, 16-bit). Pins from the [SeenGreat wiki](https://seengreat.com/wiki/214/rgb-matrix-hub75-s3): I2C SDA 1 / SCL 2; I2S MCLK 38, BCLK 48, LRCK 21, speaker data 14, microphone data 47; speaker amplifier enable 3; panel R1 5, G1 4, B1 6, R2 15, G2 7, B2 17, A 8, B 18, C 10, D 9, E 16, CLK 12, LAT 11, OE 13.

- A rising chime when a follower arrives, an optional chime on the hour, a volume setting (the ES8311 volume register on a log curve), and chime quiet hours (see below).
- A sound screen (15-band spectrum) that a double clap can show, or that appears when the room gets loud. A double or triple clap can be set to other screens or actions.
- Status page: codec detection, a test chime button, and a live microphone level to tune the clap and loudness settings.
- If the speaker is silent, Settings has a swap for the speaker and microphone data pins, in case the wiki's pin names are the other way round.
- Limits: the clap detector is tuned on synthetic sound only. `firmware/audio-test/speech_test.cpp` shows that fast, loud, syllable-like noise can false-trigger it at sensitivity 7 or higher, so the default is 4.

## Alarms, SD clips, keys, clock chip (S3 board)

- Four alarms, each with a time, days of the week and a sound. Put WAV (16-bit PCM) or MP3 files in a folder named `alarms` on a FAT32 microSD card. Each alarm can pick a clip or use a random one. The clip loops until you stop it; with no card or clip it beeps. Playback is 16 kHz mono, so the treble above 8 kHz is cut.
- The alarm rises from quiet to its volume over a set time, snoozes (default 9 minutes) and stops by itself after a set time. Keys on the board: while it rings, a short press snoozes and holding a key about 2 seconds stops it. Otherwise K1 is volume down (hold = mute), K2 volume up, K3 screen on/off. A volume change shows a volume screen and beeps.
- A PCF85063 clock chip keeps the time through a power cut or a Wi-Fi outage. The sign sets it from the internet time once an hour.
- The decoder is minimp3 (CC0, public domain), embedded in the sketch. `firmware/clip-test` is a PC test of the decoder, the resampler and the alarm schedule.
- Not verified on the board: the key chip address and which key is which, the clock chip and codec addresses, SD speed.

## Voice commands (S3 board, offline)

Settings, Sound and voice, Microphones: choose Voice commands. Say "Computer", then one of: stop alarm, snooze, volume up, volume down, mute, unmute, show time, show followers, show weather, display off, display on. A green border shows it is listening and a beep confirms a command. Voice uses the microphones, so the sound screen and double clap are off while it is on.

It uses Espressif's ESP-SR (the Arduino core's ESP_SR library). The core ships only the wake word "Hi ESP" and its library hard-codes that name in a filter, so `firmware/voice/srmodels_computer.bin` is a repacked model file with Espressif's "Computer" wake-word model under a name the filter accepts (see `firmware/voice/pack_srmodels.py`). The `_S3.ino.merged.bin` already includes it at 0xD10000. If you build from the Arduino IDE instead, flash that file to the `model` partition once. Voice needs the OPI PSRAM and the `esp_sr_16` partition scheme. This renaming trick and the wake word have not been tried on a board.

## SignHQ app

The sign answers `/api/info`, `/api/schema`, `/api/clips`, `/settings/export` and `/settings/import` (HTTP Basic login admin / your web password), so the SignHQ app can change every setting. Alarm clips are chosen from a list read off the SD card. With SignHQ Remote (optional, a subscription in the app) the sign can also be changed away from home: it checks in with signhq.app, and everything is end-to-end encrypted with a secret only your phone and the sign know. It is off until the app pairs with the sign on your home Wi-Fi. The app can silence all alarms, stop or snooze a ringing alarm, and show a message on the panel.

The register sequences are a reduced port of the ES8311 and ES7210 drivers in [arduino-audio-driver](https://github.com/pschatzmann/arduino-audio-driver) (GPL-3.0), which carry Espressif's MIT-licensed code. Test the sound code on a PC:

    cd firmware/audio-test && ./sync_core.sh
    g++ -O2 -std=c++17 -o test_audio test_audio.cpp && ./test_audio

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

## Weather screen, carousel, claps and radio (build 20261223f)

- **Weather screen.** Current conditions with an icon, feels like, humidity, wind speed and direction, rain chance, UV index, sunrise and sunset, plus a 2 or 3 day forecast. Settings, Weather screen: choose two screens (now, then the forecast), one crowded screen, or forecast only; choose which details show; show it every N minutes, by a double or triple clap, by voice ("Computer, weather", S3 board) or inside the analog clock's center. Everything is optional.
- **Screen carousel.** Settings, Screen carousel: pick which screens are in it (weather, TikTok followers, miner, sound, radio). Every N minutes the sign runs through them once, and a clap set to "go to the next screen" steps through them by hand.
- **Double and triple clap** (S3 board) each get their own action: follower, sound, mining, weather or radio screen, next carousel screen, start or stop the radio, or next radio station. With a triple clap set, a double clap is reported about 0.7 seconds after the second clap, in case a third follows.
- **Chimes.** The quiet hours for chimes are now their own start and end hour (they start out equal to the night-dimming hours), and the follower and hourly chimes can each play a WAV or MP3 file from the SD card instead of the built-in chime.
- **Internet radio** (S3 board). Settings, Radio: up to five stations, each a name and the address of an MP3 stream (http:// or https://; the HTTPS certificate is not checked). Station 1 starts out as SomaFM Groove Salad. Stations that only broadcast AAC will not play. The radio stops for alarms and starts again afterwards. Play, stop and next-station buttons are on the Radio settings page; the SignHQ app can switch "Playing now" and the station. The stream is decoded to 16 kHz mono, so it sounds like a small speaker, not a stereo. `firmware/radio-test` is a PC test of the stream reader.
- Not verified on the board: all of the above. The weather screens and radio screen are drawn in the preview image by a Python copy of the draw code, not by the firmware. The radio has not been run against a real stream, and TLS memory use on the S3 board is untested.
- The earlier build e's full-install file for the S3 board did not contain the voice model; this one does.

## Build 20261223g changes

- Clips from the SD card and the radio are now leveled automatically toward a steady loudness (quiet recordings were whisper-quiet next to the built-in tones), with an extra boost setting and a soft limiter.
- Alarm clips start their wake-up ramp at 40% volume instead of 10%.
- Each alarm can use one of four built-in tones (classic beeps, rising chime, two-tone siren, melody) as its sound, besides a chosen or random clip.
- The time servers (NTP) are editable under Wi-Fi and place, and in SignHQ.
- Not yet tested on hardware.

## Build 20261223i: Instagram and per-event sounds

- **Instagram (optional):** follower count and new-message alerts. Since build 20261223k the sign asks Instagram directly with a token from your own Meta app (see below). Message alerts show who it is from, never the text. Not tested against the live Instagram service yet.
- Instagram has its own screen colors, a carousel slot, and clap actions ("show the Instagram follower screen", "show the latest Instagram message alert").
- **Sounds per event:** TikTok follower, hourly, Instagram follower and Instagram message each get their own built-in sound (10 to choose from) or an SD card file.

## Build 20261223j: eight more socials, read straight from the sign

No relay and none of my keys are involved: the sign asks each service itself, about every 10 minutes, using the user's own account name or their own free developer key.

| Social | What the user enters | Shows |
|---|---|---|
| Bluesky | handle | followers |
| Mastodon | name@server | followers |
| Reddit | username | followers (karma if there is no public profile) |
| GitHub | username | followers |
| Discord | permanent invite link or code | members |
| Twitch | channel, plus their own app's Client ID and Secret | followers |
| YouTube | channel ID or @handle, plus their own Google API key (YouTube Data API v3) | subscribers (rounded by YouTube to three significant figures) |
| Spotify | artist or playlist link, plus their own app's Client ID and Secret | followers |

- Settings, Other socials (and one section each in the SignHQ app). Each has its own screen in its brand color, which flashes with "+N new" when the count goes up, with its own built-in sound (Sound and voice page) or an SD file.
- The carousel has an "Other socials" entry (bit 64) and double and triple clap can "show the next other-social screen" (action 11); both step through the ones that are on.
- Client secrets and API keys are stored on the sign only (never in this repo, and never sent anywhere but the service they belong to).
- Not verified: none of these has run against the live service or on a sign. The reply parsing was tested on a PC against sample replies written from each service's documentation. Twitch is the least certain: its follower-count call may insist on a login with the `moderator:read:followers` permission instead of the app key, in which case the screen shows the reason. Spotify, Reddit and Mastodon servers may also refuse some requests.
- The SignHQ Remote proof is no longer sent with follower requests (nothing is asked of signhq.app for them).

## Build 20261223k: TikTok and Instagram straight from the sign

The relay is gone. The sign now asks TikTok and Instagram itself, with your own developer app, and nothing goes through signhq.app or any other server. Anything stored for the old relay (the Relay address and the sealed connect codes) is cleared on the first start; set up TikTok and Instagram again as below.

**TikTok** (your own app at developers.tiktok.com with Login Kit and the `user.info.basic` and `user.info.stats` scopes):
1. Settings, TikTok followers: save your app's Client key, Client secret and the Redirect URL registered in your app.
2. Follow the "Get a TikTok code" link, approve, then copy the address of the page it lands on (it may show an error; that is fine) and paste it into "Code or address" within 10 minutes. The sign pulls the code out of the address, trades it for tokens and renews them itself from then on.
3. The client secret and the tokens stay on the sign. They are not included in settings exports or SignHQ Remote messages.

**Instagram** (Business or Creator account, your own Meta app with Instagram API setup and Instagram login): add your account to the app's roles, use Generate token in the app's API setup, and paste the token under Settings, Instagram. The sign renews it weekly. If it ever expires, the status line says so and you paste a new one.

Not verified on hardware or against the live services. Date-time parsing was tested on a PC; the request and reply handling follows each service's documentation.

## Build 20261223l: easier social setup

- **Settings, Social accounts:** one page listing every service with its state (Off, Needs setup, Working, or the reason it is not working), the last count, a link to its settings and a **Check now** button that tests it straight away instead of waiting for the 10-minute cycle.
- **Numbered setup steps** on the TikTok and Instagram pages (open while nothing is saved yet), a "Save and check now" button on the TikTok, Instagram and each other-social section, and anchors from the overview straight to each service.
- **Plainer errors:** for example "the code was already used or has expired", "the client key or secret does not match your TikTok app", "the redirect URL does not match", and an Instagram token that has expired or lacks a permission.
- **Help in the SignHQ app:** the sign's settings description now carries a short hint and a help-page link for each key field. The app shows them under the field.
- Not run on hardware; both boards compile.

## Build 20261225a: a log the sign keeps, and a stuck-sign watchdog

For a sign that freezes after a few minutes. Not yet run on a sign, so this is a diagnostic build, not a confirmed fix.

- **Log.** The sign keeps about 3 KB of its own log in memory that survives a restart (not a power cut). Open `http://<sign address>/log` or use **Download the log** on the home page. It records why it last restarted (watchdog, crash, brownout, power on), a line a minute (uptime, free memory, biggest free block, Wi-Fi up or down, signal strength, loops), each Wi-Fi drop with its reason, and how many milliseconds each online lookup took (weather, TikTok, Instagram, social feeds, the SignHQ app link).
- **Watchdog.** If the main loop does not report in for 60 seconds the sign restarts itself and logs it. If memory stays very low for 3 minutes it restarts to recover.
- **Settings backup.** The home page now links **Download a settings backup**.
- A slow online lookup blocks the clock while it runs (the lookups run on the same loop as the display). If the log shows lookups taking many seconds, that is the cause of a clock that freezes and then unfreezes.

## Build 20261225b: lookups in their own task (the clock no longer stops)

Includes everything in 20261225a (log, reset reason, watchdog). Not yet run on a sign.

- Weather, TikTok, Instagram, the social feeds and the SignHQ app link now run in a background task on the other core. The display loop no longer waits while the sign talks to the internet, so a slow or failing lookup can't freeze the clock.
- One shared lock keeps the display and the lookups from using the same data at once. The lookup task lets go of it while it waits on the network.
- The log's minute line now ends with `net <seconds>`: how long since the lookup task last checked in. If it is stuck for 4 minutes the sign restarts and logs it.
- No settings, web pages or SignHQ app messages changed. The only additions are the log pages and links from 20261225a.

## Build 20261225c: three saved Wi-Fi networks

Includes everything in 20261225a and 20261225b. Not yet run on a sign.

- **Settings, Network** now has two optional backup networks (name and password) next to the main one. Leave a password blank to keep the saved one; clear the name to remove a network.
- **At start-up** the sign scans, joins the strongest saved network it can see, and tries the others in turn (15 seconds each). A saved network that did not show up in the scan (hidden, say) is still tried last.
- **While running**, if the Wi-Fi is gone for 90 seconds it tries the next saved network. With only one saved network nothing changes.
- The log records which saved network joined, or that none answered.
- The two backup networks are set on the sign's own pages only, not from the SignHQ app, and are not in the settings backup file, so passwords stay on the sign.

## Build 20261225d: restart-loop fix, every restart logged

Found from a sign's log: it restarted itself about every 35 seconds ("restart from the sign (software)"). Not yet run on a sign.

- **Restart only on a real change.** A settings message (from the SignHQ app or a settings file) used to restart the sign whenever it contained a setting that needs a restart (time zone, microphone mode, time servers), even if the value was the same. If the app resends those, the sign restarted over and over. Now it restarts only when such a value actually changed.
- **Every restart is logged with its reason** (settings saved on the sign's page, app message, Restart button, firmware update, settings import, lookup task stuck, low memory).
- **Every app message is logged** (its number, and whether it carried settings, text, an action or a restart).
- Everything from 20261225a, b and c is included.

## Build 20261225e: the hang fix (SignHQ app link poll)

Found from a sign's log: about a minute after every start the lookup task hung for minutes (the display itself kept running). Not yet run on a sign.

- **Cause.** The first poll of the SignHQ app link returns a message with a length and works. Every later poll returns "204 no content" with no length, and the HTTP library then reads until the server closes the connection, with no time limit. That can take minutes. In builds before 20261225b it froze the whole display for that time.
- **Fix.** The body is read only for a 200. The app-link requests use HTTP/1.0 without connection reuse, and secure connections give up on a stalled handshake after 10 seconds (also for the social lookups).
- **Log.** When the lookup task has been busy for more than 20 seconds, the minute line in the log says what it is doing ("SignHQ app link", "weather", and so on). If it is stuck for 2 minutes the sign restarts and logs where.
- Everything from 20261225a to d is included.

## Build 20261225f: SD sound uploader and sound picker (S3 board)

Compiles for both boards. Not yet run on a sign.

- **Add sound files from the web page.** On the status page, "Add or remove sound files on the SD card" opens a page that shows the card's free space, lists the WAV and MP3 files, and has an upload form (several files at once) and a Delete button per file. New files go in the card's `/alarms` folder (or the card's root if that is where your files already are). File names are cleaned to letters, digits, spaces and `. _ -`, only `.wav` and `.mp3` are accepted, and a file with the same name is replaced. If the card fills up, the partly written file is removed. The page needs the sign's admin password like the rest of the portal.
- **Pick the sound to test.** The test button is now a list plus Play and Stop: the ten built-in sounds, the four alarm tones, and every file on the SD card. The chosen sound plays at the current volume. A card file plays for at most the "longest chime" setting.
- Everything from 20261225a to e is included.

## Build 20261225g: fix a crash when two sounds start at once (S3 board)

Compiles for both boards. Not yet run on a sign.

- **Cause.** Starting a sound file while another was still playing (for example pressing "Test the alarm" during a sound test) started a second playback task on the same audio buffer. Seen as a restart ("crash") about a minute after boot, in a log, while a sound test and an alarm test ran at the same time.
- **Fix.** A new sound file now stops the one that is playing first. If the old one will not stop, the new one is not started and the log says so.
- Everything from 20261225a to f is included.
