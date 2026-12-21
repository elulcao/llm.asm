%if QWEN_BYTES % 8
    %error "A whole number of model qwords is required"
%endif

; A second model is reserved only for an active domain outside the original model range.
q8_prepare_numa:
    cmp dword [smp_cores],2
    jb .done
    mov ecx,[smp_ranges]
    lea rdx,[smp_srat]
.range:
    test ecx,ecx
    jz .done
    mov rax,[rdx+8]
    cmp rax,QWEN_BASE
    ja .next
    add rax,[rdx+16]
    jc .next
    mov esi,QWEN_BASE+QWEN_BYTES
    cmp rax,rsi
    jae .found
.next:
    add rdx,32
    dec ecx
    jmp .range
.found:
    mov eax,[rdx]
    mov [q8_home],eax
    lea rdi,[.affinity]
    lea rsi,[q8_worker_offset]
    call smp_run_each
    test eax,eax
    jnz .done
    mov ecx,[smp_cores]
    lea rdx,[q8_worker_offset]
    xor r8d,r8d
.scan:
    dec ecx
    mov rax,[rdx+rcx*8]
    test rax,rax
    js .done
    cmp eax,[q8_home]
    jne .remote
    or r8d,1
    jmp .more
.remote:
    mov [q8_remote],eax
    or r8d,2
.more:
    test ecx,ecx
    jnz .scan
    cmp r8d,3
    jne .done
    mov eax,[q8_remote]
    mov esi,QWEN_BYTES
    call high_alloc_domain
    test rax,rax
    jz .done
    mov ecx,QWEN_BYTES
    add [qwen_ram_model],rcx
    add [qwen_high_bytes],rcx
    mov rdi,rax
    mov esi,QWEN_BASE
    mov ecx,QWEN_BYTES/8
    rep movsq
    mov rdi,rax
    mov esi,QWEN_BASE
    mov ecx,QWEN_BYTES/8
    repe cmpsq
    jne .done
    sub rax,QWEN_BASE
    lea rdx,[q8_worker_offset]
    mov ecx,[smp_cores]
.offset:
    dec ecx
    xor esi,esi
    mov edi,[q8_remote]
    cmp [rdx+rcx*8],edi
    cmove rsi,rax
    mov [rdx+rcx*8],rsi
    test ecx,ecx
    jnz .offset
    mov byte [q8_numa_ready],1
.done:
    ret
.affinity:
    push rcx
    call smp_current_domain
    pop rcx
    jnc .store
    mov rax,-1
.store:
    mov [rdi+rcx*8],rax
    ret

section .bss
q8_home: resd 1
q8_remote: resd 1
q8_numa_ready: resb 1
section .text
