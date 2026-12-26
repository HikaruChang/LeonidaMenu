/* Copied into the loader's trampoline page in the game (FW 14.42 way).
 * 0.7.2, Hikaru (i@rua.moe)
 *
 * thunk  Same bytes as the loader's own trampoline: the menu recognises its
 *        script call by the return address (page + 7) and the entry pointer at
 *        page + 0x40.
 * tick   Stands in for a virtual function of the script thread classes. On a
 *        thread that is running a script (thread block at fs:[0], current script
 *        thread at -0x180) it calls the menu's script entry first; then it always
 *        continues in the original function with all argument registers intact.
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
        .org trampoline + 0x60
tick:   push qword ptr [rip + original]
        push rax
        mov rax, qword ptr fs:[0]
        test rax, rax
        jz 1f
        cmp qword ptr [rax - 0x180], 0
        je 1f
        push rbp
        mov rbp, rsp
        push rdi
        push rsi
        push rdx
        push rcx
        push r8
        push r9
        push r10
        push r11
        sub rsp, 0x80
        movaps [rsp], xmm0
        movaps [rsp + 0x10], xmm1
        movaps [rsp + 0x20], xmm2
        movaps [rsp + 0x30], xmm3
        movaps [rsp + 0x40], xmm4
        movaps [rsp + 0x50], xmm5
        movaps [rsp + 0x60], xmm6
        movaps [rsp + 0x70], xmm7
        call thunk
        movaps xmm0, [rsp]
        movaps xmm1, [rsp + 0x10]
        movaps xmm2, [rsp + 0x20]
        movaps xmm3, [rsp + 0x30]
        movaps xmm4, [rsp + 0x40]
        movaps xmm5, [rsp + 0x50]
        movaps xmm6, [rsp + 0x60]
        movaps xmm7, [rsp + 0x70]
        add rsp, 0x80
        pop r11
        pop r10
        pop r9
        pop r8
        pop rcx
        pop rdx
        pop rsi
        pop rdi
        pop rbp
1:      pop rax
        ret                             /* into the original function */
trampoline_end:
