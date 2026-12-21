; The model is identity mapped with the same coherent PTEs as the launch arena.
q8_select_backend:
    %if (QWEN_BASE & 0x1fffff) || QWEN_BASE + QWEN_BYTES > 0x100000000
        %error "Direct weights require a 2 MiB aligned base and a single high address word"
    %endif
    ; One leaf table per 2 MiB and one directory per 512 MiB are reserved below user VRAM.
    mov rax,[gp10x_vr_cur]
    add rax,4095
    and rax,-4096
    add rax,4096 * (((QWEN_BYTES+0x1fffff)>>21) + ((QWEN_BASE+QWEN_BYTES+0x1fffffff)>>29))
    cmp rax,GP10X_VR_USER_BASE
    ja .cpu
    mov rdi,[gp10x_root_gr]
    mov esi,QWEN_BASE
    mov edx,QWEN_BYTES
    call gp10x_map_host
    test eax,eax
    jz .cpu
    mov rdi,[gp10x_root_gr]
    call gp10x_mmu_flush
    test eax,eax
    jz .cpu
    ; Position zero is overwritten by the greeting before any history is retained.
    call .measure
    cmp byte [q8_cpu],0
    jne .done
    mov r12,rax
    mov byte [q8_cpu],1
    call .measure
    cmp rax,r12
    jb .cpu
    mov byte [q8_cpu],0
    say .direct
.done:
    ret
.cpu:
    mov byte [q8_cpu],1
    say .selected_cpu
    ret
.measure:
    lfence
    call gp10x_tsc
    mov r13,rax
    xor edi,edi
    xor esi,esi
    mov edx,1
    call transformer_forward
    lfence
    call gp10x_tsc
    sub rax,r13
    ret
.direct: db `Direct SM61 projections selected.\r\n`,0
.selected_cpu: db `SSE2 projections selected.\r\n`,0
