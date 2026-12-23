#!/bin/sh
{ echo '#include <math.h>'; echo '#include <stdint.h>'; sed -n '/==== CLIP CORE BEGIN/,/==== CLIP CORE END/p' ../SocialSign_20261223b/SocialSign_20261223b.ino; } > clipcore.h
