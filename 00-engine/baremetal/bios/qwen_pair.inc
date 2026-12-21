section .bss
reserve_align 8
q8_pair_stride: resq 1
q8_serial_ticks: resq 1
q8_pair_ticks: resq 1
q8_pair_enabled: resb 1
section .text

; The second activation is prepared before the first is dispatched through the CPU pool.
q8_pair_matmul:
    push rdi
    push rsi
    push rcx
    push r8
    push rax
    mov [q8_pair_stride],r9
    lea rdi,[rsi+rdx]
    mov rsi,rcx
    lea r9,[q8_pair_xw]
    lea r10,[q8_pair_xs]
    call quantize_x_q8_slot
    cmp byte [q8_packed],2
    jne .dispatch
    lea rax,[q8_pair_xw]
    mov rdi,[rsp+16]
    call q4_pack_slot
.dispatch:
    pop rcx
    pop rdx
    pop r8
    pop rsi
    pop rdi
    sub rsp,8
    call tp_matmul_q8_0
    add rsp,8
    mov qword [q8_pair_stride],0
    ret

; Four rows of the widest Q4 matrix fit in 22 KiB and are reused by the second token.
q8_pair_job:
    push rbx
    push r12
    push r13
    push r14
    push r15
    mov rbx,rdi
    mov r12,rcx
    mov r13,rdx
    mov r14,r8
    mov r15,r9
.tile:
    xor r10d,r10d
    mov rdx,r13
    call .rows
    mov r10,q8_pair_xw-q8_xw
    mov rdx,r13
    add rdx,[q8_pair_stride]
    call .rows
    add r14,4
    cmp r14,r15
    jb .tile
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    ret
.rows:
    mov rdi,rbx
    mov rcx,r12
    mov r8,r14
    lea r9,[r14+4]
    cmp r9,r15
    cmova r9,r15
    cmp byte [q8_packed],2
    je matmul_q4_0_range_ssse3_slot
    jmp matmul_q4_0_range_slot

; Before chat, unused KV blocks are borrowed for an independent cache and reference logits.
q8_check_pair:
    mov byte [q8_pair_enabled],0
    mov qword [q8_pair_ticks],0
    cmp byte [q8_cpu],0
    je .skip
    cmp byte [q8_packed],0
    je .skip
    cmp qword [g_ctx+CTX_BB_X],0
    je .skip
    cmp qword [g_ctx+CTX_KV_NBLK],3
    jb .skip
    mov rax,[g_ctx+CTX_VOCAB_SIZE]
    shl rax,2
    cmp rax,[g_ctx+CTX_KV_BLOCK_BYTES]
    ja .skip
    push rbx
    push r12
    push r13
    mov rbx,[g_ctx+CTX_KV_TABLE]
    mov r12,[rbx]
    lfence
    call gp10x_tsc
    mov r13,rax
    mov edi,[.tokens]
    xor esi,esi
    xor edx,edx
    call transformer_forward
    mov edi,[.tokens+4]
    mov esi,1
    mov edx,1
    call transformer_forward
    lfence
    call gp10x_tsc
    sub rax,r13
    mov [q8_serial_ticks],rax
    mov rsi,[g_ctx+CTX_BUF_LOGITS]
    mov rdi,[rbx+16]
    mov rcx,[g_ctx+CTX_VOCAB_SIZE]
    rep movsd
    mov rdi,[g_ctx+CTX_BUF_LOGITS]
    mov rcx,[g_ctx+CTX_VOCAB_SIZE]
    mov eax,0x7fc00000
    rep stosd
    mov rax,[rbx+8]
    mov [rbx],rax
    lfence
    call gp10x_tsc
    mov r13,rax
    lea rdi,[.tokens]
    xor esi,esi
    mov edx,2
    mov ecx,1
    call transformer_forward_batch
    lfence
    call gp10x_tsc
    sub rax,r13
    mov [rbx],r12
    mov rsi,[g_ctx+CTX_BUF_LOGITS]
    mov rdi,[rbx+16]
    mov rcx,[g_ctx+CTX_VOCAB_SIZE]
    repe cmpsd
    jne .done
    mov rsi,r12
    mov rdi,[rbx+8]
    ; Both blocks are zeroed by the allocator and only positions zero and one are used.
    mov rcx,[g_ctx+CTX_KV_BLOCK_BYTES]
    shr rcx,3
    repe cmpsq
    jne .done
    mov [q8_pair_ticks],rax
    cmp rax,[q8_serial_ticks]
    setb byte [q8_pair_enabled]
.done:
    pop r13
    pop r12
    pop rbx
.skip:
    ret
.tokens: dd 12,234
