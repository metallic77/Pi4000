/* bm_lha.h — Pi4000: reads .lha archives (SPDX-License-Identifier: MIT) */
#ifndef BM_LHA_H
#define BM_LHA_H
#include <stdint.h>
typedef struct {
    int (*read)(void *ctx, uint64_t off, void *buf, uint32_t n);   /* bytes read or <0 */
    void *ctx;
    uint64_t next;          /* where the next header is; start with 0 */
    char     name[256];     /* the whole path, '/' separated, no leading '/' */
    int      is_dir;
    char     method[6];     /* "-lh5-" */
    uint32_t packed, size;
    uint64_t data;          /* where the packed bytes are */
    uint16_t crc;
} bm_lha_t;
/* 1 = an entry, 0 = the end, <0 = not an archive or damaged */
int bm_lha_next(bm_lha_t *a);
/* Unpacks the entry: 0 ok, -1 read, -2 method not known, -3 damaged, -4 memory,
   else what out returned. out gets the file in pieces of up to 64 KB. */
int bm_lha_unpack(bm_lha_t *a, int (*out)(void *octx, const uint8_t *d, uint32_t n), void *octx);
#endif
