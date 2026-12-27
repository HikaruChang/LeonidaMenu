/* Offline simulator for the loader. Maps the loader ELF into an x86_64 macOS
 * process (Rosetta on Apple silicon), runs its real main() against a fake
 * ps5debug and a fake game address space, and prints every read, write, protect,
 * alloc and free that would have reached the console.
 *
 * Nothing leaves this process: no socket is ever opened to a real host, kill()
 * is only printed, and every file path is redirected into the sandbox folder.
 *
 *   simulator <loader.elf> <scenario> <sandbox> main [virtual seconds]
 *   simulator <loader.elf> <scenario> <sandbox> guard      the write functions alone
 *   simulator <loader.elf> <scenario> <sandbox> language   the language reader alone, twice
 *
 * Scenario lines:  mem <addr> <hex bytes> | noexec | log-reads
 *   poke <addr> <hex bytes>   changes the loader itself before it starts
 *   enomem <size>   allocations of at least <size> fail the way ps5debug reports it
 *   busy <addr> <size>   the game already uses this range
 *   split           PROTECT changes only the asked range (not what ps5debug does)
 *   pool-used       an earlier client took a pooled 0x4000 page in this session
 *   gave-up         an earlier loader gave up in this session: its control page is
 *                   still there and its 0x4000 page is back in the pool
 *   refuse <n>      the first n PROTECT requests fail
 *   drop <n>        the first n PROTECT requests end the connection without an answer
 *   language <n>    console language; -1 = the system call fails, -2 = no such function
 *   firmware <n>    hexadecimal, 14420001 unless given
 *   script <slot> <heap>   once <slot> is changed the menu gets a script call: <heap> is set
 *   lose <addr>     writes to this address are reported as done but do not stick
 *   at <ms> <addr> <hex bytes>   the game changes its memory so long after the loader started
 * Anything not listed reads back as zeros, as game code does on FW 14.42. */
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/ucontext.h>
#include <time.h>
#include <unistd.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
#define PID 93
#define OK 0x80000000u
static u8 *base; static u64 span; static const char *sandbox;
static u64 vtime_ns = 1000000000ull; static u64 limit_ns;
static u32 firmware = 0x14420001; static int noexec, split, log_reads, language = -100; static u64 enomem, script_slot, menu_heap, lose; static int refuse, drop; static pthread_mutex_t outlock = PTHREAD_MUTEX_INITIALIZER;
static void out(const char *f, ...) {
  va_list a; pthread_mutex_lock(&outlock); va_start(a, f); vprintf(f, a); va_end(a);
  putchar('\n'); fflush(stdout); pthread_mutex_unlock(&outlock);
}
static void show_maps(void);
static void finish(const char *why, int rc) { show_maps(); out("END %s %d", why, rc); _exit(0); }

/* ---- fake game memory: sparse 4 KiB pages, unknown = zero ---- */
struct page { u64 id; u8 data[4096]; struct page *next; }; static struct page *table[65536];
static u8 *cell(u64 a, int make) {
  u64 id = a >> 12; struct page **p = &table[(id ^ id >> 16) & 0xffff];
  for (; *p; p = &(*p)->next) if ((*p)->id == id) return (*p)->data + (a & 4095);
  if (!make) return 0;
  *p = calloc(1, sizeof **p); (*p)->id = id; return (*p)->data + (a & 4095);
}
static void mem_get(u64 a, u8 *d, u64 n) { for (; n--; a++, d++) { u8 *c = cell(a, 0); *d = c ? *c : 0; } }
static void mem_put(u64 a, const u8 *s, u64 n) { while (n--) *cell(a++, 1) = *s++; }
struct map { char name[33]; u64 start, end; u16 prot; }; static struct map maps[4096]; static int nmaps;
static void add_map(const char *n, u64 s, u64 e, int p) { struct map *m = &maps[nmaps++]; strcpy(m->name, n); m->start = s; m->end = e; m->prot = p; }
static void show_maps(void) { for (int i = 0; i < nmaps; i++) if (strcmp(maps[i].name, "executable")) out("MAP 0x%llx 0x%llx %d", maps[i].start, maps[i].end, maps[i].prot); }

/* Allocation as in ps5debug 1.3.4 proc_remote.c. mmap without MAP_FIXED moves up
 * past used ranges; its errno comes back as the "address" with a success status.
 * Hint 0x4000 goes through a pool: the first segment is exactly the request, the
 * next one twice as big, and freed pool pages stay mapped. */
static u64 real_alloc(u64 hint, u64 n) {
  if (enomem && n >= enomem) return 12;
  u64 a = hint; for (int i = 0; i < nmaps; i++) if (maps[i].start < a + n && a < maps[i].end) { a = maps[i].end; i = -1; }
  add_map("(NoName)", a, a + n, noexec ? 3 : 7); return a;
}
static u64 pool_base, pool_size, pool_used, pool_next, pool_free[64]; static int npool;
static u64 pool_alloc(u64 n) {
  if (npool) return pool_free[--npool];
  if (pool_size - pool_used < n) { pool_size = pool_next > n ? pool_next : n; pool_base = real_alloc(0x4000, pool_size); pool_used = 0; pool_next = pool_size * 2; }
  u64 a = pool_base + pool_used; pool_used += n; return a;
}

/* ---- fake ps5debug on a socketpair ---- */
static int full(int fd, void *b, size_t n, int wr) {
  for (u8 *p = b; n;) { ssize_t k = wr ? write(fd, p, n) : read(fd, p, n); if (k <= 0) return -1; p += k; n -= k; } return 0;
}
static u64 seen[65536]; static int nseen;
static void note_read(u64 a, u32 n, const u8 *d) {
  if (!log_reads) return;
  for (int i = 0; i < nseen; i++) if (seen[i] == a) return;
  if (nseen < 65536) seen[nseen++] = a;
  u64 v = 0; memcpy(&v, d, n < 8 ? n : 8); out("READ 0x%llx %u -> 0x%llx", a, n, v);
}
static void *server(void *arg) {
  int fd = (int)(intptr_t)arg; u32 h[3]; static u8 body[256];
  while (!full(fd, h, 12, 0)) {
    if (h[0] != 0xffaabbcc || h[2] > sizeof body) { out("PROTOCOL-ERROR %x %x %x", h[0], h[1], h[2]); break; }
    if (h[2] && full(fd, body, h[2], 0)) break;
    u32 pid, n, st = OK; u64 a; memcpy(&pid, body, 4); memcpy(&a, body + 4, 8); memcpy(&n, body + 12, 4);
    if (h[1] == 0xbd000501) { const char *v = "ps5debug-NG by Pharaoh2k v1.3.4 [81ba2994a00813f8]"; u32 l = strlen(v); full(fd, &l, 4, 1); full(fd, (void *)v, l, 1); continue; }
    if (h[1] == 0xbd000502) { u16 v = 5; full(fd, &v, 2, 1); continue; }
    if (pid != PID) { out("BAD-PID %u cmd %x", pid, h[1]); st = 0xf0000001; full(fd, &st, 4, 1); continue; }
    if (h[1] == 0xbdaa000a) { u8 r[188] = {0}; strcpy((char *)r + 0x6c, "PPSA01547"); full(fd, &st, 4, 1); full(fd, r, sizeof r, 1); continue; }
    if (h[1] == 0xbdaa0004) {
      u32 c = nmaps; full(fd, &st, 4, 1); full(fd, &c, 4, 1);
      for (u32 i = 0; i < c; i++) { u8 r[58] = {0}; memcpy(r, maps[i].name, 32); memcpy(r + 32, &maps[i].start, 8); memcpy(r + 40, &maps[i].end, 8); memcpy(r + 56, &maps[i].prot, 2); full(fd, r, 58, 1); }
      continue;
    }
    if (h[1] == 0xbdaa0002) { u8 *d = malloc(n); mem_get(a, d, n); note_read(a, n, d); full(fd, &st, 4, 1); full(fd, d, n, 1); free(d); continue; }
    if (h[1] == 0xbdaa0003) {
      full(fd, &st, 4, 1); u8 *d = malloc(n + 1); if (full(fd, d, n, 0)) break;
      char hex[0x401] = ""; for (u32 i = 0; i < n && i < 0x200; i++) sprintf(hex + 2 * i, "%02x", d[i]);
      out("WRITE 0x%llx %u %s", a, n, hex); if (!lose || a != lose) mem_put(a, d, n); free(d); if (script_slot && a == script_slot) mem_put(menu_heap, (const u8 *)"\1\2\3\4", 4);
      full(fd, &st, 4, 1); continue;
    }
    if (h[1] == 0xbdaa000e) {
      u64 got = a == 0x4000 ? pool_alloc(n) : real_alloc(a, n); out("WANT 0x%llx 0x%x", a, n);
      if (got >= 0x4000) out("ALLOC 0x%llx 0x%x", got, n); else out("ERRNO %llu", got);
      full(fd, &st, 4, 1); full(fd, &got, 8, 1); continue;
    }
    if (h[1] == 0xbdaa000c) {
      out("FREE 0x%llx 0x%x", a, n);
      if (a >= pool_base && a < pool_base + pool_size) pool_free[npool++] = a;
      else for (int i = 0; i < nmaps; i++) if (maps[i].start >= a && maps[i].end <= a + n) maps[i--] = maps[--nmaps];
      full(fd, &st, 4, 1); continue;
    }
    if (h[1] == 0xbdaa0008) {
      u32 prot; memcpy(&prot, body + 16, 4);
      if (drop) { drop--; out("DROPPED 0x%llx", a); break; }
      if (refuse) { refuse--; out("REFUSED 0x%llx", a); st = 0xf0000001; full(fd, &st, 4, 1); continue; }
      out("PROTECT 0x%llx 0x%x %u", a, n, prot);
      for (int i = 0, had = nmaps; i < had; i++) {
        struct map m = maps[i]; u64 e = a + n; if (m.start >= e || a >= m.end) continue;
        /* kernel_set_vmem_protection writes one byte in the map entry: the whole
         * entry changes, however small the request was */
        if (!split) { maps[i].prot = noexec ? prot & 3 : prot; continue; }
        if (m.start < a) { add_map(m.name, m.start, a, m.prot); maps[i].start = a; }
        if (m.end > e) { add_map(m.name, e, m.end, m.prot); maps[i].end = e; }
        maps[i].prot = noexec ? prot & 3 : prot;
      }
      full(fd, &st, 4, 1); continue;
    }
    out("UNKNOWN-CMD %x len %u", h[1], h[2]); st = 0xf0000001; full(fd, &st, 4, 1);
  }
  close(fd); return 0;
}

/* ---- replacements for imports that touch the outside or differ from FreeBSD ---- */
static const char *redirect(const char *p) { static __thread char b[4][1200]; static __thread int k; char *r = b[k++ & 3]; snprintf(r, 1200, "%s%s%s", sandbox, *p == '/' ? "" : "/", p); return r; }
static int my_open(const char *p, int fl, int mode) { return open(redirect(p), fl, mode); }
static FILE *my_fopen(const char *p, const char *m) { return fopen(redirect(p), m); }
static int my_mkdir(const char *p, int m) { return mkdir(redirect(p), (mode_t)m); }
static int my_stat(const char *p, u8 *b) { struct stat s; if (stat(redirect(p), &s)) return -1; memset(b, 0, 0x78); *(u16 *)(b + 8) = s.st_mode; *(u64 *)(b + 0x48) = s.st_size; return 0; }
static int my_rename(const char *a, const char *b) { return rename(redirect(a), redirect(b)); }
static int my_remove(const char *p) { return remove(redirect(p)); }
static void *my_opendir(const char *p) { (void)p; errno = ENOENT; return 0; }
static int my_kill(int pid, int sig) { out("KILL %d %d", pid, sig); return 0; }
static pthread_t main_thread;
/* only the main thread moves the virtual clock; helpers really wait a little */
static struct { u64 ns, a; u8 d[64]; u32 n; } events[32]; static int nevents, passed;
static void advance(u64 ns) { if (!pthread_equal(pthread_self(), main_thread)) { usleep(500); return; }
  for (; passed < nevents && vtime_ns >= events[passed].ns; passed++) { out("EVENT 0x%llx", events[passed].a); mem_put(events[passed].a, events[passed].d, events[passed].n); }
  if (__sync_add_and_fetch(&vtime_ns, ns) > limit_ns) finish("time-limit", 0); }
static int my_usleep(u32 us) { advance(us * 1000ull); return 0; }
static u32 my_sleep(u32 s) { advance(s * 1000000000ull); return 0; }
static int my_nanosleep(const struct timespec *t, void *r) { (void)r; advance(t->tv_sec * 1000000000ull + t->tv_nsec); return 0; }
static int my_clock(int id, struct timespec *t) { (void)id; u64 v = __sync_add_and_fetch(&vtime_ns, 1000); t->tv_sec = v / 1000000000; t->tv_nsec = v % 1000000000; return 0; }
static int my_socket(int a, int b, int c) { (void)a; (void)b; (void)c; int p[2]; if (socketpair(AF_UNIX, SOCK_STREAM, 0, p)) return -1; close(p[1]); return p[0]; }
static int my_connect(int fd, const u8 *sa, u32 n) {
  (void)n; u16 port = sa[2] << 8 | sa[3]; int p[2];
  if (port != 744 || socketpair(AF_UNIX, SOCK_STREAM, 0, p)) { errno = ECONNREFUSED; return -1; }
  dup2(p[0], fd); close(p[0]); pthread_t t; pthread_create(&t, 0, server, (void *)(intptr_t)p[1]); return 0;
}
static int my_setsockopt(void) { return 0; }
static int refuse_net(void) { errno = ENETDOWN; return -1; }
static int my_sysctl(const int *mib, u32 n, u8 *old, size_t *len, void *nw, size_t nl) {
  (void)n; (void)nw; (void)nl; static const struct { int pid; const char *name; } P[] = {{106, "LeonidaLoader.elf"}, {PID, "eboot.bin"}, {1, "mini-syscore.elf"}};
  if (mib[0] != 1 || mib[1] != 14) { out("SYSCTL %d.%d", mib[0], mib[1]); errno = ENOENT; return -1; }
  if (old) { memset(old, 0, 3 * 0x448); for (int i = 0; i < 3; i++) { u8 *e = old + i * 0x448; *(u32 *)e = 0x448; *(u32 *)(e + 0x48) = P[i].pid; strcpy((char *)e + 0x1bf, P[i].name); } }
  *len = 3 * 0x448; return 0;
}
static int my_sysctlbyname(const char *n, char *o, size_t *l, void *a, size_t b) { (void)n; (void)a; (void)b; if (o) { strcpy(o, "simulated 14.42\n"); *l = 17; } return 0; }
static int my_notify(int a, const u8 *req, size_t n, int b) { (void)a; (void)n; (void)b; out("POPUP %s", req + 45); return 0; }
#define NLOCK 4096
static struct { void *key; pthread_mutex_t m; } locks[NLOCK]; static pthread_mutex_t locklock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t *lock_for(void *k) {
  pthread_mutex_lock(&locklock); int i = 0; while (locks[i].key && locks[i].key != k) i++;
  if (!locks[i].key) { locks[i].key = k; pthread_mutex_init(&locks[i].m, 0); }
  pthread_mutex_unlock(&locklock); return &locks[i].m;
}
static int my_mutex_init(void *k, void *a) { (void)a; lock_for(k); return 0; }
static int my_mutex_lock(void *k) { return pthread_mutex_lock(lock_for(k)); }
static int my_mutex_unlock(void *k) { return pthread_mutex_unlock(lock_for(k)); }
static int my_zero(void) { return 0; }
static int my_thread(pthread_t *t, void *a, void *(*f)(void *), void *x) { (void)a; out("THREAD 0x%llx", (u64)((u8 *)f - base)); return pthread_create(t, 0, f, x); }
static u64 my_tsc(void) { return 1000000000ull; }
static struct tm *my_localtime(const time_t *t, struct tm *r) { return localtime_r(t, r); }
static struct { const char *name; void *fn; } overrides[] = {
  {"open", my_open}, {"_open", my_open}, {"fopen", my_fopen}, {"mkdir", my_mkdir}, {"stat", my_stat}, {"lstat", my_stat}, {"rename", my_rename},
  {"remove", my_remove}, {"unlink", my_remove}, {"opendir", my_opendir}, {"kill", my_kill}, {"usleep", my_usleep}, {"sleep", my_sleep}, {"nanosleep", my_nanosleep},
  {"clock_gettime", my_clock}, {"socket", my_socket}, {"connect", my_connect}, {"setsockopt", my_setsockopt}, {"sysctl", my_sysctl}, {"sysctlbyname", my_sysctlbyname},
  {"sceKernelSendNotificationRequest", my_notify}, {"pthread_mutex_init", my_mutex_init}, {"pthread_mutex_lock", my_mutex_lock}, {"pthread_mutex_unlock", my_mutex_unlock},
  {"pthread_attr_init", my_zero}, {"pthread_attr_setstacksize", my_zero}, {"pthread_attr_setdetachstate", my_zero}, {"pthread_attr_destroy", my_zero}, {"pthread_create", my_thread},
  {"sceKernelGetTscFrequency", my_tsc}, {"bind", refuse_net}, {"listen", refuse_net}, {"accept", refuse_net}, {"sendto", refuse_net}, {"recvfrom", refuse_net}, {"getifaddrs", refuse_net},
  {"signal", my_zero}, {"localtime_s", my_localtime}};
/* imports with no safe equivalent: stop the run and say which one was reached */
static const char *forbidden[] = {"access", "freopen", "fdopen", "fchmod", "pwrite", "ioctl", "abort", "readdir", "fstat", "getpeername", "getsockname"};
static void missing(const char *n) {
  if (!pthread_equal(pthread_self(), main_thread)) { out("HELPER-PARKED %s", n); for (;;) pause(); }
  out("UNSUPPORTED-IMPORT %s", n); finish("unsupported", 0); }
static u8 *stubs; static int nstub;
static void *trap(const char *n) {   /* mov rdi,name; mov rax,missing; and rsp,-16; call rax */
  u8 *p = stubs + 64 * nstub++; void *m = (void *)missing; memcpy(p, "\x48\xbf", 2); memcpy(p + 2, &n, 8); memcpy(p + 10, "\x48\xb8", 2); memcpy(p + 12, &m, 8);
  memcpy(p + 20, "\x48\x83\xe4\xf0\xff\xd0", 6); return p;
}

/* ---- replacements for the loader's kernel helpers ---- */
static u64 fake_symbol(const char *kind, const char *n) { static u64 next = 0x800000000; out("%s %s", kind, n); return next += 0x40; }
static u64 k_dlsym(int pid, u32 h, const char *n) { (void)h; if (pid != PID) out("DLSYM-PID %d", pid); return fake_symbol("DLSYM", n); }
static u64 k_resolve(int pid, u32 h, const char *n) { (void)h; if (pid != PID) out("DLSYM-PID %d", pid); return fake_symbol("RESOLVE", n); }
static int k_handle(int pid, const char *n, u32 *h) { (void)pid; out("LIB %s", n); *h = 0x20; return 0; }
static u64 k_root(void) { return 0xffff800012340000; }
static u32 k_fw(void) { return firmware; }
static int k_copyout(u64 k, void *u, u64 n) { (void)u; out("KERNEL-READ 0x%llx %llu", k, n); return -1; }
static int k_copyin(const void *u, u64 k, u64 n) { (void)u; out("KERNEL-WRITE 0x%llx %llu", k, n); return -1; }
static int mdbg_read(int pid, u64 a, u8 *d, u64 n) { (void)pid; mem_get(a, d, n); note_read(a, n, d); return 0; }
static int mdbg_write(int pid, const u8 *s, u64 a, u64 n) { (void)pid; char hex[65] = ""; for (u32 i = 0; i < n && i < 32; i++) sprintf(hex + 2 * i, "%02x", s[i]);
  out("DIRECT-WRITE 0x%llx %llu %s", a, n, hex); mem_put(a, s, n); return 0; }
/* system libraries: only the one that knows the console language */
static int get_param(int id, int *v) { if (id != 1 || language == -1) return 0x80a10003; *v = language; return 0; }
static void *open_library(const char *n) {
  int held = pthread_mutex_trylock(lock_for(base + 0x219bd18)); if (!held) pthread_mutex_unlock(lock_for(base + 0x219bd18));
  out("LIBRARY %s lock %d", n, held != 0); return language != -100 && !strcmp(n, "libSceSystemService.sprx") ? &language : 0; }
static void *library_symbol(void *l, const char *n) { return l == &language && language != -2 && !strcmp(n, "sceSystemServiceParamGetInt") ? (void *)get_param : 0; }
static long k_syscall(long n) { out("SYSCALL %ld", n); return -1; }
static void replace(u64 va, void *fn) { u8 *p = base + va; memcpy(p, "\x48\xb8", 2); memcpy(p + 2, &fn, 8); memcpy(p + 10, "\xff\xe0", 2); }

static void crash(int sig, siginfo_t *si, void *uc) {
  u64 rip = ((ucontext_t *)uc)->uc_mcontext->__ss.__rip;
  out("CRASH sig %d rip 0x%llx addr 0x%llx", sig, rip >= (u64)base && rip < (u64)base + span ? rip - (u64)base : rip, (u64)si->si_addr);
  u64 *sp = (u64 *)((ucontext_t *)uc)->uc_mcontext->__ss.__rsp; for (int i = 0, k = 0; i < 400 && k < 8; i++) if (sp[i] > (u64)base && sp[i] < (u64)base + 0x99d000) { out("  stack 0x%llx", sp[i] - (u64)base); k++; }
  finish("crash", 1);
}
static u64 num(const u8 *d, u64 o, int n) { u64 v = 0; memcpy(&v, d + o, n); return v; }
static void load(const char *path) {
  int fd = open(path, O_RDONLY); struct stat st; if (fd < 0 || fstat(fd, &st)) { perror(path); exit(2); }
  u8 *f = mmap(0, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0); u64 ph = num(f, 32, 8), dyn = 0; int n = num(f, 56, 2);
  for (int i = 0; i < n; i++) { u8 *p = f + ph + 56 * i; if (num(p, 0, 4) == 1) { u64 e = num(p, 16, 8) + num(p, 40, 8); if (e > span) span = e; } if (num(p, 0, 4) == 2) dyn = num(p, 8, 8); }
  span = (span + 0xffff) & ~0xffffull;
  base = mmap(0, span, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANON, -1, 0); if (base == MAP_FAILED) { perror("mmap rwx"); exit(2); }
  /* exactly like elfldr: only filesz bytes exist, so a cave outside filesz would crash here too */
  for (int i = 0; i < n; i++) { u8 *p = f + ph + 56 * i; if (num(p, 0, 4) == 1) memcpy(base + num(p, 16, 8), f + num(p, 8, 8), num(p, 32, 8)); }
  u64 rela = 0, relasz = 0, sym = 0, str = 0, jmp = 0, jmpsz = 0;
  for (u8 *d = f + dyn; num(d, 0, 8); d += 16) { u64 v = num(d, 8, 8); switch (num(d, 0, 8)) { case 5: str = v; break; case 6: sym = v; break; case 7: rela = v; break; case 8: relasz = v; break; case 23: jmp = v; break; case 2: jmpsz = v; break; } }
  stubs = mmap(0, 65536, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANON, -1, 0);
  for (int pass = 0; pass < 2; pass++) for (u64 o = pass ? jmp : rela, e = o + (pass ? jmpsz : relasz); o < e; o += 24) {
    u64 where = num(base, o, 8), info = num(base, o + 8, 8), add = num(base, o + 16, 8), v = 0; u32 t = (u32)info;
    if (t == 8) v = (u64)base + add;
    else if (t == 6 || t == 7 || t == 1) {
      u8 *s = base + sym + 24 * (info >> 32); const char *nm = (char *)base + str + num(s, 0, 4);
      if (num(s, 8, 8)) v = (u64)base + num(s, 8, 8);
      for (size_t k = 0; !v && k < sizeof overrides / sizeof *overrides; k++) if (!strcmp(nm, overrides[k].name)) v = (u64)overrides[k].fn;
      for (size_t k = 0; !v && k < sizeof forbidden / sizeof *forbidden; k++) if (!strcmp(nm, forbidden[k])) v = (u64)trap(nm);
      if (!v) v = (u64)dlsym(RTLD_DEFAULT, nm);
      if (!v) v = (u64)trap(nm);
    } else { printf("reloc type %u\n", t); exit(2); }
    memcpy(base + where, &v, 8);
  }
  replace(0x360, k_syscall); replace(0x20e0, k_fw); replace(0x2d90, k_dlsym); replace(0x2dd0, k_copyin); replace(0x2fc0, k_copyout);
  replace(0x31b0, k_root); replace(0x3c70, k_root); replace(0x3440, k_handle); replace(0x3620, k_resolve);
  replace(0x6880, open_library); replace(0x6960, library_symbol);
  replace(0x6bc0, my_zero); replace(0x7090, mdbg_read);
  /* 0x6d30 is the mdbg half of the direct writer 0x6e70; 0x6e70 itself stays real */
  replace(0x6d30, mdbg_write);
}
static void scenario(const char *path) {
  FILE *f = fopen(path, "r"); if (!f) { perror(path); exit(2); } static char line[1 << 20];
  while (fgets(line, sizeof line, f)) {
    unsigned long long a, n; int k = 0;
    if (!strncmp(line, "noexec", 6)) noexec = 1; else if (!strncmp(line, "split", 5)) split = 1; else if (!strncmp(line, "log-reads", 9)) log_reads = 1;
    else if (sscanf(line, "enomem %llx", &a) == 1) enomem = a;
    else if (sscanf(line, "busy %llx %llx", &a, &n) == 2) add_map("game", a, a + n, 3);
    else if (!strncmp(line, "pool-used", 9)) pool_alloc(0x4000);
    else if (!strncmp(line, "gave-up", 7)) { pool_free[npool] = pool_alloc(0x4000); npool++; real_alloc(0x9200000000, 0x4000); }
    else if (sscanf(line, "refuse %d", &refuse) == 1 || sscanf(line, "drop %d", &drop) == 1) {}
    else if (sscanf(line, "language %d", &language) == 1 || sscanf(line, "firmware %x", &firmware) == 1) {}
    else if (sscanf(line, "script %llx %llx", &a, &n) == 2) { script_slot = a; menu_heap = n; }
    else if (sscanf(line, "lose %llx", &a) == 1) lose = a;
    else if (sscanf(line, "at %llu %llx %n", &n, &a, &k) == 2) {
      if (nevents == 32) exit(2);
      events[nevents].ns = vtime_ns + n * 1000000; events[nevents].a = a; u32 i = 0;
      for (char *p = line + k; p[0] > ' ' && p[1] > ' ' && i < 64; p += 2) { unsigned v; sscanf(p, "%2x", &v); events[nevents].d[i++] = v; }
      events[nevents++].n = i; }
    else if (sscanf(line, "poke %llx %n", &a, &k) == 1) for (char *p = line + k; p[0] > ' ' && p[1] > ' '; p += 2) { unsigned v; sscanf(p, "%2x", &v); base[a++] = v; }
    else if (sscanf(line, "mem %llx %n", &a, &k) == 1) for (char *p = line + k; p[0] > ' ' && p[1] > ' '; p += 2) { unsigned v; sscanf(p, "%2x", &v); *cell(a++, 1) = v; }
  }
  fclose(f);
}
/* Call the three write entry points directly with every boundary case. */
static void guard_test(void) {
  static u8 buf[0x4000]; int (*wr)(int, u64, const void *, u32) = (void *)(base + 0x12b40), (*pr)(int, u64, u32, u32) = (void *)(base + 0x12970), (*di)(int, const void *, u64, u64) = (void *)(base + 0x6e70);
  static const struct { u64 a; u32 n; } C[] = {{0x4000, 16}, {0x3ffff0, 16}, {0x3ffff0, 17}, {0x400000, 1}, {0x401040, 16}, {0x6f98edb, 5}, {0x92cbfff, 1}, {0x92cbfff, 2}, {0x92cc000, 8},
    {0xa626ec0, 8}, {0xa73b690, 8}, {0xa746878, 8}, {0x9200000000, 0x400}, {0x9200400000, 0x4000}, {0xfffffffffffffff0, 0x20}};
  extern int close(int); int fd = my_socket(0, 0, 0); u8 sa[16] = {16, 2, 2, 0xe8}; my_connect(fd, sa, 16); *(int *)(base + 0x215c01c) = fd; *(int *)(base + 0x219dd20) = PID;
  for (size_t i = 0; i < sizeof C / sizeof *C; i++) {
    out("CASE 0x%llx %u", C[i].a, C[i].n);
    if (C[i].a < 0xfffffffffffffff0) out("RET write %d", wr(PID, C[i].a, buf, C[i].n)); else out("RET write %d", *(u8 *)(base + 0x12b40) == 0xe9 ? wr(PID, C[i].a, buf, C[i].n) : 0);
    out("RET protect %d", pr(PID, C[i].a, C[i].n, 7)); if (C[i].a < 0xfffffffffffffff0) out("RET direct %d", di(PID, buf, C[i].a, C[i].n)); out("LOST %d", *(u8 *)(base + 0x219dd44));
  }
  /* the code-patch writer: expected = NULL means "zeros, so the cave is free" */
  static const u8 code[16] = "\x90\x90\x90\x90\x90\x90\x90\x90\x90\x90\x90\x90\x90\x90\x90\x90"; int (*patcher)(u64, const void *, const void *, int) = (void *)(base + 0x156c0);
  out("CASE patcher"); out("RET patcher %d", patcher(0x6f98ed8, 0, code, 16)); out("LOST %d", *(u8 *)(base + 0x219dd44));
  finish("guard", 0);
}
/* What the menu gets for "load the language file": result, size, table. The game's
 * memory is reached the direct way, as on a console. */
static void language_test(void) {
  int (*get)(u32, u8 **, u32 *) = (void *)(base + 0x2e2e0); *(u32 *)(base + 0x21addf8) = 1;
  for (int i = 0; i < 2; i++) {
    u8 *table = 0; u32 size = 0; int rc = get(0x80000, &table, &size); out("LANGUAGE %d %u", rc, size);
    if (!rc) { char n[32]; snprintf(n, sizeof n, "/table%d.bin", i); FILE *f = my_fopen(n, "wb"); fwrite(table, 1, size, f); fclose(f); }
  }
  finish("language", 0);
}
int main(int c, char **v) {
  if (c < 5) return 2; sandbox = v[3]; limit_ns = vtime_ns + (c > 5 ? strtoull(v[5], 0, 0) : 120) * 1000000000ull;
  static u8 alt[65536]; stack_t ss = {.ss_sp = alt, .ss_size = sizeof alt}; sigaltstack(&ss, 0);
  struct sigaction s = {.sa_sigaction = crash, .sa_flags = SA_SIGINFO | SA_ONSTACK}; sigaction(SIGSEGV, &s, 0); sigaction(SIGBUS, &s, 0); sigaction(SIGILL, &s, 0); sigaction(SIGTRAP, &s, 0); sigaction(SIGFPE, &s, 0);
  main_thread = pthread_self(); signal(SIGPIPE, SIG_IGN); setenv("TZ", "UTC", 1); load(v[1]);
  static const struct { u64 s, e; int p; } G[] = {{0x400000, 0x92cc000, 5}, {0x92cc000, 0xa228000, 1}, {0xa228000, 0xa74c000, 1}, {0xa74c000, 0xa778000, 3}, {0xa778000, 0xa8ec000, 1}, {0xa8ec000, 0xaf38000, 3}, {0xaf38000, 0xeae4000, 3}};
  for (int i = 0; i < 7; i++) add_map("executable", G[i].s, G[i].e, G[i].p);
  scenario(v[2]);
  if (!strcmp(v[4], "guard")) guard_test();
  if (!strcmp(v[4], "language")) language_test();
  char *argv[] = {"LeonidaLoader.elf", 0}, *envp[] = {0}; int (*entry)(int, char **, char **) = (void *)(base + 0xbd40);
  int rc = entry(1, argv, envp); finish("exit", rc);
}
