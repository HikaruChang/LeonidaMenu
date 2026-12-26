/* Gives the menu its script thread when the game code cannot be read.
 * 0.7.2, Hikaru (i@rua.moe)
 *
 * The loader's own script hook replaces a call at 0x6f98edb. On FW 14.42 game
 * code reads as zeros, so that call can neither be checked nor replaced, and
 * without a script thread the menu never sets itself up: nothing opens, no
 * option works. The menu's script entry checks for a running script by itself,
 * so any function that script threads call through a pointer in data will do.
 * This one is in a virtual table of the script thread classes, in the same data
 * segment in which the loader already replaces 0xa626ec0 and 0xa73b690.
 */
#include "loader.h"

#define SITE      0x6f98edbUL           /* the call the loader normally replaces */
#define SLOT      0xa70cd90UL           /* game 01.003.001 */
#define ORIGINAL  0xfb5090UL
#define ENTRY     (MENU + 0x35f)        /* the menu's script entry */
#define MENU_HEAP (MENU + 0x196ed8)     /* set by the menu's first script call */
#define AT_ENTRY  0x40                  /* layout of trampoline.S */
#define AT_ORIGINAL 0x48
#define AT_TICK   0x60

HIDDEN const u8 trampoline[], trampoline_end[];

/* page: the loader's trampoline page in the game. 1 = the menu gets script calls. */
int script_hook(u64 page) {
  u8 site[5], code[0x200], back[0x200];
  u64 now = 0, heap = 0;
  u32 size = trampoline_end - trampoline;
  if (!code_hidden || !page || size > sizeof code) return 0;
  if (proc_read(game_pid, SITE, site, 5) || (site[0] | site[1] | site[2] | site[3] | site[4])) return 0;
  if (proc_read(game_pid, SLOT, &now, 8) || now != ORIGINAL) {
    loader_log("script hook: slot 0x%lx holds 0x%lx, not 0x%lx: left alone. Restart the game.", SLOT, now, ORIGINAL);
    return 0;
  }
  libc_memcpy(code, trampoline, size);
  *(u64 *)(code + AT_ENTRY) = ENTRY;
  *(u64 *)(code + AT_ORIGINAL) = ORIGINAL;
  int differs = proc_write(game_pid, page, code, size) || proc_read(game_pid, page, back, size);
  for (u32 i = 0; i < size && !differs; i++) differs = code[i] != back[i];
  if (differs) {
    loader_log("script hook: could not write the trampoline at 0x%lx", page);
    return 0;
  }
  if (hook_slot(SLOT, ORIGINAL, page + AT_TICK)) {
    now = ORIGINAL;
    proc_write(game_pid, SLOT, &now, 8);
    return 0;
  }
  int ms = 0;
  for (; ms < 1000 && !proc_read(game_pid, MENU_HEAP, &heap, 8) && !heap; ms += 50) libc_usleep(50000);
  if (heap) loader_log("script hook: the menu runs on a script thread (%d ms)", ms);
  else loader_log("script hook: no script call yet, the menu starts with the next one");
  return 1;
}
