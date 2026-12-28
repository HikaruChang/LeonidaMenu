/* Auto-load for FW 14.42: stays in the background and does by itself what the
 * base pin and sending the loader do by hand, for every start of GTA VI.
 *
 *   1. While GTA VI is not running the kernel's seed is kept at the value that
 *      makes the next program load at 0x400000 (see src/basepin/basepin.c).
 *   2. When GTA VI has started the old seed is put back, and the loader inside
 *      this file is sent to elfldr on this console, the same way as from a computer.
 *   3. When GTA VI is closed it starts again at 1.
 *
 * The seed is the only thing it writes in the kernel, and it does nothing at all
 * when the kernel is not exactly the expected one. A second one ends by itself.
 * Log: /data/leonida/logs/auto.log
 *
 * 0.7.2, Hikaru (i@rua.moe)
 */
#define SDK_START sdk_start
#include "../basepin/kernel.h"
#include "loader_file.h"                /* made by build.py */

#define HIDDEN extern __attribute__((visibility("hidden")))
HIDDEN u8 loader_part1[], loader_part2[];       /* the loader's file, in two places */
HIDDEN u8 spare[];                              /* memory only the loader itself needs */
HIDDEN const u64 sdk_allproc;                   /* the kernel's list of processes */
HIDDEN void *sdk_symbol(int pid, u32 library, const char *name);

#define FOLDER      "/data/leonida"
#define LOADER_FILE FOLDER "/auto/loader.elf"
#define LOADER_LOG  FOLDER "/logs/loader.log"
#define AUTO_LOG    FOLDER "/logs/auto.log"
#define WORK_SIZE   0x100000

#define POLL_MS     5                   /* how often the seed is looked at */
#define LOOK_MS     250                 /* how often GTA VI is looked for after a program start */
#define LOOKS       40                  /* so many times, that is 10 s */
#define SLOW_MS     5000                /* and this often in between */
#define START_WAIT  20                  /* seconds between the game's start and the loader */
#define RETRY_WAIT  15
#define OTHER_WAIT  60                  /* the loader of the game before may need so long to end */
#define ATTEMPTS    4

enum {
  SYS_read = 3, SYS_open = 5, SYS_close = 6, SYS_munmap = 73, SYS_fsync = 95, SYS_socket = 97, SYS_connect = 98,
  SYS_setsockopt = 105, SYS_rename = 128, SYS_flock = 131, SYS_shutdown = 134, SYS_mkdir = 136, SYS_sysctl = 202,
  SYS_clock_gettime = 232, SYS_nanosleep = 240, SYS_sigaction = 416, SYS_thr_set_name = 464, SYS_lseek = 478,
};
enum { EINTR = 4, EAGAIN = 35 };
enum { MENU_THERE = 15, LOADER_RUNS = 17 };     /* exit codes of the loader */

static int g_log = -1;
static int (*g_notify)(int, const void *, u64, int);

/* ---- texts ---- */
static void nap(long ms) { long ts[2] = {ms / 1000, ms % 1000 * 1000000}; call(SYS_nanosleep, (long)ts, 0, 0); }
static char *add(char *p, const char *s) { while (*s) *p++ = *s++; return p; }
static char *add_number(char *p, long v, int digits) {
  char b[20]; int n = 0;
  if (v < 0) { *p++ = '-'; v = -v; }
  do { b[n++] = '0' + v % 10; v /= 10; } while (v || n < digits);
  while (n) *p++ = b[--n];
  return p;
}
#define NO_NUMBER (-99999)
static void note(const char *text, long number) {
  static char line[400]; char *p = line; long now[2] = {0, 0};
  call(SYS_clock_gettime, 0, (long)now, 0);
  p = add_number(p, now[0] / 3600 % 24, 2); *p++ = ':'; p = add_number(p, now[0] / 60 % 60, 2); *p++ = ':'; p = add_number(p, now[0] % 60, 2);
  p = add(add(p, " UTC  "), text);
  if (number != NO_NUMBER) { *p++ = ' '; p = add_number(p, number, 1); }
  *p++ = '\n'; *p = 0;
  say(line);
  if (g_log >= 0) { io(g_log, line, p - line, 1); call(SYS_fsync, g_log, 0, 0); }
}
static void popup(const char *text) {
  static u8 request[0xc30];             /* the same request as the loader's */
  for (u32 i = 0; i < sizeof request; i++) request[i] = 0;
  add(add((char *)request + 45, "Leonida: "), text);
  if (g_notify) g_notify(0, request, sizeof request, 0);
  note(text, NO_NUMBER);
}

/* ---- the loader's file ---- */
static u32 g_crc[256];
static u32 crc(u32 c, const u8 *p, u64 n) { while (n--) c = g_crc[(c ^ *p++) & 255] ^ c >> 8; return c; }
static int file_ok(void) {
  long n, fd = call(SYS_open, (long)LOADER_FILE, 0, 0); u64 size = 0; u32 c = ~0u;
  if (fd < 0) return 0;
  while ((n = call(SYS_read, fd, (long)spare, WORK_SIZE)) > 0) { c = crc(c, spare, n); size += n; }
  call(SYS_close, fd, 0, 0);
  return !n && size == LOADER_SIZE && ~c == LOADER_CRC;
}
/* Kept as a file, so that its 36 MB do not stay in memory while the game runs. */
static int unpack(void) {
  static const u8 first[] = { LOADER_FIRST };   /* this file has its own ELF header there */
  const char *temporary = LOADER_FILE ".new";
  int fd = call(SYS_open, (long)temporary, 0x601, 0666);        /* write, create, empty */
  if (fd < 0) return -1;
  int rc = io(fd, (void *)first, sizeof first, 1) || io(fd, loader_part1 + sizeof first, PART1_SIZE - sizeof first, 1) ||
           io(fd, loader_part2, LOADER_SIZE - PART1_SIZE, 1) || call(SYS_fsync, fd, 0, 0) < 0;
  call(SYS_close, fd, 0, 0);
  return rc || call(SYS_rename, (long)temporary, (long)LOADER_FILE, 0) < 0 ? -1 : 0;
}

/* ---- processes ---- */
#define ENTRY      0x440                /* struct kinfo_proc, at least */
#define ENTRY_PID  0x48
#define ENTRY_NAME 0x1bf
#define PROC_PID   0xbc
#define GAME       "eboot.bin"
#define LOADER     "payload.elf"        /* the name elfldr gives to what it starts */
static long g_list_error;               /* of the last request for the list */
static u32 g_programs;                  /* how many the last complete list had */
static int named(const u8 *p, const char *name) { while (*name && *p == (u8)*name) p++, name++; return *p == (u8)*name; }
/* Calls visit for every program with this name until it returns something else than 0. */
static u32 each(const char *program, u32 (*visit)(u32 pid, void *), void *more) {
  static const int name[4] = {1, 14, 8, 0};     /* the loader's request: every process once */
  u64 size = WORK_SIZE; u32 result = 0;
  g_list_error = sc(SYS_sysctl, (long)name, 4, (long)spare, (long)&size, 0, 0);
  if (!g_list_error && (size < ENTRY || *(u32 *)spare < ENTRY)) g_list_error = 1;       /* not this list */
  if (g_list_error) return 0;
  g_programs = size / *(u32 *)spare;
  for (u64 i = 0; !result && i + ENTRY <= size; i += *(u32 *)(spare + i)) {
    if (*(u32 *)(spare + i) < ENTRY) break;
    if (named(spare + i + ENTRY_NAME, program)) result = visit(*(u32 *)(spare + i + ENTRY_PID), more);
  }
  return result;
}
static u32 is_pid(u32 pid, void *wanted) { return pid == *(u32 *)wanted; }
static int runs(const char *program, u32 pid) { return each(program, is_pid, &pid) || g_list_error; }   /* in doubt it runs */
static int running(u32 pid) { return runs(GAME, pid); }
/* Not sdk_get_proc: that one remembers old answers, wrong after days. */
static u64 find_process(u32 pid) {
  u64 process = 0; u32 id;
  if (sdk_copyout(sdk_allproc, &process, 8)) return 0;
  for (int i = 0; process && i < 4000; i++) {
    if (sdk_copyout(process + PROC_PID, &id, 4)) return 0;
    if (id == pid) return process;
    if (sdk_copyout(process, &process, 8)) return 0;
  }
  return 0;
}
static u32 is_gta(u32 pid, void *seed) {
  u64 process = find_process(pid);
  return process && is_target(process, seed) ? pid : 0;
}

/* Keep the seed at target until GTA VI runs. Returns its pid, got is the seed it took. */
static u32 wait_for_gta(u64 kd, const u8 target[20], u8 got[4]) {
  u8 saved[20], now[20]; u32 pid = each(GAME, is_gta, got), looks = LOOKS, failed = 0;
  if (pid) return pid;                  /* it was there first */
  if (rd(kd, OFF_SEED_TABLE, saved, 20)) return 0;
  if (same(saved, target, 20)) {        /* left behind by one that was ended: any other value will do */
    long now[2] = {0, 0}; call(SYS_clock_gettime, 0, (long)now, 0);
    prng(target, (u8 *)&now[1], saved);
  }
  if (guarded_write(kd, OFF_SEED_TABLE, target, 20)) return 0;
  note("ready for GTA VI", NO_NUMBER);
  for (u32 t = POLL_MS; !pid; t += POLL_MS) {
    nap(POLL_MS);
    if (rd(kd, OFF_SEED_TABLE, now, 20)) { if (++failed == 200) return 0; continue; }
    failed = 0;
    if (!same(now, target, 20)) {       /* a program started, maybe GTA VI */
#ifndef NO_REARM                        /* only the tests leave this out */
      guarded_write(kd, OFF_SEED_TABLE, target, 20);
#endif
      looks = LOOKS;
    }
    if (looks ? t % LOOK_MS == 0 : t % SLOW_MS == 0) { if (looks) looks--; pid = each(GAME, is_gta, got); }
  }
  if (guarded_write(kd, OFF_SEED_TABLE, saved, 20)) note("the old seed could not be put back", NO_NUMBER);
  return pid;
}

/* ---- the loader ---- */
/* Sends the file to elfldr. Returns the connection. */
static int send_loader(void) {
  static const struct __attribute__((packed)) { u8 len, family; u8 port[2], ip[4], zero[8]; } elfldr = {16, 2, {9021 >> 8, 9021 & 255}, {127, 0, 0, 1}, {0}};
  long n, rc, file = call(SYS_open, (long)LOADER_FILE, 0, 0), fd = call(SYS_socket, 2, 1, 0);
  if (file < 0 || fd < 0) { rc = file < 0 ? file : fd; goto failed; }
  long limit[2] = {30, 0}, pause[2] = {1, 0};
  sc(SYS_setsockopt, fd, 0xffff, 0x1005, (long)limit, 16, 0);   /* sending */
  sc(SYS_setsockopt, fd, 0xffff, 0x1006, (long)pause, 16, 0);   /* receiving */
  if ((rc = call(SYS_connect, fd, (long)&elfldr, 16)) < 0) goto failed;
  while ((n = call(SYS_read, file, (long)spare, WORK_SIZE)) > 0) if (io(fd, spare, n, 1)) { rc = -1; goto failed; }
  if (n < 0) { rc = n; goto failed; }
  call(SYS_close, file, 0, 0);
  call(SYS_shutdown, fd, 1, 0);         /* that was all */
  return fd;
failed:
  if (file >= 0) call(SYS_close, file, 0, 0);
  if (fd >= 0) call(SYS_close, fd, 0, 0);
  return rc;
}
/* The loader's last "exit <number>", from the end of its log. */
static long loader_result(void) {
  long n, result = -1, fd = call(SYS_open, (long)LOADER_LOG, 0, 0);
  if (fd < 0) return -1;
  call(SYS_lseek, fd, -300, 2);
  n = call(SYS_read, fd, (long)spare, 300);
  call(SYS_close, fd, 0, 0);
  for (long i = 0; i + 8 < n; i++) if (same(spare + i, (const u8 *)"] exit ", 7))
    for (result = 0, i += 7; i < n && spare[i] >= '0' && spare[i] <= '9'; i++) result = result * 10 + spare[i] - '0';
  return result;
}
static u32 highest(u32 pid, void *most) { if (pid > *(u32 *)most) *(u32 *)most = pid; return 0; }
static u32 newest_loader(void) { u32 pid = 0; each(LOADER, highest, &pid); return pid; }
static int game_stays(u32 pid, int seconds) {
  while (seconds--) { nap(1000); if (!running(pid)) return 0; }
  return 1;
}
static void load_menu(u32 pid) {
  int wait, others = 0;
  if (!game_stays(pid, START_WAIT)) return;
  for (int i = 1; i <= ATTEMPTS; i++) {
    wait = RETRY_WAIT;
    u32 before = newest_loader(), loader = 0;
    long n, fd = file_ok() || (note("the loader's file is damaged", NO_NUMBER), 0) ? send_loader() : -1;
    if (fd < 0) note("the loader could not be sent to elfldr (port 9021), error", -fd);
    else {
      note("loader sent, attempt", i);
      /* What it prints is in its own log. elfldr ends the connection long before the loader ends, so look at the process. */
      do n = call(SYS_read, fd, (long)spare, 4096); while ((n > 0 || n == -EAGAIN || n == -EINTR) && running(pid));
      call(SYS_close, fd, 0, 0);
      for (int t = 0; t < 10 && !loader && running(pid); t++) { nap(1000); loader = newest_loader(); if (loader == before) loader = 0; }
      while (loader && running(pid) && runs(LOADER, loader)) nap(1000);
      if (!running(pid)) return;
      note("the loader ended while GTA VI runs, exit code", n = loader_result());
      if (n == MENU_THERE || (n == LOADER_RUNS && others++)) return;    /* sent by somebody else */
      if (n == LOADER_RUNS) wait = OTHER_WAIT;
    }
    if (i < ATTEMPTS && !game_stays(pid, wait)) return;
  }
  popup("the menu could not be loaded (see logs/loader.log). To try again close GTA VI and start it again.");
}

int runtime_prepare(void *args) { g_args = args; return 0; }

int diag_main(void) {
  static const char *const folders[] = {FOLDER, FOLDER "/logs", FOLDER "/auto"};
  static const long ignore[4] = {1, 0, 0, 0};   /* struct sigaction with SIG_IGN */
  u64 kd = *(u64 *)((u8 *)g_args + 0x20); u32 count = 0;
  call(SYS_sigaction, 13, (long)ignore, 0);     /* SIGPIPE: whoever sent this file may be gone */
  int rc = kd ? sdk_start(g_args) : 1;
  if (!rc && !(g_notify = sdk_symbol(-1, 1, "sceKernelSendNotificationRequest"))) g_notify = sdk_symbol(-1, 0x2001, "sceKernelSendNotificationRequest");
  for (int i = 0; i < 3; i++) call(SYS_mkdir, (long)folders[i], 0777, 0);
  int lock = call(SYS_open, (long)(FOLDER "/auto/lock"), 0x202, 0666);
  if (lock >= 0 && call(SYS_flock, lock, 6, 0) == -EAGAIN) { popup("auto-load is already on."); return 0; }
  call(SYS_rename, (long)AUTO_LOG, (long)(AUTO_LOG ".old"), 0);
  g_log = call(SYS_open, (long)AUTO_LOG, 0x601, 0666);
  note("auto-load 0.7.1+fix4 by Hikaru", NO_NUMBER);
  if (!g_notify) note("messages on the screen are not possible", NO_NUMBER);

  if (rc || !layout_ok(kd, &count)) { popup("auto-load works only on firmware 14.42. Nothing was changed."); return 1; }  /* often only in the log */
  call(SYS_thr_set_name, -1, (long)"LeonidaAuto.elf", 0);
  for (u32 i = 0; i < 256; i++) { u32 c = i; for (int k = 0; k < 8; k++) c = c >> 1 ^ (c & 1 ? 0xedb88320 : 0); g_crc[i] = c; }
  if (!file_ok() && (unpack() || !file_ok())) { popup("auto-load could not write /data/leonida/auto/loader.elf. Is the storage full?"); return 1; }
  call(SYS_munmap, (long)loader_part1, PART1_SIZE, 0);
  call(SYS_munmap, (long)loader_part2, LOADER_SIZE - PART1_SIZE, 0);
  call(SYS_munmap, (long)(spare + WORK_SIZE), SPARE_SIZE - WORK_SIZE, 0);

  u8 x[20] = { SEED_BYTES }, word[4], target[20], expect[20], zero4[4] = {0, 0, 0, 0}, got[4];
  if (rd(kd, OFF_SEED_WORD, word, 4)) return 1;
  copy(target, x, 20); put32(target, be32(x) - be32(word));
  prng(x, zero4, expect);
  running(0);
  if (g_list_error) { note("list of programs, error", -g_list_error); popup("auto-load cannot see which programs run and is off."); return 1; }
  note("programs running", g_programs);
  popup("auto-load 0.7.1+fix4 by Hikaru is on. Start GTA VI at any time, the menu loads by itself.");
  for (;;) {
    u32 pid = wait_for_gta(kd, target, got);
    if (!pid) { popup("auto-load lost its access to the kernel and is off now."); return 1; }
    note("GTA VI is running, pid", pid);
    if (same(got, expect, 4)) load_menu(pid);
    else popup("GTA VI started before auto-load was ready. Close GTA VI and start it again.");
    while (running(pid)) nap(1000);
    note("GTA VI was closed", NO_NUMBER);
  }
}
