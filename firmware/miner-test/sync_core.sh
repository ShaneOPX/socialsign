#!/bin/sh
# Copies the miner core out of the sketch so the PC test always checks the code that ships.
sed -n '/==== MINER CORE BEGIN/,/==== MINER CORE END/p' ../SocialSign_20261221e/SocialSign_20261221e.ino > core.h
