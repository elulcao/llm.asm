; Multi-core CPU projection rows shared by the Qwen path and tests/smp_bios.asm.
%ifndef Q8_CPU_CHUNK
%define Q8_CPU_CHUNK 16
%define Q8_SCRATCH (3072*4)
%define QWEN_DEQUANT dequant_row_q8_0
%endif
; Each attention head is assigned private score and output slices by gqa_attn_range.
tp_gqa_attn:
    cmp dword [smp_cores],2
    jb .solo
    push rdx
    push rsi
    push rdi
    lea rdi,[.heads]
    mov rsi,rsp
    mov rdx,rcx
    mov ecx,1
    call smp_run
    add rsp,24
    test eax,eax
    jnz .fault
    ret
.heads:
    mov r8,rdx
    mov rcx,rsi
    mov rdx,[rdi+16]
    mov rsi,[rdi+8]
    mov rdi,[rdi]
    jmp gqa_attn_range
.solo:
    mov r8,rcx
    xor ecx,ecx
    jmp gqa_attn_range
.fault:
    ; Partial attention results cannot be consumed while other workers own the score buffers.
    say .error
    jmp halt
.error: db `Attention worker fault.\r\n`,0

; Job ABI of smp_run: RDI = q8_mp, RSI = first row, RDX = end row, RCX = core index. Each row is computed whole on one core in that core's scratch; APs never print.
q8_cpu_job:
    push rbx
    push rbp
    push r12
    push r13
    push r14
    push r15
    mov r12,rdi
    mov r13,rsi
    mov r14,rdx
    imul ecx,ecx,Q8_SCRATCH
    lea rbx,[q8_ref_cores]
    add rbx,rcx
.row:
    cmp r13,r14
    jae .out
    mov rdi,r13
    imul rdi,[r12+8]
    add rdi,[r12]
    mov rsi,rbx
    mov rdx,[r12+16]
    call QWEN_DEQUANT
    mov rdi,rbx
    mov rsi,[r12+24]
    mov rdx,[r12+16]
    call dot_f32_avx2
    movd eax,xmm0
    and eax,0x7fffffff
    cmp eax,0x7f800000
    jb .store
    mov dword [r12+40],1
.store:
    mov rax,[r12+32]
    movss [rax+r13*4],xmm0
    inc r13
    jmp .row
.out:
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbp
    pop rbx
    ret
section .bss
q8_mp: resq 6
q8_ref_cores: resb Q8_SCRATCH*BIOS_MAX_CPUS
section .text
