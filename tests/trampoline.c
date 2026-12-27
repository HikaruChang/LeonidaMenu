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
u64 seen_rsp, seen_ret, seen_calls, entry_ret, entry_rsp, entry_calls, target, saved_rsp, after_rsp;
u64 kept[6], out[2], give[2] = {0x5a5a, 0xa5a5}, xout[4] __attribute__((aligned(16))), xgive[4] __attribute__((aligned(16))) = {1, 2, 3, 4};
uint8_t object[0x200] __attribute__((aligned(16))), *flag = object + 0xe2;
u64 wheel, script_object, find_calls, data_calls, data_arg, find_rsp, data_rsp, menu_flag, menu_near, menu_sets, menu_key;
uint32_t key[3];   /* the switch of the option "Master key" is the one in the middle */
/* call target with known registers; afterwards look at the return values and the registers a function must keep */
__asm__(".intel_syntax noprefix\n.globl _go\n_go:\n push rbx\n push rbp\n push r12\n push r13\n push r14\n push r15\n sub rsp,24\n"
 "mov [rip+_saved_rsp],rsp\n"
 "movaps xmm0,[rip+_xin]\n movaps xmm1,[rip+_xin+16]\n movaps xmm2,[rip+_xin+32]\n movaps xmm3,[rip+_xin+48]\n movaps xmm4,[rip+_xin+64]\n movaps xmm5,[rip+_xin+80]\n movaps xmm6,[rip+_xin+96]\n movaps xmm7,[rip+_xin+112]\n"
 "mov rax,[rip+_in]\n mov rdi,[rip+_in+8]\n mov rsi,[rip+_in+16]\n mov rdx,[rip+_in+24]\n mov rcx,[rip+_in+32]\n mov r8,[rip+_in+40]\n mov r9,[rip+_in+48]\n mov r10,[rip+_in+56]\n mov r11,[rip+_in+64]\n mov rbx,[rip+_in+72]\n mov rbp,[rip+_in+80]\n mov r12,[rip+_in+88]\n mov r13,[rip+_in+96]\n mov r14,[rip+_in+104]\n mov r15,[rip+_in+112]\n"
 "call qword ptr [rip+_target]\nmov [rip+_out],rax\n mov [rip+_out+8],rdx\n movaps [rip+_xout],xmm0\n movaps [rip+_xout+16],xmm1\n mov [rip+_after_rsp],rsp\n mov [rip+_kept],rbx\n mov [rip+_kept+8],rbp\n mov [rip+_kept+16],r12\n mov [rip+_kept+24],r13\n mov [rip+_kept+32],r14\n mov [rip+_kept+40],r15\n add rsp,24\n pop r15\n pop r14\n pop r13\n pop r12\n pop rbp\n pop rbx\n ret\n"
 /* the "game function": records everything it was given and how often the menu has run */
 ".globl _orig\n_orig:\n mov [rip+_seen],rax\n mov [rip+_seen+8],rdi\n mov [rip+_seen+16],rsi\n mov [rip+_seen+24],rdx\n mov [rip+_seen+32],rcx\n mov [rip+_seen+40],r8\n mov [rip+_seen+48],r9\n mov [rip+_seen+56],r10\n mov [rip+_seen+64],r11\n mov [rip+_seen+72],rbx\n mov [rip+_seen+80],rbp\n mov [rip+_seen+88],r12\n mov [rip+_seen+96],r13\n mov [rip+_seen+104],r14\n mov [rip+_seen+112],r15\n"
 "movaps [rip+_xseen],xmm0\n movaps [rip+_xseen+16],xmm1\n movaps [rip+_xseen+32],xmm2\n movaps [rip+_xseen+48],xmm3\n movaps [rip+_xseen+64],xmm4\n movaps [rip+_xseen+80],xmm5\n movaps [rip+_xseen+96],xmm6\n movaps [rip+_xseen+112],xmm7\n"
 "mov [rip+_seen_rsp],rsp\n mov rax,[rsp]\n mov [rip+_seen_ret],rax\n mov rax,[rip+_entry_calls]\n mov [rip+_seen_calls],rax\n mov rax,[rip+_give]\n mov rdx,[rip+_give+8]\n movaps xmm0,[rip+_xgive]\n movaps xmm1,[rip+_xgive+16]\n ret\n"
 /* the "menu entry": trashes everything a C function may trash */
 ".globl _menu\n_menu:\n mov rax,[rsp]\n mov [rip+_entry_ret],rax\n mov [rip+_entry_rsp],rsp\n lock inc qword ptr [rip+_entry_calls]\n"
 "mov rax,[rip+_flag]\n movzx ecx,byte ptr [rax]\n mov [rip+_menu_flag],rcx\n movzx ecx,byte ptr [rax+4]\n mov [rip+_menu_near],rcx\n mov ecx,[rip+_key+4]\n mov [rip+_menu_key],rcx\n mov rcx,[rip+_menu_sets]\n test ecx,ecx\n js 1f\n mov byte ptr [rax],cl\n1: mov rax,-1\n mov rdi,rax\n mov rsi,rax\n mov rdx,rax\n mov rcx,rax\n mov r8,rax\n mov r9,rax\n mov r10,rax\n mov r11,rax\n pcmpeqd xmm0,xmm0\n movaps xmm1,xmm0\n movaps xmm2,xmm0\n movaps xmm3,xmm0\n movaps xmm4,xmm0\n movaps xmm5,xmm0\n movaps xmm6,xmm0\n movaps xmm7,xmm0\n ret\n"
 /* the menu's search for the wheel and the game function that turns the result into its script object: they trash everything too */
#define TRASH " mov rdi,-1\n mov rsi,rdi\n mov rdx,rdi\n mov rcx,rdi\n mov r8,rdi\n mov r9,rdi\n mov r10,rdi\n mov r11,rdi\n pcmpeqd xmm0,xmm0\n movaps xmm1,xmm0\n movaps xmm2,xmm0\n movaps xmm3,xmm0\n movaps xmm4,xmm0\n movaps xmm5,xmm0\n movaps xmm6,xmm0\n movaps xmm7,xmm0\n ret\n"
 ".globl _find\n_find:\n lock inc qword ptr [rip+_find_calls]\n mov [rip+_find_rsp],rsp\n mov rax,[rip+_wheel]\n" TRASH
 ".globl _data\n_data:\n lock inc qword ptr [rip+_data_calls]\n mov [rip+_data_rsp],rsp\n mov [rip+_data_arg],rdi\n mov rax,[rip+_script_object]\n" TRASH ".att_syntax\n");
extern void go(void), orig(void), menu(void), find(void), data(void);
static int bad; static uint8_t *page;
#define CHECK(c, what) do { if (!(c)) { bad++; printf("BAD mode %d: %s\n", mode, what); } } while (0)
static u64 thread_block[128], context[4], script[0xa0];
static u64 orig_calls, inside, together, bare;
static void counted(void) { __atomic_add_fetch(&orig_calls, 1, __ATOMIC_SEQ_CST); }
/* the menu with several threads: is it alone, and is the bar kept off all the time? */
static void busy_menu(void) {
  if (__atomic_add_fetch(&inside, 1, __ATOMIC_SEQ_CST) != 1) __atomic_add_fetch(&together, 1, __ATOMIC_SEQ_CST);
  __atomic_add_fetch(&entry_calls, 1, __ATOMIC_SEQ_CST);
  for (int i = 0; i < 50; i++) if (!*(volatile uint8_t *)flag) __atomic_add_fetch(&bare, 1, __ATOMIC_SEQ_CST);
  __atomic_sub_fetch(&inside, 1, __ATOMIC_SEQ_CST);
}
static void *many(void *tick) { for (int i = 0; i < 20000; i++) ((void (*)(void))tick)(); return 0; }
int main(int c, char **v) {
  FILE *f = c == 2 ? fopen(v[1], "rb") : 0; if (!f) return 2;
  page = mmap(0, 0x8000, 7, MAP_PRIVATE | MAP_ANON, -1, 0); if (page == MAP_FAILED || !fread(page, 1, 0x4000, f)) return 3;
  u64 *entry = (u64 *)(page + 0x40), *original = (u64 *)(page + 0x48), *fs = (u64 *)(page + 0x3000), *block = thread_block + 64;
  *entry = (u64)menu; *original = (u64)orig; ((u64 *)(page + 0x50))[0] = (u64)find; ((u64 *)(page + 0x50))[1] = (u64)data; ((u64 *)(page + 0x50))[2] = (u64)(key + 1); menu_sets = -1; target = (u64)page + 0x70; int mode;
  for (int i = 0; i < 16; i++) in[i] = 0x1111111111111111ull * (i + 1) ^ 0x77, xin[i] = 0x0123456789abcdefull * (i + 3);
  /* 0: no thread block, 1: no context, 2: another context, 3: nothing runs in it, 4: a newer script, 5: no handler, 6: all there */
  for (mode = 0; mode < 7; mode++) {
    *fs = mode ? (u64)block : 0; block[-48] = mode > 1 ? (u64)context : 0;
    context[0] = mode == 2 ? 0xa70ccf0 : 0xa70cf90; context[1] = mode == 3 ? 0 : (u64)script;
    script[0] = mode == 4 ? 0xa70cbf0 : 0xa70cb70; script[0x380 / 8] = mode == 5 ? 0 : 0x11864d9000;
    memset(seen, 0, sizeof seen); memset(xseen, 0, sizeof xseen); u64 calls = entry_calls;
    key[0] = 7; key[1] = 1; key[2] = 9; menu_key = 5;
    go();
    CHECK(!memcmp(in, seen, 15 * 8), "registers changed");
    CHECK(!memcmp(xin, xseen, 128), "xmm registers changed");
    CHECK(seen_rsp == saved_rsp - 8 && seen_ret - (u64)go < 0x400, "the game function must see its caller's stack and return to it");
    CHECK(seen_calls == entry_calls, "the menu must come before the game function");
    CHECK(!memcmp(out, give, sizeof give) && !memcmp(xout, xgive, sizeof xgive), "return values of the game function");
    CHECK(after_rsp == saved_rsp && !memcmp(kept, in + 9, sizeof kept), "stack or kept registers");
    CHECK(entry_calls == calls + (mode == 6), "menu calls");
    CHECK(menu_key == (mode == 6 ? 0 : 5), "the menu must find the option Master key off");
    CHECK(key[0] == 7 && key[1] == (mode != 6) && key[2] == 9, "Master key: only its switch, only before a call of the menu");
    if (mode == 6) CHECK(entry_ret == (u64)page + 7 && (entry_rsp & 15) == 8, "return address the menu looks for, or stack alignment");
  }
  /* the radio wheel. shown: the flag before, sets: what the "game" writes while the menu runs (-1: nothing) */
  static const struct { int found, shown, sets, menu_sees, after; u64 result; const char *what; } wheels[] = {
    {0, 0, -1, 0, 0, 0, "no wheel: nothing may be written"},
    {1, 0, -1, 2, 0, 0, "the menu must see the bar as taken, and the flag must be 0 again afterwards"},
    {1, 1, -1, 1, 1, 0, "the game's own bar must stay"},
    {1, 0, 1, 2, 1, 0, "a bar the game turned on meanwhile must stay on"},
    {1, 0, 0, 2, 0, 0, "a bar the game turned off meanwhile must stay off"},
    {1, 0, -1, 0, 0, 1, "no script object"}, {1, 0, -1, 0, 0, 0x8000, "address too low"}, {1, 0, -1, 0, 0, 0x800000000000, "address too high"}, {1, 0, -1, 0, 0, 2, "address not aligned"},
  };
  for (unsigned k = 0; k < sizeof wheels / sizeof *wheels; k++) {
    mode = 10 + k; uint8_t before[sizeof object], *w = object;
    for (unsigned i = 0; i < sizeof object; i++) object[i] = 0x31 + i;
    *flag = wheels[k].shown; flag[4] = 0; menu_sets = wheels[k].sets; wheel = wheels[k].found ? 0x1234567890 : 0;
    script_object = wheels[k].result == 0 ? (u64)w : wheels[k].result == 1 ? 0 : wheels[k].result == 2 ? (u64)w + 4 : wheels[k].result;
    memcpy(before, object, sizeof object); before[0xe2] = wheels[k].after;
    memset(seen, 0, sizeof seen); memset(xseen, 0, sizeof xseen); u64 calls = entry_calls, finds = find_calls, datas = data_calls;
    go();
    CHECK(menu_flag == (u64)wheels[k].menu_sees && !menu_near && !memcmp(object, before, sizeof object), wheels[k].what);
    CHECK(entry_calls == calls + 1 && find_calls == finds + 1 && data_calls == datas + wheels[k].found, "wheel: calls");
    CHECK(!wheels[k].found || (data_arg == wheel - 8 && (data_rsp & 15) == 8), "wheel: argument or stack alignment of the game function");
    CHECK((find_rsp & 15) == 8, "wheel: stack alignment of the search");
    CHECK(!memcmp(in, seen, 15 * 8) && !memcmp(xin, xseen, 128) && after_rsp == saved_rsp, "wheel: registers changed");
    CHECK(entry_ret == (u64)page + 7 && (entry_rsp & 15) == 8, "wheel: return address the menu looks for, or stack alignment");
  }
  mode = 30; *entry = (u64)busy_menu; *original = (u64)counted; entry_calls = 0; *flag = 0; wheel = 0x1234567890; script_object = (u64)object; pthread_t t[4];
  for (int i = 0; i < 4; i++) pthread_create(t + i, 0, many, (void *)target);
  for (int i = 0; i < 4; i++) pthread_join(t[i], 0);
  CHECK(orig_calls == 80000, "several threads: every call must reach the game function");
  CHECK(!together && entry_calls > 0, "several threads: only one at a time in the menu");
  CHECK(!bare && !*flag, "several threads: the bar must be kept off for the whole call, and only for that");
  u64 calls = entry_calls; ((void (*)(void))target)(); CHECK(entry_calls == calls + 1, "the menu must be free again afterwards");
  puts(bad ? "FAILED" : "PASS"); return bad != 0;
}
