/* Kernel access for the base pin and for auto-load, FW 14.42 only: recognise the
 * kernel, read and write the seed of its generator, recognise GTA VI.
 * The kernel access itself is the loader's own (sdk_...).
 *
 * 0.7.2, Hikaru (i@rua.moe)
 */
#pragma once
typedef unsigned long u64;
typedef unsigned int u32;
typedef unsigned char u8;

extern long sc(long, long, long, long, long, long, long);
extern int sdk_syscall_init(void *);
extern int sdk_kernel_init(void *);
extern int sdk_klog_init(void);
extern int sdk_patch_init(void);
extern u64 sdk_get_proc(int);
extern int sdk_copyout(u64, void *, u64);       /* kernel -> here */
extern int sdk_copyin(const void *, u64, u64);  /* here -> kernel */

/* FW 14.42, relative to the start of the kernel data */
#define OFF_SEED_TABLE 0x2c6b730UL
#define OFF_SEED_WORD  0x00da415cUL
#define OFF_PROC_KEY   0x00a73370UL
#define OFF_BOOT_DRAW  0x2c6b784UL
#define OFF_LIST       0x20a4690UL      /* only read, to recognise the kernel */
#define LIST_CAPACITY  200
#define PROC_SEED      0xca4
#define PROC_P_UCRED   0x40
#define UCRED_AUTHID   0x58

static void *g_args;

static long call(long n, long a, long b, long c) { return sc(n, a, b, c, 0, 0, 0); }
static int io(int fd, void *data, u64 len, int writing) {
  u8 *p = data;
  while (len) { long n = call(writing ? 4 : 3, fd, (long)p, len); if (n <= 0) return -1; p += n; len -= n; }
  return 0;
}
static void say(const char *s) { u64 n = 0; while (s[n]) n++; io(1, (void *)s, n, 1); }
static void hex(u64 v) {
  char b[19]; const char *d = "0123456789abcdef";
  b[0] = '0'; b[1] = 'x';
  for (int i = 0; i < 16; i++) b[i + 2] = d[(v >> (60 - i * 4)) & 15];
  b[18] = '\n'; io(1, b, 19, 1);
}

#ifndef SDK_START
#define SDK_START runtime_prepare       /* called by start.S */
#endif
int SDK_START(void *args) {
  g_args = args;
  int rc;
  if ((rc = sdk_syscall_init(args))) { say("syscall init "); hex((long)rc); return rc; }
  if ((rc = sdk_kernel_init(args)))  { say("kernel init ");  hex((long)rc); return rc; }
  if ((rc = sdk_klog_init()))        { say("klog init ");    hex((long)rc); return rc; }
  if ((rc = sdk_patch_init()))       { say("patch init ");   hex((long)rc); return rc; }
  return 0;
}

/* ---- the kernel's SHA-1 based generator ---- */
static u32 rol(u32 x, int n) { return (x << n) | (x >> (32 - n)); }
static u32 be32(const u8 *p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static void put32(u8 *p, u32 v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static void copy(u8 *d, const u8 *s, int n) { for (int i = 0; i < n; i++) d[i] = s[i]; }
static int same(const u8 *a, const u8 *b, int n) { for (int i = 0; i < n; i++) if (a[i] != b[i]) return 0; return 1; }
static void prng(const u8 key[20], const u8 word[4], u8 out[20]) {
  u32 w[80];
  for (int i = 0; i < 16; i++) w[i] = i < 5 ? be32(key + 4 * i) : 0;
  w[0] += be32(word);                       /* the word only touches the top 32 bits */
  for (int i = 16; i < 80; i++) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
  u32 a = 0x67452301, b = 0xefcdab89, c = 0x98badcfe, d = 0x10325476, e = 0xc3d2e1f0;
  for (int i = 0; i < 80; i++) {
    u32 f, k;
    if (i < 20) { f = (b & c) | (~b & d); k = 0x5a827999; }
    else if (i < 40) { f = b ^ c ^ d; k = 0x6ed9eba1; }
    else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8f1bbcdc; }
    else { f = b ^ c ^ d; k = 0xca62c1d6; }
    u32 t = rol(a, 5) + f + e + k + w[i]; e = d; d = c; c = rol(b, 30); b = a; a = t;
  }
  put32(out, a + 0x67452301); put32(out + 4, b + 0xefcdab89); put32(out + 8, c + 0x98badcfe);
  put32(out + 12, d + 0x10325476); put32(out + 16, e + 0xc3d2e1f0);
}

/* The only kernel write outside SDK start-up. */
static int guarded_write(u64 kd, u64 off, const void *src, u64 len) {
  if (off != OFF_SEED_TABLE || len != 20) { say("GUARD_REJECT "); hex(off); return -1; }
  return sdk_copyin(src, kd + off, len);
}
static int rd(u64 kd, u64 off, void *dst, u64 len) { return sdk_copyout(kd + off, dst, len); }

/* Prove this is the expected kernel before any write. */
static int layout_ok(u64 kd, u32 *count) {
  static const u8 proc_key[20] = {0x00,0x52,0x42,0x01,0x73,0xff,0x50,0x53,0x04};
  u8 key[20], word[4], boot[20], zero[20], out[20];
  if (rd(kd, OFF_PROC_KEY, key, 20) || rd(kd, OFF_SEED_WORD, word, 4) || rd(kd, OFF_BOOT_DRAW, boot, 20)) return 0;
  for (int i = 0; i < 20; i++) zero[i] = 0;
  prng(zero, word, out);
  if (!same(key, proc_key, 20) || !same(out, boot, 20)) { say("REFUSED kernel layout differs\n"); return 0; }
  if (rd(kd, OFF_LIST, count, 4) || *count < 1 || *count > LIST_CAPACITY) { say("REFUSED list count\n"); return 0; }
  for (u32 i = 0; i < *count; i++) {
    u64 e = 0; if (rd(kd, OFF_LIST + 8 + i * 8, &e, 8)) return 0;
    if ((e >> 56) != 0x44 && (e >> 56) != 0x45) { say("REFUSED list entry "); hex(e); return 0; }
  }
  return 1;
}

/* Is this process GTA VI, and which seed did it get? */
static int is_target(u64 proc, u8 seed[4]) {
  u64 ucred = 0, authid = 0;
  if (!proc || sdk_copyout(proc + PROC_P_UCRED, &ucred, 8) || !ucred) return 0;
  if (sdk_copyout(ucred + UCRED_AUTHID, &authid, 8) || authid != GAME_AUTHID) return 0;
  return !sdk_copyout(proc + PROC_SEED, seed, 4);
}
