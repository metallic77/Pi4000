#!/bin/sh
# the cycle-exact A500 as a PC program: sh pc-build.sh PATH/TO/Pi4000 [output folder]
#   ./a500 kick13.rom disk.adf FRAMES OUTPREFIX [FRAME ...]   pictures of these frames as .ppm
#   env X_TURBO=1: floppy at real speed; X_PCM=file: the sound (s16 stereo, 27928 Hz)
set -e
R=$(cd "$1" && pwd); O=${2:-.}; mkdir -p "$O/obj"; cd "$O"
D="-O2 -w -DA500_EXACT -DFRF_VIRTUAL_AGA -I$R/machine/core/include -I$R/machine/core/src"
M="-std=c++20 -DMOIRA_PRECISE_TIMING=true -DMOIRA_VIRTUAL_API=false -DMOIRA_EMULATE_ADDRESS_ERROR=true -DMOIRA_EMULATE_FC=false -DMOIRA_ENABLE_DASM=false -DMOIRA_EMULATE_ICACHE=false -DMOIRA_EMULATE_DCACHE=false -I$R/machine/a500/moira/Moira"
for f in "$R"/machine/core/src/*.c; do gcc -c $D "$f" -o obj/c_$(basename "$f" .c).o & done
X="$R/machine/a500"; for f in "$X"/moira/Moira/*.cpp "$X"/moira/Moira/*/*.cpp "$X"/a500.cpp; do g++ -fno-access-control -c $D $M "$f" -o obj/x_$(basename "$f" .cpp).o & done
wait; g++ -o a500 obj/*.o -static -pthread && echo built
