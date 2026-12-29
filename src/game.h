/* game.h - BEE DAY (PC-FX port) public interface.
 *
 * v1: title screen only. The sky/hills/clouds/logo code is a literal port of
 * the matching functions in bee.day.v16.p8 (see docs/versions/v1.md).
 */
#ifndef GAME_H
#define GAME_H

#include <stdint.h>
#include "p8.h"

#ifdef __cplusplus
extern "C" {
#endif

/* PICO-8 button bits as read by btn(i): 0 left, 1 right, 2 up, 3 down,
 * 4 O (z / hop / hover), 5 X (x / hop / hover / confirm). */
#define P8_BTN_LEFT  (1u << 0)
#define P8_BTN_RIGHT (1u << 1)
#define P8_BTN_UP    (1u << 2)
#define P8_BTN_DOWN  (1u << 3)
#define P8_BTN_O     (1u << 4)
#define P8_BTN_X     (1u << 5)

/* Seed must be set with p8_srand() before game_init(). `force_level` is
 * 0 for the cart's normal random title sky, or 1..4 to pin the sky variant
 * (the host harness uses this to render all four skies). */
void game_init(int force_level);
void game_set_buttons(uint32_t mask);
void game_update(void);   /* one PICO-8 tick (1/30 s) */
void game_draw(void);

/* Debug / harness visibility. */
extern int game_lvl;      /* current sky variant 1..4 */
extern int game_mode;     /* 0 = title (only mode in v1) */

#ifdef __cplusplus
}
#endif

#endif /* GAME_H */
