/* Entry of the base pin payload and its raw system call. */
        .intel_syntax noprefix
        .section .text.start, "ax"
        .global _start
_start: mov rbx, rdi                    /* payload arguments */
        mov rax, [rdi]
        add rax, 10
        mov [rip + raw_syscall], rax
        and rsp, -16
        mov rdi, rbx
        call runtime_prepare
        test eax, eax
        jne 1f
        call diag_main
1:      mov esi, eax
        mov edi, 1
        call sc
        ud2
        .text
        .global sc
sc:     mov rax, rdi                    /* sc(number, up to six arguments) */
        mov rdi, rsi
        mov rsi, rdx
        mov rdx, rcx
        mov r10, r8
        mov r8, r9
        mov r9, [rsp + 8]
        call [rip + raw_syscall]
        jnc 1f
        neg rax
1:      ret
        .data
raw_syscall: .quad 0
