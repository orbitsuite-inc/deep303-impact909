#!/bin/bash
set -eu
cd "$(dirname "$0")/src"
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
g++ -I. -O2 -std=c++20 ../tests/clock.cpp app/deep303_engine.cpp voices/*.cpp -o "$d/clock"
"$d/clock"
g++ -I. -O2 -std=c++20 ../tests/deep303_tests.cpp app/{deep303_engine,wav_export,synth_voice,waveout_driver}.cpp midi/*.cpp seq/*.cpp dsp/*.cpp -o "$d/check"
"$d/check"
g++ -I. -O2 -std=c++20 ../tests/drift.cpp app/deep303_engine.cpp -o "$d/drift"
timeout 15 "$d/drift"
g++ -I. -O2 -std=c++20 ../tests/cadence.cpp app/deep303_engine.cpp voices/*.cpp -o "$d/cadence"
"$d/cadence"
