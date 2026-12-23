/* bm_whd.h — Pi4000: F12 WHDLOAD, games straight from their .lha
 * SPDX-License-Identifier: MIT
 */
#ifndef BM_WHD_H
#define BM_WHD_H
#include <stdint.h>
#define WHD_DIR   "amiga/whdload"           /* the user's .lha files */
#define WHD_BOOT  "amiga/sys/whdload"       /* DH0: C/WHDLoad, S, Devs/Kickstarts */
#define WHD_GAMES "amiga/sys/whdgames"      /* the games, unpacked at their first start */
#define WHD_REQ   "amiga/sys/whdload.run"   /* "start this one", read and deleted at the start */
#define WHD_QUIT  "whd.quit"                /* the start script makes it when the game ends */

extern int bm_whd_active;                   /* this start is for a game */
/* the menu: notes the game for the next start. 0 ok, -1 card, -6 no WHDLoad on the card */
int bm_whd_request(const char *lha);
/* the start, card mounted: 1 = a game is asked for (its request is deleted) */
int bm_whd_take(void);
/* later, before the 68000 starts: unpacks what is new, writes the start script
   and returns the drives as .uae lines */
const char *bm_whd_prepare(void);
/* tool types of an icon that name a slave -> WHDLoad's arguments. 0 = none */
int bm_whd_icon_args(const uint8_t *d, uint32_t n, char *out, int max);
#endif
