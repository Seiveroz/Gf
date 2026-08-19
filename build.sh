#!/usr/bin/env bash
# Builds Dungeon Flicker (Fa) Windows installer from Linux using Zig cross-compile.
set -euo pipefail
cd "$(dirname "$0")"

ZIG=${ZIG:-/home/user/build/venv/lib/python3.11/site-packages/ziglang/zig}
PY=${PY:-/home/user/build/venv/bin/python}
mkdir -p build

echo "== Generating embedded audio (tools/gen_audio.py) =="
python3 tools/gen_audio.py

echo "== Building game (DungeonFlicker.exe) =="
"$ZIG" cc -target x86_64-windows-gnu -O2 -fms-extensions -Isrc \
    src/game_logic.c src/win_game.c \
    -o build/DungeonFlicker.exe -municode -luser32 -lgdi32 -lusp10 -lwinmm

echo "== Building setup stub =="
"$ZIG" cc -target x86_64-windows-gnu -O2 -Isrc \
    src/win_setup.c \
    -o build/setup-stub.exe -municode -lshell32 -lole32 -luser32

echo "== Packaging installer (DungeonFlicker-Setup.exe) =="
"$PY" - <<'PY'
import struct, os
def rd(p):
    with open(p,'rb') as f: return f.read()
stub = rd('build/setup-stub.exe')
game = rd('build/DungeonFlicker.exe')
icon = rd('build/DungeonFlicker.ico')
magic = 0x46445831
trailer = struct.pack('<III', len(game), len(icon), magic)
out = stub + game + icon + trailer
open('build/DungeonFlicker-Setup.exe','wb').write(out)
print(f"  stub={len(stub)} game={len(game)} icon={len(icon)} trailer={len(trailer)}")
print(f"  Setup size = {len(out)} bytes")
PY

echo "== Done =="
ls -la build/DungeonFlicker.exe build/DungeonFlicker-Setup.exe
