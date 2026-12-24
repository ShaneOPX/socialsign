#!/bin/sh
# Copies the audio core out of the sketch so the PC test always checks the code that ships.
sed -n '/==== AUDIO CORE BEGIN/,/==== AUDIO CORE END/p' ../SocialSign_20261223k/SocialSign_20261223k.ino > acore_only.h
