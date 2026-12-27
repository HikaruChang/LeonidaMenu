/* Copied into the loader's trampoline page in the game (FW 14.42 way).
 * 0.7.2, Hikaru (i@rua.moe)
 *
 * thunk  Same bytes as the loader's own trampoline: the menu recognises its
 *        script call by the return address (page + 7) and the entry pointer at
 *        page + 0x40.
 * tick   Stands in for the game function that runs a script for one frame. The
 *        game has two kinds of scripts. The menu needs one of the older kind:
 *        what it spawns and marks on the map belongs to the script it runs in,
 *        and the game looks for that script's handler without a check. So the
 *        menu is called only if the thread (thread block at fs:[0]) has a
 *        current context at -0x180, of the right class, whose script at +8 is
 *        of the older kind and has a handler. Then tick jumps to the game
 *        function with every argument register and the stack as they were, so
 *        the game function returns straight to its caller.
 *
 * The menu draws its own progress bar into the game's radio wheel and tells the
 * game that the fields have changed; the game then freezes or crashes. The menu
 * leaves the bar alone while the game shows its own, so for the time of the call
 * the object of the wheel says that it does. Scripts run on several threads: one
 * at a time gets into the menu, the others go on without it, which is also what
 * the menu does with a second call.
 *
 * The menu's option "Master key (unlock doors)" crashes the game: it asks a game
 * function about the objects around the player, and that function reads address
 * 0x22 for one of them. The options are set on another thread, before the scripts
 * of the frame run. So the option is switched off again before every call.
 */
        .intel_syntax noprefix
        .section .rodata.trampoline, "a"
        .hidden trampoline, trampoline_end
        .global trampoline, trampoline_end
        .balign 16
trampoline:
thunk:  push rax
        call qword ptr [rip + entry]
        pop rax
        ret
        .org trampoline + 0x40
entry:  .quad 0                         /* filled in by script_hook.c */
original: .quad 0
find:   .quad 0                         /* menu: the radio wheel on the game's display, 0 = none */
data:   .quad 0                         /* game: the script object of a display element */
key:    .quad 0                         /* menu: the switch of the option "Master key" */
        .equ BAR, 0xe2                  /* in that object: the bar is shown, 0 or 1 */
        .equ OURS, 2
        .equ CONTEXT, 0xa70cf90         /* game 01.003.001: class (function table) of the context, */
        .equ SCRIPT, 0xa70cb70          /* class of the older scripts */
        .equ HANDLER, 0x380             /* and where they keep their handler */
        .org trampoline + 0x70
tick:   push rax
        mov rax, qword ptr fs:[0]
        test rax, rax
        jz 1f
        mov rax, qword ptr [rax - 0x180]
        test rax, rax
        jz 1f
        cmp qword ptr [rax], CONTEXT
        jne 1f
        mov rax, qword ptr [rax + 8]
        test rax, rax
        jz 1f
        cmp qword ptr [rax], SCRIPT
        jne 1f
        cmp qword ptr [rax + HANDLER], 0
        je 1f
        push rdi
        push rsi
        push rdx
        push rcx
        push r8
        push r9
        push r10
        push r11
        sub rsp, 0x90                   /* aligned: 8 + 9 * 8 + 0x90 below the caller */
        movaps [rsp], xmm0
        movaps [rsp + 0x10], xmm1
        movaps [rsp + 0x20], xmm2
        movaps [rsp + 0x30], xmm3
        movaps [rsp + 0x40], xmm4
        movaps [rsp + 0x50], xmm5
        movaps [rsp + 0x60], xmm6
        movaps [rsp + 0x70], xmm7
        mov eax, 1
        xchg dword ptr [rip + busy], eax
        test eax, eax
        jnz 4f
        call qword ptr [rip + find]
        test rax, rax
        jz 2f
        lea rdi, [rax - 8]
        call qword ptr [rip + data]
        lea rdx, [rax - 0x10000]        /* the menu's own check of this address */
        movabs rcx, 0x7fffffff0000
        cmp rdx, rcx
        jae 2f
        test al, 7
        jnz 2f
        lea rcx, [rax + BAR]
        xor eax, eax
        mov edx, OURS
        lock cmpxchg byte ptr [rcx], dl
        je 3f
2:      xor ecx, ecx                    /* no wheel, or the game shows its bar */
3:      mov [rsp + 0x80], rcx
        inc dword ptr [rip + runs]
        mov rax, qword ptr [rip + key]
        mov dword ptr [rax], 0
        call thunk
        mov rcx, [rsp + 0x80]
        test rcx, rcx
        jz 5f
        mov eax, OURS                   /* put back, unless the game has set it meanwhile */
        xor edx, edx
        lock cmpxchg byte ptr [rcx], dl
5:      mov dword ptr [rip + busy], 0
4:
        movaps xmm0, [rsp]
        movaps xmm1, [rsp + 0x10]
        movaps xmm2, [rsp + 0x20]
        movaps xmm3, [rsp + 0x30]
        movaps xmm4, [rsp + 0x40]
        movaps xmm5, [rsp + 0x50]
        movaps xmm6, [rsp + 0x60]
        movaps xmm7, [rsp + 0x70]
        add rsp, 0x90
        pop r11
        pop r10
        pop r9
        pop r8
        pop rcx
        pop rdx
        pop rsi
        pop rdi
1:      pop rax
        jmp qword ptr [rip + original]
        .balign 64, 0                   /* written while the game runs: not in a line with code */
busy:   .long 0
runs:   .long 0                         /* only to look at: calls of the menu so far */
trampoline_end:
