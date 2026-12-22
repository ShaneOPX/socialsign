#!/bin/sh
# Copies the audio core out of the sketch so the PC test always checks the code that ships.
sed -n '/==== AUDIO CORE BEGIN/,/==== AUDIO CORE END/p' ../SocialSign_20261221e/SocialSign_20261221e.ino > acore_only.h
