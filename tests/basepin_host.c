/* Runs src/basepin/basepin.c on this computer against made-up kernel data and
 * plays the kernel's part. Built and driven by test_basepin.py.
 *   basepin_host <kernel data> <steal every> <launch at> <authid> <scenario> */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define HOST_TEST
#include "../src/basepin/basepin.c"
#define KD 0xffffffff80000000UL
#define PROC 0xffffca0000001000UL
#define UCRED 0xffffca0000002000UL
#define SIZE 0x2c70000UL
static u8 mem[SIZE], before[SIZE]; static long ticks; static u32 running; static u64 authid; static u8 game_seed[4];
static int steal_every, launch_at; static u64 launch_authid;
int sdk_syscall_init(void *a) { (void)a; return 0; }
int sdk_kernel_init(void *a) { (void)a; return 0; }
int sdk_klog_init(void) { return 0; }
int sdk_patch_init(void) { return 0; }
u64 sdk_get_proc(int pid) { return running && pid == (int)running ? PROC : 0; }
int sdk_copyout(u64 k, void *u, u64 n) {
  if (k == PROC + PROC_P_UCRED) { u64 v = UCRED; memcpy(u, &v, n); return 0; }
  if (k == UCRED + UCRED_AUTHID) { memcpy(u, &authid, n); return 0; }
  if (k == PROC + PROC_SEED) { memcpy(u, game_seed, n); return 0; }
  if (k < KD || k + n > KD + SIZE) return -1;
  memcpy(u, mem + (k - KD), n); return 0;
}
int sdk_copyin(const void *u, u64 k, u64 n) { if (k < KD || k + n > KD + SIZE) return -1; memcpy(mem + (k - KD), u, n); return 0; }
long sc(long n, long a, long b, long c, long d, long e, long f) { (void)d; (void)e; (void)f; return n == 4 ? write((int)a, (void *)b, c) : -1; }
/* one program start: draw, then seed = seed + output + 1 */
static void start_program(u8 seed[4]) {
  u8 *key = mem + OFF_SEED_TABLE, out[20]; prng(key, mem + OFF_SEED_WORD, out); memcpy(seed, out, 4);
  unsigned carry = 1; for (int i = 19; i >= 0; i--) { carry += key[i] + out[i]; key[i] = carry; carry >>= 8; }
}
static int find_game(u32 *pid) { if (running) *pid = running; return running != 0; }
static void tick(void) {
  u8 other[4]; ticks++;
  if (steal_every && ticks % steal_every == 0) start_program(other);
  if (launch_at && ticks == launch_at) { start_program(game_seed); authid = launch_authid; running = 77; }
}
int main(int c, char **v) {
  FILE *f = c == 6 ? fopen(v[1], "rb") : 0; if (!f || fread(mem, 1, SIZE, f) != SIZE) return 2;
  steal_every = atoi(v[2]); launch_at = atoi(v[3]); launch_authid = strtoul(v[4], 0, 16);
  if (!strcmp(v[5], "running")) running = 5;
  if (!strcmp(v[5], "other key")) mem[OFF_PROC_KEY] ^= 1;
  if (!strcmp(v[5], "other list")) mem[OFF_LIST + 15] = 0x12;
  memcpy(before, mem, SIZE);
  u64 args[5] = {0, 0, 0, 0, KD}; runtime_prepare(args); int rc = diag_main(); fflush(stdout);
  size_t changed = 0; for (size_t i = 0; i < SIZE; i++) if (mem[i] != before[i]) changed++;
  printf("RC %d\nSEED %02x%02x%02x%02x\nCHANGED %zu\n", rc, game_seed[0], game_seed[1], game_seed[2], game_seed[3], changed);
  return 0;
}
