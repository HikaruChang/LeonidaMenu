/* SDK start-up: kernel offsets of FW 14.42. Used by the loader and by the base pin.
 * 0.7.2, Hikaru (i@rua.moe) */
        .intel_syntax noprefix
        .text
        .global fw1442_offsets
fw1442_offsets:                         /* r14d firmware, rbx -> kernel data base */
        cmp r14d, 0x14420000
        jne 1f
        mov rax, [rbx]
        lea rcx, [rax - 0xce0000]
        mov [rip + sdk_text_base], rcx
        lea rcx, [rax + 0x28d9ea0]
        mov [rip + sdk_allproc], rcx
        lea rcx, [rax + 0xda4064]
        mov [rip + sdk_security_flags], rcx
        lea rcx, [rax + 0x315b510]
        mov [rip + sdk_rootvnode], rcx
        add rax, 0x20a8878
        jmp sdk_offsets_done
1:      cmp r14d, 0x121fffff            /* the replaced instruction */
        jmp sdk_offsets_next
