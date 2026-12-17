# SPDX-License-Identifier: MIT
# BlueZ and the HUD also run in multi-user runlevel 4.
INITSCRIPT_PARAMS:bbshield:class-target = "start 02 2 3 4 5 . stop 20 0 1 6 ."
