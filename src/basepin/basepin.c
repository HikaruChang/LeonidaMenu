/* Base pin for FW 14.42: makes the next start of GTA VI load at 0x400000.
 *
 * The loader and the menu use fixed addresses, but this firmware loads the game
 * at a random base. The kernel derives that base from a seed in its data. This
 * payload keeps the seed at a value that gives 0x400000 until the game has
 * started, then puts the old seed back. The seed is the only thing it writes;
 * it has to be written again and again because every program start advances it.
 *
 * It refuses to do anything when the kernel is not exactly the expected one, when
 * the game is already running, or when ps5debug does not answer. After about
 * three minutes without the game everything is put back.
 *
 * 0.7.2, Hikaru (i@rua.moe)
 */
#include "kernel.h"

#ifndef TICKS
#define TICKS 180000                    /* about 1 ms each */
#endif

/* ---- ps5debug: list of processes ---- */
struct __attribute__((packed)) packet { u32 magic, cmd, len; };
struct __attribute__((packed)) sin { u8 len, family; unsigned short port; u32 addr; u8 zero[8]; };
static u32 request(int fd, u32 command, void *body, u32 size) {
  struct packet p = {0xffaabbcc, command, size}; u32 status = 0;
  if (io(fd, &p, sizeof(p), 1) || (size && io(fd, body, size, 1)) || io(fd, &status, 4, 0)) return 0;
  return status;
}

#ifndef HOST_TEST
/* 1: an eboot.bin process exists, 0: none, -1: debugger unavailable. */
static int g_dbg = -1;
static int find_game(u32 *pid) {
  if (g_dbg < 0) {
    struct sin a = {16, 2, 0xe802, 0x0100007f, {0}};
    g_dbg = call(97, 2, 1, 0); if (g_dbg < 0) return -1;
    if (call(98, g_dbg, (long)&a, 16) < 0) goto fail;
    long tv[2] = {5, 0}; sc(105, g_dbg, 0xffff, 0x1006, (long)tv, 16, 0);
  }
  u32 n = 0; int hit = 0;
  if (request(g_dbg, 0xbdaa0001, 0, 0) != 0x80000000 || io(g_dbg, &n, 4, 0) || n > 5000) goto fail;
  for (u32 i = 0; i < n; i++) {
    struct __attribute__((packed)) { u8 name[32]; u32 pid; } p;
    if (io(g_dbg, &p, 36, 0)) goto fail;
    if (same(p.name, (const u8 *)"eboot.bin", 10)) { hit = 1; *pid = p.pid; }
  }
  return hit;
fail:
  call(6, g_dbg, 0, 0); g_dbg = -1; return -1;
}
static void tick(void) { long ts[2] = {0, 1000000}; call(240, (long)ts, 0, 0); }
#else
static int find_game(u32 *pid);         /* in tests/basepin_host.c */
static void tick(void);
#endif

int diag_main(void) {
  u64 kd = *(u64 *)((u8 *)g_args + 0x20); u32 count = 0, pid = 0;
  if (!kd) { say("REFUSED bad inputs\n"); return 1; }
  if (!layout_ok(kd, &count)) return 1;
  if (find_game(&pid) != 0) { say("REFUSED a game is running or debugger unavailable\n"); return 1; }
  u8 x[20] = { SEED_BYTES }, word[4], saved[20], target[20], now[20], expect[20], zero4[4] = {0, 0, 0, 0}, got[4];
  if (rd(kd, OFF_SEED_WORD, word, 4) || rd(kd, OFF_SEED_TABLE, saved, 20)) return 1;
  copy(target, x, 20); put32(target, be32(x) - be32(word));
  prng(x, zero4, expect);
  if (guarded_write(kd, OFF_SEED_TABLE, target, 20)) { say("FAILED seed\n"); return 1; }
  say("ARMED start the game now\n");

  u32 rearmed = 0; int found = 0;
  for (u32 t = 1; t <= TICKS && !found; t++) {
    tick();
#ifndef NO_REARM                        /* only the tests leave this out */
    if (!rd(kd, OFF_SEED_TABLE, now, 20) && !same(now, target, 20)) { guarded_write(kd, OFF_SEED_TABLE, target, 20); rearmed++; }
#endif
    if (t % 250 == 0 && find_game(&pid) == 1) found = is_target(sdk_get_proc(pid), got);
  }
  int rc = guarded_write(kd, OFF_SEED_TABLE, saved, 20);
  say(rc ? "SEED_RESTORE failed\n" : "SEED_RESTORE ok\n"); say("REARMED "); hex(rearmed);
  if (!found) { say("TIMEOUT everything put back\n"); return 1; }
  say("GAME pid "); hex(pid);
  if (!same(got, expect, 4)) { say("RESULT seed missed, close the game and retry\n"); return 1; }
  say("RESULT game took the forced seed\n");
  return 0;
}
