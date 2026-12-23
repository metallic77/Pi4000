#!/bin/bash
# in the w2kern container, after a dev.sh a500 that failed to link only for want of C++
# library functions: bash /w/a500/nolib.sh -> a500_nolib.c. They belong to parts of Moira
# the 68000 never runs (68020 bitfields, FPU, MMU, messages); a call stops the 68000 cleanly.
set -e
X=aarch64-linux-gnu-; cd /build/Pi4000/work/build/cmake-build-pi3-a500
O=$(find . -name '*.obj' -path '*Emu68.elf.dir*' ! -name 'a500_nolib*')
${X}nm $(find . -name '*.obj' -path '*a500*' ! -name 'a500_nolib*') 2>/dev/null | awk '$1=="U"{print $2}' | sort -u > /tmp/want
${X}nm --defined-only $O $(find . -name '*.a') 2>/dev/null | awk 'NF==3{print $3}' | sort -u > /tmp/have
{ echo '/* 2W_Amiga: made by nolib.sh - names Moira links against but never uses here.'
  echo ' * Weak: whatever the kernel itself has goes first.'
  echo ' * SPDX-License-Identifier: GPL-2.0-only */'
  echo '__asm__(".text\na500_nolib_: b a500_nolib\n"'
  comm -23 /tmp/want /tmp/have | grep -v '^__bss\|^__init\|^_GLOBAL' | while read n; do case $n in
    _ZTV*|_ZTI*|_ZTS*|_ZNSt5ctype*2idE) echo "\".data\n.balign 8\n.weak $n\n$n: .rept 16\n.quad a500_nolib_\n.endr\n.text\n\"" ;;
    *) echo "\".weak $n\n$n: b a500_nolib_\n\"" ;; esac; done | sed 's/$/@/' | tr -d '\n' | sed 's/@/\n/g'
  echo ');'; } | sed 's/\\\\n/\\n/g' > /tmp/nolib.c
grep -c weak /tmp/nolib.c; cp /tmp/nolib.c /w/a500/a500_nolib.c
