/* Runs the real trampoline natively (x86-64, Rosetta). The thread block at fs:[0]
 * is replaced by a variable (see test_loader.py), the "menu entry" and the "game
 * function" are written in assembly so that every register can be checked.
 * Usage: trampoline trampoline.bin */
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
typedef uint64_t u64;
u64 in[16] __attribute__((aligned(16))), seen[16] __attribute__((aligned(16))), xin[16] __attribute__((aligned(16))), xseen[16] __attribute__((aligned(16)));
u64 seen_rsp, seen_ret, entry_ret, entry_rsp, entry_calls, target, out_rax, saved_rsp, after_rsp, want_ret;
/* call target with known registers; the stack argument must stay reachable */
__asm__(".intel_syntax noprefix\n.globl _go\n_go:\n push rbx\n push rbp\n push r12\n push r13\n push r14\n push r15\n sub rsp,24\n"
 "mov qword ptr [rsp],0x5a5a\n mov [rip+_saved_rsp],rsp\n lea rax,[rip+Lback]\n mov [rip+_want_ret],rax\n"
 "movaps xmm0,[rip+_xin]\n movaps xmm1,[rip+_xin+16]\n movaps xmm2,[rip+_xin+32]\n movaps xmm3,[rip+_xin+48]\n movaps xmm4,[rip+_xin+64]\n movaps xmm5,[rip+_xin+80]\n movaps xmm6,[rip+_xin+96]\n movaps xmm7,[rip+_xin+112]\n"
 "mov rax,[rip+_in]\n mov rdi,[rip+_in+8]\n mov rsi,[rip+_in+16]\n mov rdx,[rip+_in+24]\n mov rcx,[rip+_in+32]\n mov r8,[rip+_in+40]\n mov r9,[rip+_in+48]\n mov r10,[rip+_in+56]\n mov r11,[rip+_in+64]\n mov rbx,[rip+_in+72]\n mov rbp,[rip+_in+80]\n mov r12,[rip+_in+88]\n mov r13,[rip+_in+96]\n mov r14,[rip+_in+104]\n mov r15,[rip+_in+112]\n"
 "call qword ptr [rip+_target]\nLback:\n mov [rip+_out_rax],rax\n mov [rip+_after_rsp],rsp\n add rsp,24\n pop r15\n pop r14\n pop r13\n pop r12\n pop rbp\n pop rbx\n ret\n"
 /* the "game function": records everything it was given */
 ".globl _orig\n_orig:\n mov [rip+_seen],rax\n mov [rip+_seen+8],rdi\n mov [rip+_seen+16],rsi\n mov [rip+_seen+24],rdx\n mov [rip+_seen+32],rcx\n mov [rip+_seen+40],r8\n mov [rip+_seen+48],r9\n mov [rip+_seen+56],r10\n mov [rip+_seen+64],r11\n mov [rip+_seen+72],rbx\n mov [rip+_seen+80],rbp\n mov [rip+_seen+88],r12\n mov [rip+_seen+96],r13\n mov [rip+_seen+104],r14\n mov [rip+_seen+112],r15\n"
 "movaps [rip+_xseen],xmm0\n movaps [rip+_xseen+16],xmm1\n movaps [rip+_xseen+32],xmm2\n movaps [rip+_xseen+48],xmm3\n movaps [rip+_xseen+64],xmm4\n movaps [rip+_xseen+80],xmm5\n movaps [rip+_xseen+96],xmm6\n movaps [rip+_xseen+112],xmm7\n"
 "mov [rip+_seen_rsp],rsp\n mov rax,[rsp]\n mov [rip+_seen_ret],rax\n mov rax,[rsp+8]\n ret\n"
 /* the "menu entry": trashes everything a C function may trash */
 ".globl _menu\n_menu:\n mov rax,[rsp]\n mov [rip+_entry_ret],rax\n mov [rip+_entry_rsp],rsp\n lock inc qword ptr [rip+_entry_calls]\n mov rax,-1\n mov rdi,rax\n mov rsi,rax\n mov rdx,rax\n mov rcx,rax\n mov r8,rax\n mov r9,rax\n mov r10,rax\n mov r11,rax\n pcmpeqd xmm0,xmm0\n movaps xmm1,xmm0\n movaps xmm2,xmm0\n movaps xmm3,xmm0\n movaps xmm4,xmm0\n movaps xmm5,xmm0\n movaps xmm6,xmm0\n movaps xmm7,xmm0\n ret\n.att_syntax\n");
extern void go(void), orig(void), menu(void);
static int bad; static uint8_t *page;
#define CHECK(c, what) do { if (!(c)) { bad++; printf("BAD mode %d: %s\n", mode, what); } } while (0)
static u64 thread_block[128];
static void nothing(void) {}
static void *many(void *tick) { for (int i = 0; i < 20000; i++) ((void (*)(void))tick)(); return 0; }
int main(int c, char **v) {
  FILE *f = c == 2 ? fopen(v[1], "rb") : 0; if (!f) return 2;
  page = mmap(0, 0x4000, 7, MAP_PRIVATE | MAP_ANON, -1, 0); if (page == MAP_FAILED || !fread(page, 1, 0x4000, f)) return 3;
  u64 *entry = (u64 *)(page + 0x40), *original = (u64 *)(page + 0x48), *fs = (u64 *)(page + 0x3000), *block = thread_block + 64;
  *entry = (u64)menu; *original = (u64)orig; target = (u64)page + 0x60; int mode;
  for (int i = 0; i < 16; i++) in[i] = 0x1111111111111111ull * (i + 1) ^ 0x77, xin[i] = 0x0123456789abcdefull * (i + 3);
  for (mode = 0; mode < 3; mode++) {      /* 0: no thread block, 1: no script, 2: script running */
    *fs = mode ? (u64)block : 0; block[-48] = mode == 2 ? 0xabcd00 : 0;
    memset(seen, 0, sizeof seen); memset(xseen, 0, sizeof xseen); u64 calls = entry_calls;
    go();
    CHECK(!memcmp(in, seen, 15 * 8), "registers changed");
    CHECK(!memcmp(xin, xseen, 128), "xmm registers changed");
    CHECK(seen_rsp == saved_rsp - 8 && seen_ret == want_ret, "stack or return address");
    CHECK(out_rax == 0x5a5a && after_rsp == saved_rsp, "stack argument or return");
    CHECK(entry_calls == calls + (mode == 2), "menu calls");
    if (mode == 2) CHECK(entry_ret == (u64)page + 7 && (entry_rsp & 15) == 8, "return address the menu looks for, or stack alignment");
  }
  *original = (u64)nothing; u64 calls = entry_calls; pthread_t t[4];
  for (int i = 0; i < 4; i++) pthread_create(t + i, 0, many, (void *)target);
  for (int i = 0; i < 4; i++) pthread_join(t[i], 0);
  CHECK(entry_calls == calls + 80000, "several threads: lost calls");
  puts(bad ? "FAILED" : "PASS"); return bad != 0;
}
