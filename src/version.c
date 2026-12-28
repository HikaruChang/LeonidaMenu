/* Turns the menu's own "v0.7.1" off. 0.7.2, Hikaru (i@rua.moe)
 *
 * The number is part of the menu image, which checks itself and stays as it is.
 * The menu has a switch for it, "Version text" in the settings of its look. It is
 * on unless the user turned it off, and next to "0.7.1+fix4 by Hikaru" in the title it
 * is only confusing. So every start switches it off; after that it is up to the user.
 */
#include "loader.h"

#define LAYOUT      (MENU - 0x400000 + 0x860)   /* what the menu saves in layout.cfg */
#define VERSION_TEXT (LAYOUT + 0x3c)
#define MAGIC       0x3259414c                  /* "LAY2" */
#define CALM        8                           /* rounds of 250 ms */

/* The menu fills in its defaults first and its saved settings a little later, so
 * one look is not enough: finished when the switch has stayed off for a while. */
void version_poll(void) {
  static u32 calm;
  u32 magic = 0, on = 0;
  if (calm >= CALM || !settings_mailbox || game_read(LAYOUT, &magic, 4) || magic != MAGIC || game_read(VERSION_TEXT, &on, 4)) return;
  calm++;
  if (!on) return;
  calm = on = 0;
  if (!game_write(VERSION_TEXT, &on, 4)) menu_redraw();
}
