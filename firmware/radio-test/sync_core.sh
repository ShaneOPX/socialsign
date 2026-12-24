#!/bin/sh
# Cuts the clip core and the radio stream reader out of the sketch, makes two test tones, builds and runs the PC test (needs ffmpeg and g++).
S=../SocialSign_20261223f/SocialSign_20261223f.ino
{ echo '#include <math.h>'; echo '#include <stdint.h>'; sed -n '/==== CLIP CORE BEGIN/,/==== CLIP CORE END/p' $S; } > clipcore.h
awk '/^struct NetReader/{p=1} /^static bool netLine/{p=0} p' $S > netreader.h
ffmpeg -loglevel error -y -f lavfi -i "sine=frequency=440:duration=3" -ar 44100 -ac 2 -b:a 128k tone.mp3
python3 -c "d=open('tone.mp3','rb').read(); open('tone_id3.mp3','wb').write(b'ID3\x03\x00\x00\x00\x00\x00\x20'+b'\0'*32+d)"
g++ -O2 -std=c++17 -I. -o test_netreader test_netreader.cpp && ./test_netreader
