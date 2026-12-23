#!/usr/bin/env bash
# Host test of F12 WHDLOAD: run_whd_test.sh FOLDER_WITH_LHA [ROM]   (WORK = a folder with 600 MB of room)
set -u
cd "$(dirname "$0")"; B=$(mktemp -d); W=${WORK:-$B}
gcc -O2 -g -Wall -Wextra -DBM_FAT_HOST_TEST -o "$B/t" whd_test.c sd_file.c ../../machine/arm/bm_fat.c ../../machine/arm/bm_whd.c ../../machine/arm/bm_lha.c || exit 1
"$B/t" list "$1"/*.lha
one() { I=$W/i$$; rm -f "$I"; truncate -s 200M "$I"; printf '\0\0\0\0\014\0\0\0\0\010\0\0\0\070\006\0' | dd of="$I" bs=1 seek=446 conv=notrunc 2>/dev/null; printf '\125\252' | dd of="$I" bs=1 seek=510 conv=notrunc 2>/dev/null
  mkfs.fat -F 32 -s 1 --offset 2048 "$I" >/dev/null; if ! "$B/t" start "$I" "$1" $2 > "$I.o" 2>&1; then echo "NOT: $1: $(grep -a '\[WHD\]\|FAIL' "$I.o" | tail -2 | tr '\n' ' ')"; else grep -a '^C:WHDLoad\|^\[WHD\].* not,' "$I.o" | tr '\n' ' '; echo; fi
  dd if="$I" of="$I.p" bs=1M skip=1 2>/dev/null; fsck.fat -n "$I.p" > "$I.f" 2>&1 || { echo "FSCK: $1"; head -5 "$I.f"; }; rm -f "$I"*; }
export -f one; export W B
ls "$1"/*.lha | sed -n "${PICK:-1~1p}" | tr '\n' '\0' | xargs -0 -P 4 -I{} bash -c 'one "$@"' _ {} "${2:-}"
