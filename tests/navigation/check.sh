#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail
cd "$(dirname "$0")/../.."
src=meta-app/recipes-apps/bb-nav/files
build=${1:?host cmake build directory}
cc $(pkg-config --cflags glib-2.0) -I"$src" -x c - -x none "$build"/CMakeFiles/bb-nav.dir/{main,display,hlp,advert,config}.c.o \
   "$build/CMakeFiles/bb-nav.dir/wazehud/icons.S.o" "$build/lib/liblvgl.a" $(pkg-config --libs gio-unix-2.0 json-c freetype2) -lm \
   -Wl,--wrap=advert_open,--wrap=display_init,--wrap=display_idle,--wrap=display_frame -o "$build/link-test" <<'EOF'
#include "display.h"
#include <stdio.h>
#include <stdlib.h>
int __wrap_advert_open(void) { return atoi(getenv("MOCK_MGMT")); }
bool __real_display_init(bool);
void __real_display_idle(const char *);
void __real_display_frame(const HudState *);
bool __wrap_display_init(bool ignored) { (void)ignored; return __real_display_init(true); }
void __wrap_display_idle(const char *s) { puts(s); __real_display_idle(s); }
void __wrap_display_frame(const HudState *s) {
    printf("%d/%u/%s\n",s->speed,s->count,s->street);
    __real_display_frame(s);
}
EOF
cc -Wall -Wextra -Werror -I"$src" tests/navigation/decoder.c \
   "$build"/CMakeFiles/bb-nav.dir/{hlp,config}.c.o $(pkg-config --cflags --libs glib-2.0 json-c) -lm \
   -Wl,--wrap=g_get_monotonic_time -o "$build/decoder-test"
"$build/decoder-test"
dbus-run-session -- /usr/bin/python3 tests/navigation/startup.py
dbus-run-session -- /usr/bin/python3 tests/navigation/transport.py "$build/link-test" --ble
BB_NAV_FONT=/nonexistent dbus-run-session -- /usr/bin/python3 tests/navigation/transport.py "$build/link-test" --ble --headless
dbus-run-session -- /usr/bin/python3 tests/navigation/spp.py "$build/bb-nav"
"$build/bb-nav" --render idle "$build/idle.ppm"
for n in turn roundabout idle-road traffic zone restriction arrival; do
    "$build/bb-nav" --render tests/navigation/"$n".jsonl "$build/$n.ppm"
done
/usr/bin/python3 - "$build" <<'EOF'
import sys
from pathlib import Path
from PIL import Image, ImageChops
import json, os, subprocess
build = Path(sys.argv[1])
frame = Image.open(build / "turn.ppm")
assert frame.size == (480,320)
for x,y,w,h in [(10,66,300,112),(10,215,300,84),(320,64,150,104),(320,204,150,104)]:
    box=frame.crop((x,y,x+w,y+h))
    assert sum(1 for r,g,b in box.getdata() if max(r,g,b)>210)>150
traffic = Image.open(build / "traffic.ppm")
assert sum(r>200 and g<180 for r,g,b in traffic.crop((406,73,450,117)).getdata())>200
config = dict(show_eta=True,brightness=100,offset_x=0,offset_y=0,theme="auto",
              label="Dẫn đường Waze",fixed_brightness=True,overspeed_offset=0,rev=2,
              mirror_hud=True,rotate_display=False,invert_color=False)
path = build / "test-settings.json"
# The old default title must also be Vietnamese on upgraded boards.
legacy = dict(show_eta=True,brightness=100,offset=0,theme="auto",label="Road Relay",rev=1)
path.write_text(json.dumps(legacy))
subprocess.run([build / "bb-nav","--render","tests/navigation/turn.jsonl",build / "legacy.ppm"],
               env=dict(os.environ,BB_NAV_SETTINGS=str(path)),check=True)
assert ImageChops.difference(Image.open(build / "legacy.ppm"),frame).getbbox() is None
for mode in ("mirror_hud","rotate_display","invert_color"):
    for key in ("mirror_hud","rotate_display","invert_color"):
        config[key] = key == mode
    path.write_text(json.dumps(config))
    dest = build / "transformed.ppm"
    subprocess.run([build / "bb-nav","--render","tests/navigation/turn.jsonl",dest],
                   env=dict(os.environ,BB_NAV_SETTINGS=str(path)),check=True)
    expected = {"mirror_hud":frame.transpose(Image.Transpose.FLIP_LEFT_RIGHT),
                "rotate_display":frame.transpose(Image.Transpose.ROTATE_180),
                "invert_color":ImageChops.invert(frame)}[mode]
    assert ImageChops.difference(Image.open(dest),expected).getbbox() is None, mode
print("All four panels, WazeHUD traffic icon, mirror, rotation and color inversion passed.")
EOF
