/* Offline simulator for LeonidaLoader 2.0 (menu v0.8). Maps the loader into an x86_64
 * macOS process (Rosetta on Apple silicon) and calls the patched places of one of its two
 * programs against a fake game memory. Everything the program does between them is the
 * loader's real code. No socket is opened, files are redirected into the sandbox folder.
 *
 *   simulator <loader.elf> <scenario> <sandbox> <program 0|1>
 *
 * The scenario is a list of steps, done one after the other:
 *   mem <addr> <hex bytes>   set game memory (unknown memory reads as zeros)
 *   bad <addr> <size>        this range cannot be read
 *   language <n>             console language; -1 = the system call fails, -2 = no such function,
 *                            -100 = the library does not open (as if nothing is given)
 *   kernel <0|1>             game memory through the kernel (default) or through ps5debug
 *   log-reads                print every address that is read (for memory taken from a console)
 *   base <n>                 what the loader adds to every address of the game (hexadecimal)
 *   no-memory                malloc fails for the file's buffer
 *   unreachable              the helper's round reports that the game is gone
 *   found                    the loader writes its line "game image at"
 *   read <cap>               the menu asks for its language: LANGUAGE <result> <bytes>, table<n>.bin
 *   round <n>                n rounds of the helper (every 250 ms) */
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
#include <sys/stat.h>
#include <sys/ucontext.h>
#include <time.h>
#include <unistd.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
#define PID 93
#define BOX 0x90013800ull               /* the settings mailbox */
static const struct program { u64 read, found, round, poll, log, lock, pid, base, mailbox, kernel, hidden, proc_read, proc_write; } programs[2] = {
  {0x34f00, 0x130dd, 0x11f70, 0x1aba0, 0x12330, 0x3688860, 0x368a870, 0x368a8a8, 0x369a9c0, 0x369a9cc, 0x3554028, 0x14ab0, 0x16f90},
  {0xa1ac0, 0x7fc9d, 0x7eb2d, 0x87760, 0x7eef0, 0x445ed80, 0x4460d90, 0x4460dc8, 0x4470ee0, 0x4470eec, 0x35e73d8, 0x81670, 0x83b50}};
static const struct program *P; static u64 slide = 0x47b50000;     /* as on a console once; it is another one every time */
static u8 *base; static u64 span; static const char *sandbox; static int language = -100, log_reads, no_memory, unreachable, polls, direct;
static void out(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); putchar('\n'); fflush(stdout); }

/* ---- fake game memory: sparse 4 KiB pages ---- */
struct page { u64 id; u8 data[4096]; struct page *next; }; static struct page *table[65536]; static struct { u64 a, n; } bad[16]; static int nbad;
static u8 *cell(u64 a, int make) {
  u64 id = a >> 12; struct page **p = &table[(id ^ id >> 16) & 0xffff];
  for (; *p; p = &(*p)->next) if ((*p)->id == id) return (*p)->data + (a & 4095);
  if (!make) return 0;
  *p = calloc(1, sizeof **p); (*p)->id = id; return (*p)->data + (a & 4095);
}
static int is_bad(u64 a, u64 n) { for (int i = 0; i < nbad; i++) if (a < bad[i].a + bad[i].n && bad[i].a < a + n) return 1; return 0; }
static int mem_get(u64 a, u8 *d, u64 n) { if (log_reads) out("READ 0x%llx %llu", a, n); if (is_bad(a, n)) return -1; for (; n--; a++, d++) { u8 *c = cell(a, 0); *d = c ? *c : 0; } return 0; }
static int mem_put(const char *how, u64 a, const u8 *s, u64 n) {
  char hex[65] = ""; for (u32 i = 0; i < n && i < 32; i++) sprintf(hex + 2 * i, "%02x", s[i]);
  out("%s 0x%llx %llu %s", how, a, n, hex); if (is_bad(a, n)) return -1; while (n--) *cell(a++, 1) = *s++; return 0; }
/* the two ways of the loader to the game: kernel (one page at a time, lock held) and ps5debug */
static pthread_mutex_t *lock_for(void *);
static int held(void) { int r = pthread_mutex_trylock(lock_for(base + P->lock)); if (!r) pthread_mutex_unlock(lock_for(base + P->lock)); return r != 0; }
static int kernel_read(int pid, u64 a, u8 *d, u64 n) { if (pid != PID || !held() || (a & 4095) + n > 4096) out("WRONG kernel read %d 0x%llx %llu", pid, a, n); return mem_get(a, d, n); }
static int kernel_write(int pid, const u8 *s, u64 a, u64 n) { if (pid != PID || !held() || (a & 4095) + n > 4096) out("WRONG kernel write %d 0x%llx %llu", pid, a, n); return mem_put("WRITE", a, s, n); }
static int debug_read(int pid, u64 a, u8 *d, u32 n) { direct++; if (pid != PID) out("WRONG pid %d", pid); return mem_get(a, d, n); }
static int debug_write(int pid, u64 a, const u8 *s, u32 n) { if (pid != PID) out("WRONG pid %d", pid); return mem_put("DEBUG-WRITE", a, s, n); }

/* ---- replacements for imports that touch the outside or differ from FreeBSD ---- */
static const char *redirect(const char *p) { static char b[4][1200]; static int k; char *r = b[k++ & 3]; snprintf(r, 1200, "%s%s%s", sandbox, *p == '/' ? "" : "/", p); return r; }
static int my_open(const char *p, int fl, int mode) { int f = fl & 3; if (fl & 8) f |= O_APPEND; if (fl & 0x200) f |= O_CREAT; if (fl & 0x400) f |= O_TRUNC; return open(redirect(p), f, mode); }
static FILE *my_fopen(const char *p, const char *m) { return fopen(redirect(p), m); }
static int my_mkdir(const char *p, int m) { return mkdir(redirect(p), (mode_t)m); }
static int my_stat(const char *p, u8 *b) { struct stat s; if (stat(redirect(p), &s)) return -1; memset(b, 0, 0x78); *(u16 *)(b + 8) = s.st_mode; *(u64 *)(b + 0x48) = s.st_size; return 0; }
static int my_rename(const char *a, const char *b) { return rename(redirect(a), redirect(b)); }
static int my_remove(const char *p) { return remove(redirect(p)); }
static void *my_opendir(const char *p) { (void)p; errno = ENOENT; return 0; }
static u64 buffers, freed; static void *buffer;
static void *my_malloc(u64 n) { if (n != 0x200001) return malloc(n); if (no_memory) return 0; buffers++; return buffer = malloc(n); }
static void my_free(void *p) { if (p && p == buffer) { freed++; buffer = 0; } free(p); }
static struct { void *key; pthread_mutex_t m; } locks[64];
static pthread_mutex_t *lock_for(void *k) { int i = 0; while (locks[i].key && locks[i].key != k) i++; if (!locks[i].key) { locks[i].key = k; pthread_mutex_init(&locks[i].m, 0); } return &locks[i].m; }
static int my_lock(void *k) { return pthread_mutex_lock(lock_for(k)); }
static int my_unlock(void *k) { return pthread_mutex_unlock(lock_for(k)); }
static struct tm *my_localtime(const time_t *t, struct tm *r) { return localtime_r(t, r); }
static struct { const char *name; void *fn; } overrides[] = {
  {"open", my_open}, {"fopen", my_fopen}, {"mkdir", my_mkdir}, {"stat", my_stat}, {"lstat", my_stat}, {"rename", my_rename}, {"remove", my_remove}, {"unlink", my_remove},
  {"opendir", my_opendir}, {"malloc", my_malloc}, {"free", my_free}, {"pthread_mutex_lock", my_lock}, {"pthread_mutex_unlock", my_unlock}, {"localtime_s", my_localtime}};
/* all that may be used as it is; anything else stops the run */
static const char *plain[] = {"munmap", "strlen", "memchr", "memset", "memmove", "memcpy", "__error", "snprintf", "strchr", "fclose", "strcspn", "strstr", "fread", "strtol", "calloc", "memcmp", "strcmp",
  "sprintf", "time", "strftime", "fprintf", "fsync", "vsnprintf", "ferror", "strncmp", "write", "read", "close", "fgets", "fflush", "strrchr", "strnlen", "fwrite", "qsort", "realloc", "strtod", "strncpy", "clock_gettime"};
static void missing(const char *n) { out("UNSUPPORTED-IMPORT %s", n); _exit(0); }
static u8 *stubs; static int nstub;
static void *trap(const char *n) {   /* mov rdi,name; mov rax,missing; and rsp,-16; call rax */
  u8 *p = stubs + 64 * nstub++; void *m = (void *)missing; memcpy(p, "\x48\xbf", 2); memcpy(p + 2, &n, 8); memcpy(p + 10, "\x48\xb8", 2); memcpy(p + 12, &m, 8);
  memcpy(p + 20, "\x48\x83\xe4\xf0\xff\xd0", 6); return p;
}

/* ---- replacements inside the loader ---- */
static u32 firmware(void) { return 0x14420001; }
static int poll(void) { polls++; return unreachable ? -1 : 0; }
static int get_param(int id, int *v) { if (id != 1 || language == -1) return 0x80a10003; *v = language; return 0; }
static void *open_library(const char *n) { out("LIBRARY %s lock %d", n, held()); return language != -100 && !strcmp(n, "libSceSystemService.sprx") ? &language : 0; }
static void *library_symbol(void *l, const char *n) { return l == &language && language != -2 && !strcmp(n, "sceSystemServiceParamGetInt") ? (void *)get_param : 0; }
static long no_syscall(long n) { out("SYSCALL %ld", n); return -1; }
static void replace(u64 va, void *fn) { u8 *p = base + va; memcpy(p, "\x48\xb8", 2); memcpy(p + 2, &fn, 8); memcpy(p + 10, "\xff\xe0", 2); }
static void crash(int sig, siginfo_t *si, void *uc) {
  u64 rip = ((ucontext_t *)uc)->uc_mcontext->__ss.__rip;
  out("CRASH sig %d rip 0x%llx addr 0x%llx", sig, rip >= (u64)base && rip < (u64)base + span ? rip - (u64)base : rip, (u64)si->si_addr); _exit(0);
}
static u64 num(const u8 *d, u64 o, int n) { u64 v = 0; memcpy(&v, d + o, n); return v; }
static void load(const char *path) {
  int fd = open(path, O_RDONLY); struct stat st; if (fd < 0 || fstat(fd, &st)) { perror(path); exit(2); }
  u8 *f = mmap(0, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0); u64 ph = num(f, 32, 8), dyn = 0; int n = num(f, 56, 2);
  for (int i = 0; i < n; i++) { u8 *p = f + ph + 56 * i; if (num(p, 0, 4) == 1) { u64 e = num(p, 16, 8) + num(p, 40, 8); if (e > span) span = e; } if (num(p, 0, 4) == 2) dyn = num(p, 8, 8); }
  span = (span + 0xffff) & ~0xffffull;
  base = mmap(0, span, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANON, -1, 0); if (base == MAP_FAILED) { perror("mmap rwx"); exit(2); }
  /* exactly like elfldr: only filesz bytes exist */
  for (int i = 0; i < n; i++) { u8 *p = f + ph + 56 * i; if (num(p, 0, 4) == 1) memcpy(base + num(p, 16, 8), f + num(p, 8, 8), num(p, 32, 8)); }
  u64 rela = 0, relasz = 0, sym = 0, str = 0;
  for (u8 *d = f + dyn; num(d, 0, 8); d += 16) { u64 v = num(d, 8, 8); switch (num(d, 0, 8)) { case 5: str = v; break; case 6: sym = v; break; case 7: rela = v; break; case 8: relasz = v; break; } }
  stubs = mmap(0, 65536, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANON, -1, 0);
  for (u64 o = rela; o < rela + relasz; o += 24) {
    u64 where = num(base, o, 8), info = num(base, o + 8, 8), add = num(base, o + 16, 8), v = 0; u32 t = (u32)info;
    if (t == 8) v = (u64)base + add;
    else if (t == 6 || t == 7 || t == 1) {
      u8 *s = base + sym + 24 * (info >> 32); const char *nm = (char *)base + str + num(s, 0, 4);
      if (num(s, 8, 8)) v = (u64)base + num(s, 8, 8) + add;
      for (size_t k = 0; !v && k < sizeof overrides / sizeof *overrides; k++) if (!strcmp(nm, overrides[k].name)) v = (u64)overrides[k].fn;
      for (size_t k = 0; !v && k < sizeof plain / sizeof *plain; k++) if (!strcmp(nm, plain[k])) v = (u64)dlsym(RTLD_DEFAULT, nm);
      if (!v) v = (u64)trap(nm);
    } else { printf("reloc type %u\n", t); exit(2); }
    memcpy(base + where, &v, 8);
  }
  replace(0x2060, firmware); replace(0x66b0, open_library); replace(0x6790, library_symbol); replace(0x6f00, kernel_read); replace(0x6e40, kernel_write);
  replace(P->proc_read, debug_read); replace(P->proc_write, debug_write); replace(P->poll, poll);
  /* an unpatched call in the library part would be a real system call: 0x73550.. are its entry points */
  (void)no_syscall;
  *(int *)(base + P->pid) = PID; *(u64 *)(base + P->base) = slide; *(u64 *)(base + P->mailbox) = BOX; *(int *)(base + P->kernel) = 1; *(int *)(base + P->hidden) = 1;
}
static void *target(u64 site) { u8 *p = base + site; int d; if (*p != 0xe8) { out("WRONG no call at 0x%llx", site); _exit(0); } memcpy(&d, p + 1, 4); return p + 5 + d; }
int main(int c, char **v) {
  if (c != 5) return 2;
  sandbox = v[3]; P = &programs[atoi(v[4]) & 1];
  static u8 alt[65536]; stack_t ss = {.ss_sp = alt, .ss_size = sizeof alt}; sigaltstack(&ss, 0);
  struct sigaction s = {.sa_sigaction = crash, .sa_flags = SA_SIGINFO | SA_ONSTACK}; sigaction(SIGSEGV, &s, 0); sigaction(SIGBUS, &s, 0); sigaction(SIGILL, &s, 0); sigaction(SIGTRAP, &s, 0);
  setenv("TZ", "UTC", 1); load(v[1]);
  FILE *f = fopen(v[2], "r"); if (!f) { perror(v[2]); return 2; }
  static char line[1 << 20]; int reads = 0;
  while (fgets(line, sizeof line, f)) {
    unsigned long long a, n; int k = 0, x;
    if (sscanf(line, "mem %llx %n", &a, &k) == 1) for (char *p = line + k; p[0] > ' ' && p[1] > ' '; p += 2) { unsigned b; sscanf(p, "%2x", &b); *cell(a++, 1) = b; }
    else if (sscanf(line, "bad %llx %llx", &a, &n) == 2) { bad[nbad].a = a; bad[nbad++].n = n; }
    else if (sscanf(line, "language %d", &language) == 1) {}
    else if (sscanf(line, "kernel %d", &x) == 1) *(int *)(base + P->kernel) = x;
    else if (!strncmp(line, "no-memory", 9)) no_memory = 1;
    else if (!strncmp(line, "log-reads", 9)) log_reads = 1;
    else if (sscanf(line, "base %llx", &a) == 1) *(u64 *)(base + P->base) = slide = a;
    else if (!strncmp(line, "unreachable", 11)) unreachable = 1;
    else if (!strncmp(line, "found", 5)) ((void (*)(const char *, ...))target(P->found))("game image at 0x%lx%s, every address of ours + 0x%lx%s", slide + 0x400000, "", slide, "");
    else if (sscanf(line, "read %llx", &a) == 1) {
      u8 *t = 0; u32 size = 0; int rc = ((int (*)(u32, u8 **, u32 *))(base + P->read))(a, &t, &size); out("LANGUAGE %d %u", rc, size);
      if (!rc) { char m[32]; snprintf(m, sizeof m, "/table%d.bin", reads); FILE *o = my_fopen(m, "wb"); fwrite(t, 1, size, o); fclose(o); }
      reads++;
    } else if (sscanf(line, "round %d", &x) == 1) while (x--) { int rc = ((int (*)(void))target(P->round))(); if (rc != (unreachable ? -1 : 0)) out("WRONG round %d", rc); }
    else if (line[0] > ' ') { out("WRONG step %s", line); break; }
  }
  out("END polls %d buffers %llu freed %llu direct %d locked %d", polls, buffers, freed, direct != 0, held());
  return 0;
}
