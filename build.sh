#!/bin/bash
set -eu
cd "$(dirname "$0")/src"
common=(-target x86_64-windows-gnu -std=c++20 -O2 -g0 -I. -Wl,--subsystem,windows -lole32 -lwinmm -lcomdlg32 -lgdi32 -luser32 -lkernel32)
if [ "${1:-both}" != 909 ]; then
python -m ziglang c++ "${common[@]}" app/*.cpp dsp/*.cpp seq/*.cpp midi/*.cpp -o ../Deep-303-Link-1.1.exe
fi
if [ "${1:-both}" != 303 ]; then
python -m ziglang c++ "${common[@]}" impact.cpp voices/*.cpp app/waveout_driver.cpp app/wav_export.cpp midi/midi_device_manager.cpp -o ../Impact-909-Link-1.1.exe
fi
