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

; The half-open range [RSI, RDX) is assigned to the worker indexed by RCX.
%ifdef QWEN_TUNED
; Each worker owns [floor(i*N/P), floor((i+1)*N/P)) even when N is not divisible by P.
q8_static_job:
    mov r10d,[rdi+8]
    mov r11d,[smp_cores]
    mov eax,r10d
    imul eax,ecx
    xor edx,edx
    div r11d
    mov esi,eax
    mov eax,r10d
    lea edx,[rcx+1]
    imul eax,edx
    xor edx,edx
    div r11d
    mov edx,eax
q8_packed_job:
    ; The quantized activation vector is shared read-only across disjoint row ranges.
    mov r9,rdx
    mov r8,rsi
    xor eax,eax
    cmp byte [q8_numa],0
    je .base
    lea rax,[q8_worker_offset]
    mov rax,[rax+rcx*8]
.base:
    mov rcx,[rdi+16]
    mov rdx,[rdi+32]
    mov rsi,[rdi+24]
    mov rdi,[rdi]
    add rdi,rax
%ifdef BIOS_Q4_PAIR
    cmp qword [q8_pair_stride],0
    jne q8_pair_job
%endif
    cmp byte [q8_packed],2
    je matmul_q4_0_range_ssse3
    jmp matmul_q4_0_range
%endif
%ifdef BIOS_Q4_PAIR
%include "bios/qwen_pair.inc"
%endif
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
%ifdef QWEN_TUNED
q8_worker_offset: resq BIOS_MAX_CPUS
q8_numa: resb 1
q8_schedule: resb 1
resb 6
%endif
q8_mp: resq 6
q8_ref_cores: resb Q8_SCRATCH*BIOS_MAX_CPUS
section .text
