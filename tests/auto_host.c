/* Runs the finished auto-load payload (its real machine code) on this computer
 * and plays the console: kernel memory behind the pipe trick, the generator of the
 * bases, processes, files and elfldr. Time is made up, so hours take a moment.
 * Built and driven by test_auto.py.
 *
 *   auto_host <payload> <loader> <kernel data> <scenario> <sandbox> <seconds>
 *
 * Scenario lines (times in ms since the start of the payload):
 *   start <at> <pid> <authid> <visible after> <name>    a program starts
 *   stop <at> <pid>
 *   every <ms>            another small program starts so often
 *   loader <ms> <code>    the next loader ends by itself after <ms>; without such a
 *                         line it stays until ten seconds after the game was closed
 *   elfldr <from> <to>    elfldr does not answer in this time
 *   holds                 elfldr keeps the connection until the loader ends (the console's closes it at once)
 *   damage <at>           a byte of the unpacked loader file changes
 *   lost <at>             kernel access stops working
 *   gone                  nobody listens to the payload's output
 *   locked | nospace | nolist | firmware <hex>                                     */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/ucontext.h>
#include <unistd.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;

#define KD 0xffffffff80000000UL
#define KD_SIZE 0x3200000UL
#define HEAP 0xffffca0000000000UL
#define HEAP_SIZE 0x400000UL
#define PIPE (HEAP + 0x3f0000)
#define OFF_SEED 0x2c6b730UL
#define OFF_WORD 0xda415cUL
#define OFF_ALLPROC 0x28d9ea0UL
#define SELF 300
enum { MASTER = 100, VICTIM, PIPE_READ, PIPE_WRITE, SOCKET = 200, FILES = 1000 };

static u8 *kd, *heap, *base; static u64 span; static const char *sandbox;
static u8 *loader; static u64 loader_size;
static u64 now_us, limit_us;
static u32 firmware = 0x1442; static int gone, nospace, nolist, holds, ignores_pipe; static u64 lost = ~0ull, every, down_from, down_to, damage = ~0ull;
#define out(...) (printf(__VA_ARGS__), putchar('\n'))
#define MS (now_us / 1000)

/* ---- kernel memory ---- */
static u8 *kernel(u64 a, u64 n) {
  if (a >= KD && a + n <= KD + KD_SIZE) return kd + (a - KD);
  if (a >= HEAP && a + n <= HEAP + HEAP_SIZE) return heap + (a - HEAP);
  return 0;
}
#define K64(a) (*(u64 *)kernel(a, 8))
#define K32(a) (*(u32 *)kernel(a, 4))
static u32 rol(u32 x, int n) { return x << n | x >> (32 - n); }
static void draw(const u8 key[20], const u8 word[4], u8 result[20]) {
  u32 w[80] = {0}, h[5] = {0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0}, s[5];
  for (int i = 0; i < 5; i++) w[i] = __builtin_bswap32(*(u32 *)(key + 4 * i));
  w[0] += __builtin_bswap32(*(u32 *)word);
  for (int i = 16; i < 80; i++) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
  memcpy(s, h, 20);
  for (int i = 0; i < 80; i++) {
    u32 f = i < 20 ? (s[1] & s[2]) | (~s[1] & s[3]) : i < 40 || i >= 60 ? s[1] ^ s[2] ^ s[3] : (s[1] & s[2]) | (s[1] & s[3]) | (s[2] & s[3]);
    u32 k = i < 20 ? 0x5a827999 : i < 40 ? 0x6ed9eba1 : i < 60 ? 0x8f1bbcdc : 0xca62c1d6, t = rol(s[0], 5) + f + s[4] + k + w[i];
    s[4] = s[3]; s[3] = s[2]; s[2] = rol(s[1], 30); s[1] = s[0]; s[0] = t;
  }
  for (int i = 0; i < 5; i++) *(u32 *)(result + 4 * i) = __builtin_bswap32(h[i] + s[i]);
}

/* ---- processes ---- */
static struct program { int pid, there; u64 authid, visible; char name[32]; u64 proc; } programs[4096]; static int nprograms;
static struct program *add_program(int pid, u64 authid, u64 visible, const char *name) {
  static u64 slot; struct program *p = &programs[nprograms++];
  u64 proc = HEAP + 0x1000 * (slot++ % 0x300), cred = proc + 0x800, dynlib = proc + 0xa00;
  memset(kernel(proc, 0x1000), 0, 0x1000);
  *p = (struct program){.pid = pid, .there = 1, .authid = authid, .visible = visible, .proc = proc}; strcpy(p->name, name);
  K64(proc + 0x40) = cred; K64(proc + 0x3e8) = dynlib; K32(proc + 0xbc) = pid;
  if (!visible) K64(cred + 0x58) = authid;
  K64(proc) = K64(KD + OFF_ALLPROC); K64(KD + OFF_ALLPROC) = proc; return p;
}
static void start(int pid, u64 authid, u64 after, const char *name) {
  u8 *seed = kd + OFF_SEED, drawn[20]; draw(seed, kd + OFF_WORD, drawn);
  struct program *p = add_program(pid, authid, after ? now_us + after * 1000 : 0, name);
  memcpy(kernel(p->proc + 0xca4, 4), drawn, 4);
  if (!strcmp(name, "eboot.bin")) out("START %d at %llu seed %02x%02x%02x%02x", pid, MS, drawn[0], drawn[1], drawn[2], drawn[3]);
  unsigned carry = 1; for (int i = 19; i >= 0; i--) { carry += seed[i] + drawn[i]; seed[i] = carry; carry >>= 8; }
}
static void stop(int pid) {
  for (int i = 0; i < nprograms; i++) if (programs[i].pid == pid && programs[i].there) {
    u64 at = KD + OFF_ALLPROC; while (K64(at) != programs[i].proc) at = K64(at);
    K64(at) = K64(programs[i].proc); programs[i].there = 0;
  }
}
static int game_runs(void) { for (int i = 0; i < nprograms; i++) if (programs[i].there && !strcmp(programs[i].name, "eboot.bin")) return 1; return 0; }

/* ---- elfldr and the loaders it runs ---- */
static struct { u64 after; int code; } planned[16]; static int nplanned, nloaders;
static struct connection { int pid, used, sending, running, code, timeout_ms, connected, told; u64 ends, got; int bad; } connections[64];
static char *redirect(const char *p) { static char b[4][1100]; static int k; char *r = b[k++ & 3]; snprintf(r, 1100, "%s%s", sandbox, p); return r; }
static void loader_ends(struct connection *c) {
  c->running = 0; stop(c->pid); out("LOADER-END at %llu code %d", MS, c->code);
  FILE *f = fopen(redirect("/data/leonida/logs/loader.log"), "a"); fprintf(f, "[2026-12-26 00:00:00] exit %d (log: /data/leonida/logs/loader.log)\n", c->code); fclose(f);
}

/* ---- time ---- */
static struct event { u64 at; int kind, pid; u64 authid, after; char name[32]; } events[256]; static int nevents, next_event;
static int by_time(const void *a, const void *b) { u64 x = ((struct event *)a)->at, y = ((struct event *)b)->at; return x < y ? -1 : x > y ? 1 : ((struct event *)a)->pid - ((struct event *)b)->pid; }
static void finish(const char *why, long rc);
static void advance(u64 us) {
  static u64 next_small; static int small = 1000;
  for (u64 end = now_us + us; now_us < end;) {
    u64 to = end; if (next_event < nevents && events[next_event].at < to) to = events[next_event].at > now_us ? events[next_event].at : now_us;
    if (every && next_small < to) to = next_small > now_us ? next_small : now_us;
    now_us = to;
    for (; next_event < nevents && events[next_event].at <= now_us; next_event++) {
      struct event *e = &events[next_event]; if (e->kind) start(e->pid, e->authid, e->after, e->name); else { out("STOP %d at %llu", e->pid, MS); stop(e->pid); }
    }
    if (every && now_us >= next_small) { if (small > 1000) stop(small); start(++small, 0x4800000000000007, 0, "helper.elf"); next_small = now_us + every * 1000; if (nprograms > 4000) nprograms = 40; }
    for (int i = 0; i < nprograms; i++) if (programs[i].there && programs[i].visible && programs[i].visible <= now_us) { programs[i].visible = 0; K64(K64(programs[i].proc + 0x40) + 0x58) = programs[i].authid; }
    if (now_us >= damage) { damage = ~0ull; int fd = open(redirect("/data/leonida/auto/loader.elf"), O_RDWR); pwrite(fd, "x", 1, 0x1234567); close(fd); }
    static u64 closed; if (game_runs()) closed = 0; else if (!closed) closed = now_us;
    for (int i = 0; i < 64; i++) if (connections[i].running && (connections[i].ends ? now_us >= connections[i].ends : closed && now_us >= closed + 10000000)) loader_ends(&connections[i]);
    if (now_us >= limit_us) finish("time", 0);
  }
}

/* ---- system calls ---- */
static int seed_writes;
static long kernel_write(u64 a, const void *s, u64 n) {
  u8 *k = kernel(a, n); if (!k) { out("PANIC write 0x%llx", a); finish("panic", 1); }
  if (a == KD + OFF_SEED && n == 20) seed_writes++; else out("KERNEL-WRITE %s 0x%llx %llu", a >= KD ? "data" : "heap", a >= KD ? a - KD : (a - HEAP) & 0xfff, n);
  memcpy(k, s, n); return n;
}
static u64 victim_target;
static long sys(long n, u64 a, u64 b, u64 c, u64 d, u64 e, u64 f) {
  static int nsockets; static char piece[64]; advance(1);
  struct connection *s = a >= SOCKET && a < SOCKET + 64 ? &connections[a - SOCKET] : 0; int file = a >= FILES ? (int)a - FILES : -1; long r;
#define HOST(x) return (r = (x)) < 0 ? -errno : r
  switch (n) {
  case 1: finish("exit", a);
  case 3:
    if (a == PIPE_READ) { u32 *p = (u32 *)kernel(PIPE, 24); u8 *k = kernel(K64(PIPE + 16) + p[2], c); if (!k) return -EFAULT; if (p[0] < c) { out("PANIC empty pipe"); finish("panic", 1); } memcpy((void *)b, k, c); return c; }
    if (file >= 0) HOST(read(file, (void *)b, c));
    if (!s || !s->used) return -EBADF;
    if (!s->timeout_ms) finish("blocked for ever", 1);
    if (s->running && !s->told++) { memcpy((void *)b, "some text", 9); return 9; }
    for (int i = 0; s->running && holds && i < s->timeout_ms; i++) advance(1000);
    return s->running && holds ? -35 : 0;
  case 4:
    if (a == PIPE_WRITE) { if (K32(PIPE)) { out("PANIC pipe not empty"); finish("panic", 1); } return kernel_write(K64(PIPE + 16) + K32(PIPE + 4), (void *)b, c); }
    if (a == 1) { if (gone) { if (!ignores_pipe) finish("killed by SIGPIPE", 1); return -EPIPE; } snprintf(piece, sizeof piece, "%s", ""); printf("PRINT %.*s", (int)c, (char *)b); return c; }
    if (file >= 0) { char path[1024]; if (nospace && !fcntl(file, F_GETPATH, path) && strstr(path, "/auto/")) return -28; HOST(write(file, (void *)b, c)); }
    if (!s || !s->connected) return -EPIPE;
    if (s->got + c > loader_size || memcmp(loader + s->got, (void *)b, c)) s->bad = 1;
    s->got += c; return c;
  case 5: r = open(redirect((char *)a), (int)b, (int)c); return r < 0 ? -errno : r + FILES;
  case 6: if (file >= 0) HOST(close(file)); if (s) { s->used = 0; s->connected = 0; return 0; } return -EBADF;
  case 20: return SELF;
  case 73: if (a < (u64)base || a + b > (u64)base + span) return -EINVAL; out("MUNMAP 0x%llx 0x%llx", a - (u64)base, b); HOST(munmap((void *)a, b));
  case 95: return 0;
  case 97: s = &connections[nsockets % 64]; *s = (struct connection){.used = 1}; return SOCKET + nsockets++ % 64;
  case 98: { const u8 *p = (u8 *)b; if (p[1] != 2 || (p[2] << 8 | p[3]) != 9021 || p[4] != 127 || c != 16) { out("CONNECT elsewhere"); return -61; }
    if (MS >= down_from && MS < down_to) return -61; s->connected = 1; return 0; }
  case 105:
    if (a == MASTER || a == VICTIM) {
      if (b != 41 || c != 46 || e != 20) return -EINVAL; if (now_us >= lost) return -EINVAL;
      if (a == MASTER) { victim_target = *(u64 *)d; return 0; }
      u8 *k = kernel(victim_target, 20); if (!k || victim_target < PIPE || victim_target >= PIPE + 24) { out("PANIC pktinfo 0x%llx", victim_target); finish("panic", 1); } memcpy(k, (void *)d, 20); return 0; }
    if (s && c == 0x1006) s->timeout_ms = (int)(*(u64 *)d * 1000); return 0;
  case 128: HOST(rename(redirect((char *)a), redirect((char *)b)));
  case 131: HOST(flock(file, (int)b));
  case 134: if (!s || !s->connected) return -57;
    s->code = nloaders < nplanned ? planned[nloaders].code : 0; s->ends = nloaders < nplanned ? now_us + planned[nloaders].after * 1000 : 0; s->running = 1;
    /* it does not move the seed here, so that the tests can compare that at the end */
    s->pid = 2000 + nloaders++; add_program(s->pid, 0x4800000000000010, 0, "payload.elf");
    out("SENT at %llu %s %llu", MS, !s->bad && s->got == loader_size ? "whole" : "WRONG", s->got); return 0;
  case 136: HOST(mkdir(redirect((char *)a), (mode_t)b));
  case 202: { const int *m = (int *)a;
    /* the kernel's rule: "all" (0) takes no fourth number. A console refused exactly that. */
    if (nolist || m[0] != 1 || m[1] != 14 || (m[2] ? m[2] != 8 || (b != 4 && b != 3) : b != 3)) return -EINVAL;
    u64 *size = (u64 *)d, need = 0; u8 *to = (u8 *)c;
    for (int i = 0; i < nprograms; i++) if (programs[i].there) { if (need + 0x440 > *size) return -ENOMEM;
      memset(to, 0, 0x440); *(u32 *)to = 0x440; *(u32 *)(to + 0x48) = programs[i].pid; strcpy((char *)to + 0x1bf, programs[i].visible ? "SceSysCore.elf" : programs[i].name); to += 0x440; need += 0x440; }
    *size = need; return 0; }
  case 232: { u64 *t = (u64 *)b; t[0] = 1766700000 + now_us / 1000000; t[1] = now_us % 1000000 * 1000; return 0; }
  case 240: { u64 *t = (u64 *)a; advance(t[0] * 1000000 + t[1] / 1000); return 0; }
  case 416: if (a == 13 && *(u64 *)b == 1) ignores_pipe = 1; return 0;
  case 464: out("NAME %s", (char *)b); for (int i = 0; i < nprograms; i++) if (programs[i].pid == SELF) strcpy(programs[i].name, (char *)b); return 0;
  case 478: HOST(lseek(file, (off_t)b, (int)c));
  case 649: { static u8 parameters[64]; *(u16 *)(parameters + 0x16) = firmware; *(void **)c = parameters; return 0; }
  }
  out("SYSCALL %ld", n); return -78;
}
static int notify(int a, const u8 *r, u64 n, int b) { out("POPUP at %llu %s", MS, a || b || n != 0xc30 ? "BAD REQUEST" : (char *)r + 45); return 0; }
/* What the arguments of a payload offer for this does not know the function for messages (seen on a console). */
static int find(int library, const char *name, void **result) { (void)library; (void)name; (void)result; return -1; }
static int error_number; static int *error(void) { return &error_number; }
/* one of the two numbers of the system library works, which one is not known */
static u64 sdk_find(int pid, u32 library, const char *name) { (void)pid;
  if (strcmp(name, "sceKernelSendNotificationRequest")) return (u64)error; return library == 0x2001 ? (u64)notify : 0; }
static u64 sdk_resolve(void) { return (u64)error; }

__asm__(".globl _entry_syscall\n_entry_syscall:\n .intel_syntax noprefix\n"
  " push rbp\n mov rbp, rsp\n and rsp, -16\n sub rsp, 16\n mov [rsp], r9\n mov r9, r8\n mov r8, r10\n mov rcx, rdx\n mov rdx, rsi\n mov rsi, rdi\n mov rdi, rax\n"
  " call _sys_c\n leave\n cmp rax, -4095\n jae 1f\n clc\n ret\n1: neg rax\n stc\n ret\n .att_syntax\n");
extern void entry_syscall(void);
__attribute__((used)) long sys_c(long n, u64 a, u64 b, u64 c, u64 d, u64 e, u64 f) { return sys(n, a, b, c, d, e, f); }

static void finish(const char *why, long rc) {
  const u8 *s = kd + OFF_SEED; printf("SEED "); for (int i = 0; i < 20; i++) printf("%02x", s[i]);
  printf("\nSEED-WRITES %d\nEND %s %ld at %llu\n", seed_writes, why, rc, MS); fflush(stdout); _exit(0);
}
static void crash(int sig, siginfo_t *si, void *uc) {
  u64 rip = ((ucontext_t *)uc)->uc_mcontext->__ss.__rip; out("CRASH %d rip 0x%llx address 0x%llx", sig, rip - (u64)base, (u64)si->si_addr - (u64)base); finish("crash", 1);
}
static u8 *whole(const char *path, u64 *size) {
  int fd = open(path, O_RDONLY); struct stat st; if (fd < 0 || fstat(fd, &st)) { perror(path); exit(2); }
  *size = st.st_size; u8 *p = mmap(0, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0); close(fd); return p;
}
static u64 num(const u8 *d, u64 o, int n) { u64 v = 0; memcpy(&v, d + o, n); return v; }
static void hook(u8 *p, void *fn) { memcpy(p, "\x49\xbb", 2); memcpy(p + 2, &fn, 8); memcpy(p + 10, "\x41\xff\xe3", 3); }   /* jump by r11: rax is the call's number */
int main(int argc, char **v) {
  if (argc != 7) return 2;
  u64 n; u8 *f = whole(v[1], &n), *data; loader = whole(v[2], &loader_size); data = whole(v[3], &n);
  kd = calloc(1, KD_SIZE); heap = calloc(1, HEAP_SIZE); memcpy(kd, data, n); sandbox = v[5]; limit_us = strtoull(v[6], 0, 0) * 1000000;
  static u8 alt[65536]; stack_t ss = {.ss_sp = alt, .ss_size = sizeof alt}; sigaltstack(&ss, 0);
  struct sigaction sa = {.sa_sigaction = crash, .sa_flags = SA_SIGINFO | SA_ONSTACK}; sigaction(SIGSEGV, &sa, 0); sigaction(SIGBUS, &sa, 0); sigaction(SIGILL, &sa, 0); sigaction(SIGTRAP, &sa, 0);
  /* like elfldr: every PT_LOAD, then the relative relocations only */
  u64 ph = num(f, 32, 8), sh = num(f, 40, 8);
  for (int i = 0; i < (int)num(f, 56, 2); i++) { u8 *p = f + ph + 56 * i; if (num(p, 0, 4) == 1 && num(p, 16, 8) + num(p, 40, 8) > span) span = num(p, 16, 8) + num(p, 40, 8); }
  span = (span + 0x3fff) & ~0x3fffull; base = mmap(0, span, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANON, -1, 0); if (base == MAP_FAILED) return 2;
  for (int i = 0; i < (int)num(f, 56, 2); i++) { u8 *p = f + ph + 56 * i; if (num(p, 0, 4) == 1) memcpy(base + num(p, 16, 8), f + num(p, 8, 8), num(p, 32, 8)); }
  for (int i = 0; i < (int)num(f, 60, 2); i++) { u8 *p = f + sh + 64 * i; if (num(p, 4, 4) != 4) continue;
    for (u64 o = num(p, 24, 8), e = o + num(p, 32, 8); o < e; o += 24) if ((u32)num(f, o + 8, 8) == 8) *(u64 *)(base + num(f, o, 8)) = (u64)base + num(f, o + 16, 8); }
  for (u64 a = 0; a < span; a += 0x4000) {      /* what no segment covers must not be touched */
    int rights = 0; for (int i = 0; i < (int)num(f, 56, 2); i++) { u8 *p = f + ph + 56 * i; u64 at = num(p, 16, 8); if (num(p, 0, 4) == 1 && a + 0x4000 > at && a < at + num(p, 40, 8)) rights = num(p, 4, 4) & 1 ? 7 : 3; }
    mprotect(base + a, 0x4000, rights);
  }
  hook(base + 0x2d90, sdk_find); hook(base + 0x3620, sdk_resolve);  /* they read tables this program does not have */
  add_program(1, 0x4800000000000001, 0, "mini-syscore.elf"); add_program(SELF, 0x4800000000000010, 0, "payload.elf");
  FILE *sc = fopen(v[4], "r"); char line[256]; if (!sc) return 2;
  while (fgets(line, sizeof line, sc)) {
    unsigned long long a, b, c; int pid; struct event e = {0};
    if (sscanf(line, "start %llu %d %llx %llu %31s", &a, &pid, &b, &c, e.name) == 5) { e.at = a * 1000; e.kind = 1; e.pid = pid; e.authid = b; e.after = c; events[nevents++] = e; }
    else if (sscanf(line, "stop %llu %d", &a, &pid) == 2) { e.at = a * 1000; e.pid = pid; events[nevents++] = e; }
    else if (sscanf(line, "every %llu", &every) == 1) {}
    else if (sscanf(line, "loader %llu %d", &a, &pid) == 2) { planned[nplanned].after = a; planned[nplanned++].code = pid; }
    else if (sscanf(line, "elfldr %llu %llu", &down_from, &down_to) == 2) {}
    else if (sscanf(line, "damage %llu", &a) == 1) damage = a * 1000;
    else if (sscanf(line, "lost %llu", &a) == 1) lost = a * 1000;
    else if (sscanf(line, "firmware %x", &firmware) == 1) {}
    else if (!strncmp(line, "gone", 4)) gone = 1; else if (!strncmp(line, "nospace", 7)) nospace = 1; else if (!strncmp(line, "nolist", 6)) nolist = 1; else if (!strncmp(line, "holds", 5)) holds = 1;
    else if (!strncmp(line, "locked", 6)) { mkdir(redirect("/data/leonida"), 0777); mkdir(redirect("/data/leonida/auto"), 0777); flock(open(redirect("/data/leonida/auto/lock"), O_RDWR | O_CREAT, 0666), LOCK_EX); }
    else if (line[0] > ' ') { printf("scenario? %s", line); return 2; }
  }
  qsort(events, nevents, sizeof *events, by_time);
  u8 *stub = mmap(0, 0x4000, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANON, -1, 0);
  memcpy(stub, "\xeb\x3e", 2); hook(stub + 0x40, find); memcpy(stub + 10, "\xeb\x54", 2); hook(stub + 0x60, entry_syscall);
  static int pair[2] = {MASTER, VICTIM}, pipes[2] = {PIPE_READ, PIPE_WRITE}, result; static u64 args[6];
  args[0] = (u64)stub; args[1] = (u64)pipes; args[2] = (u64)pair; args[3] = PIPE; args[4] = KD; args[5] = (u64)&result;
  ((void (*)(void *))(base + num(f, 24, 8)))(args); return 2;
}
