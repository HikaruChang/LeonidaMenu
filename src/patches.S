/* 0.7.2 additions by Hikaru (i@rua.moe)
 *
 * Code the patched places of the loader jump to (list in build.py).
 *
 * "Game code" below is [CODE_LO, CODE_HI): on FW 14.42 it is execute-only and
 * reads as zeros. The script hook and the guards do something new only when the
 * fingerprint check has found that (code_hidden); on every other console the
 * loader behaves as before, plus the built-in languages.
 */
        .intel_syntax noprefix
        .set CODE_LO, 0x400000
        .set CODE_HI, 0x92cc000

        .text
/* ---- fingerprint check: a region that reads as zeros ---- */
        .global zero_region, region_count
zero_region:                            /* r12 = region; 0 and 1 are game code */
        cmp r12, 2
        jae 1f
        call sdk_firmware               /* up to 12.x: the game is still starting */
        cmp eax, 0x13000000
        jb 1f
        mov byte ptr [rip + code_hidden], 1
        jmp fingerprint_next
1:      mov eax, 1                      /* as before: this is not the game */
        mov [rsp + 0x30], rax
        jmp fingerprint_next
region_count:                           /* esi for "fingerprint ok (%u regions" */
        mov esi, 6
        cmp byte ptr [rip + code_hidden], 0
        je 1f
        mov esi, 4
1:      ret
        .global fingerprint_ok
fingerprint_ok:                         /* right game, nothing in it changed yet */
        sub rsp, 8
        call loader_log                 /* the replaced call */
        call language_prepare
        add rsp, 8
        ret

/* ---- the call site of the loader's script hook was not recognised ---- */
        .global site_unknown, script_hook_or_not
site_unknown:                           /* [rsp + 0x550] = its 5 bytes */
        cmp byte ptr [rip + code_hidden], 0
        je 1f
        cmp dword ptr [rsp + 0x550], 0
        jne 1f
        cmp byte ptr [rsp + 0x554], 0
        jne 1f
        lea rdi, [rip + text_hidden]
        xor eax, eax
        call loader_log
        mov qword ptr [rsp + 0x18], 0
        jmp site_unknown_done
1:      inc dword ptr [rsp + 0x28]      /* as before */
        lea rdi, [rip + text_nothing]
        jmp site_unknown_log

script_hook_or_not:                     /* image, control page and data hooks are in */
        mov rdi, [rsp + 0x48]           /* trampoline page */
        call script_hook
        test eax, eax
        je 1f
        lea rax, [rip + text_loaded]
        mov [rsp + 0x98], rax
        jmp 2f
1:      cmp byte ptr [rip + code_hidden], 0
        je 2f
        inc dword ptr [rsp + 0x28]
2:      xor r13d, r13d                  /* no hooks in game code */
        jmp script_hook_done

/* ---- language file ---- */
        .global read_language
read_language:                          /* returns to the "too large" check, or fails */
        mov [rbp - 0x80], r15d
        mov [rbp - 0x98], r14
        lea r15, [rip + language_buffer]
        mov rdi, r15
        mov esi, 0x100001
        call language_load
        test rax, rax
        js language_failed
        mov r13, rax
        jmp language_read

/* ---- helper: every 250 ms ---- */
        .global helper_round
helper_round:                           /* eax: 0 = game memory is reachable */
        push rbx
        call helper_poll                /* the replaced call */
        mov ebx, eax
        test eax, eax
        jne 1f
        call fonts_poll
        call version_poll
1:      mov eax, ebx
        pop rbx
        ret

/* ---- nothing may touch hidden game code ----
 * The loader takes zeros for free space and would overwrite real code. */
.macro GUARD name, address, length, send, what
        .global \name
\name:  cmp byte ptr [rip + code_hidden], 0
        je 1f
        mov r8, \length
        add r8, \address
        jc 2f                           /* wraps around */
        cmp r8, CODE_LO
        jbe 1f
        cmp \address, CODE_HI
        jae 1f
2:      mov rdx, \address
        lea rsi, [rip + 3f]
        jmp refuse
1:      jmp \send
3:      .asciz "\what"
.endm
.macro ORIGINAL name, resume
\name:  push rbp                        /* the replaced instructions */
        mov rbp, rsp
        push r15
        jmp \resume
.endm
        ORIGINAL write_send, write_resume
        ORIGINAL protect_send, protect_resume
        ORIGINAL direct_send, direct_resume

/* write(edi pid, rsi address, rdx data, ecx size) */
        .global write_guard, protect_guard
write_guard:
        mov ecx, ecx
        GUARD write_guard_64, rsi, rcx, write_send, "write"
/* protect(edi pid, rsi address, edx size, ecx rights) */
protect_guard:
        mov edx, edx
        GUARD protect_guard_64, rsi, rdx, protect_tries, "protect"
/* direct_write(edi pid, rsi data, rdx address, rcx size) */
        GUARD direct_guard, rdx, rcx, direct_send, "direct write"

/* A change of rights can fail and work a moment later: seen once on FW 14.42, for
 * memory ps5debug had just allocated. The loader gave up at the first failure; now
 * it asks up to TRIES times, over a new connection if the old one was lost. */
        .set TRIES, 20
protect_tries:
        cmp byte ptr [rip + code_hidden], 0
        je protect_send
        push rbx
        push r12
        push r13
        push r14
        push r15
        mov r12d, edi
        mov r13, rsi
        mov r14d, edx
        mov r15d, ecx
        xor ebx, ebx
1:      mov edi, r12d
        mov rsi, r13
        mov edx, r14d
        mov ecx, r15d
        call protect_send
        test eax, eax
        je 4f
        inc ebx
        lea rdi, [rip + text_refusal]
        lea rcx, [rip + text_answer]
        cmp byte ptr [rip + debugger_lost], 0
        je 2f
        lea rcx, [rip + text_lost]
2:      mov esi, ebx
        mov rdx, r13
        xor eax, eax
        call loader_log
        or eax, -1
        cmp ebx, TRIES
        jae 4f
        mov edi, 100000
        call qword ptr [rip + libc_usleep]
        cmp byte ptr [rip + debugger_lost], 0
        je 1b
        call debugger_connect           /* if this fails, so does the next try */
        jmp 1b
4:      pop r15
        pop r14
        pop r13
        pop r12
        pop rbx
        ret

refuse:                                 /* returns -1; logs the first 16 */
        mov eax, 1
        lock xadd dword ptr [rip + refused], eax
        cmp eax, 16
        jae 1f
        sub rsp, 8
        lea rdi, [rip + text_refused]
        xor eax, eax
        call loader_log
        add rsp, 8
1:      or eax, -1
        ret

        .section .rodata
        .global text_version, text_loaded, text_idle
text_version: .asciz "LeonidaLoader 1.9 by AlexZero, built Dec 19 2026 03:34:18, 0.7.1+fix4 additions by Hikaru (i@rua.moe), menu %s"
/* the loader fills in the version of the menu image first: "%.0s" leaves it out */
text_loaded:  .asciz "%.0sMenu 0.7.1+fix4 by Hikaru loaded (original by AlexZero). Open: %s."
text_idle:    .asciz "%.0sMenu 0.7.1+fix4 loaded, but options do nothing (another mod took the script hook). Open: %s."
text_hidden:  .asciz "script hook: the game code cannot be read here (FW 14.42), using the scripts' own function table"
text_refusal: .asciz "ps5debug: try %u to change the rights of 0x%lx failed (%s)"
text_answer:  .asciz "refused"
text_lost:    .asciz "connection lost"
text_refused: .asciz "guard: %s at 0x%lx not sent (game code)"
        .data
        .hidden code_hidden
        .global code_hidden
refused:     .long 0
code_hidden: .byte 0
