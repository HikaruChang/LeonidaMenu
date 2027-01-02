/* Code that patched places of each program jump to (list in build.py). */
        .intel_syntax noprefix
        .text

/* ---- instead of opening language.json ----
 * In: rbx, r12, r13 belong to the function. Out: r14 = buffer, [rbp - 0x70] = bytes,
 * [rbp - 0xc0] = rbx, or r15d = -errno and nothing allocated. */
        .global read_language
        .set SIZE, 0x200001             /* one more than allowed: "over 2097152 bytes" */
read_language:
        mov [rbp - 0xc0], rbx
        mov r15d, -12                   /* ENOMEM */
        mov edi, SIZE
        call qword ptr [rip + libc_malloc]
        test rax, rax
        je language_failed
        mov r14, rax
        mov rdi, rax
        mov esi, SIZE
        call language_load
        mov [rbp - 0x70], rax
        test rax, rax
        jns language_read
        mov r15, rax
        mov rdi, r14
        call qword ptr [rip + libc_free]
        jmp language_failed

/* ---- instead of the helper's round, every 250 ms ---- */
        .global helper_round
helper_round:                           /* eax: 0 = game memory is reachable */
        push rbx
        call helper_poll                /* the replaced call */
        mov ebx, eax
        test eax, eax
        jne 1f
        call fonts_poll
1:      mov eax, ebx
        pop rbx
        ret

/* ---- instead of the log line "game image at": the game is found, nothing in it changed ---- */
        .global game_found
game_found:
        sub rsp, 8
        call loader_log                 /* the replaced call */
        call language_prepare
        add rsp, 8
        ret
