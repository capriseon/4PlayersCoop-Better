#!/bin/bash
# mk.sh <repo> test|asi <out>
R=$1/probe; I="-I/home/claude/split-build/sdk/sdk/include -I/home/claude/split-build/sdk/samples/trainer"
F="-std=c++17 -O2 -Wall -Wextra -Wno-missing-field-initializers -Wno-unknown-pragmas -static"
C=x86_64-w64-mingw32-g++-posix; O=/home/claude/split-build/obj; mkdir -p $O
for f in buffer hook trampoline hde/hde64; do x86_64-w64-mingw32-gcc-posix -O2 -w -c $R/minhook/src/$f.c -o $O/$(basename $f).o || exit 1; done
if [ $2 = test ]; then $C $F $I $R/build/coop_regression.cpp $R/build/bridge_regression.cpp $R/coop_input_bridge.cpp $R/coop_split.cpp $O/*.o -o $3 -luser32 -lgdi32
else $C $F -shared -s $I $R/story_probe.cpp $R/coop_input_bridge.cpp $R/coop_split.cpp $O/*.o -o $3 -luser32 -lgdi32; fi
