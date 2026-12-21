; Work queue and sense-reversing barrier shared by the BSP and the application processors.
; Job callback ABI: RDI = arg, RSI = first item, RDX = end item, RCX = core index; rbx, rbp and r12 to r15 are preserved.
; Core 0 is the BSP. Every started core runs smp_worker_loop; the BSP publishes work with smp_run.

; Pads the current bss section position up to a multiple of %1 (a power of two); works on NASM 2.16 and 3.x.
%macro smp_pad 1
    resb (%1 - (($-$$) & (%1 - 1))) & (%1 - 1)
%endmacro

; RDI = callback, RSI = arg, RDX = item count, RCX = chunk items. Returns EAX = 0 when the job completed, 1 when a core faulted.
smp_run:
    mov dword [smp_job_each],0
    test rcx,rcx
    jnz smp_dispatch
    mov ecx,1
    jmp smp_dispatch

; RDI = callback, RSI = arg. Runs the callback once on every started core as (arg, core, core+1, core); the only mode in which smp_barrier is safe.
smp_run_each:
    mov dword [smp_job_each],1
    mov edx,[smp_cores]
    mov ecx,1
    test edx,edx
    jnz smp_dispatch
    mov edx,1
smp_dispatch:
    push rbx
    mov [smp_job_fn],rdi
    mov [smp_job_arg],rsi
    mov [smp_job_items],rdx
    mov [smp_job_chunk],rcx
    mov qword [smp_next],0
    mov ebx,[smp_cores]
    cmp ebx,2
    jb .solo
    dec ebx
    mov dword [smp_done],0
    lock inc dword [smp_gen]
    xor edi,edi
    call smp_drain
.wait:
    cmp dword [smp_done],ebx
    jae .ok
    cmp dword [smp_faults],0
    jne .fault
    pause
    jmp .wait
.fault:
    mov dword [smp_cores],1
    mov eax,1
    pop rbx
    ret
.solo:
    xor edi,edi
    call smp_drain
.ok:
    xor eax,eax
    pop rbx
    ret

; EDI = core index. Claims chunks from smp_next with lock xadd until the job is exhausted.
smp_drain:
    push rbx
    push r12
    push r13
    push r14
    push r15
    mov r14d,edi
    cmp dword [smp_job_each],0
    je .queue
    mov rdi,[smp_job_arg]
    mov esi,r14d
    lea edx,[rsi+1]
    mov ecx,r14d
    call [smp_job_fn]
    jmp .out
.queue:
    mov r12,[smp_job_items]
    mov r13,[smp_job_chunk]
.claim:
    mov rax,r13
    lock xadd [smp_next],rax
    cmp rax,r12
    jae .out
    lea rdx,[rax+r13]
    cmp rdx,r12
    cmova rdx,r12
    mov rsi,rax
    mov rdi,[smp_job_arg]
    mov ecx,r14d
    call [smp_job_fn]
    jmp .claim
.out:
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

; EDI = core index (1 and above for an AP). Registers on a new generation, drains it, then counts itself done. Returns when smp_stop is set.
smp_worker_loop:
    push rbx
    push r12
    push r13
    push r14
    push r15
    mov r14d,edi
    mov r13d,[smp_gen]
    lock inc dword [smp_online]
.wait:
    cmp dword [smp_stop],0
    jne .out
    mov eax,[smp_gen]
    cmp eax,r13d
    jne .job
    pause
    jmp .wait
.job:
    mov r13d,eax
    cmp r14d,[smp_cores]
    jae .wait
    mov edi,r14d
    call smp_drain
    lock inc dword [smp_done]
    jmp .wait
.out:
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

; EDI = core index. Blocks until all smp_cores cores arrived; reusable because the sense flips each round.
smp_barrier:
    mov eax,[smp_cores]
    cmp eax,2
    jb .single
    mov edx,edi
    shl edx,6
    lea rcx,[smp_bar_local]
    add rcx,rdx
    mov edx,[rcx]
    xor edx,1
    mov [rcx],edx
    mov esi,1
    lock xadd [smp_bar_count],esi
    inc esi
    cmp esi,eax
    jne .spin
    mov dword [smp_bar_count],0
    mov [smp_bar_sense],edx
.single:
    ret
.spin:
    pause
    cmp [smp_bar_sense],edx
    jne .spin
    ret

section .bss
smp_pad 64
smp_gen: resd 1
smp_stop: resd 1
smp_job_fn: resq 1
smp_job_arg: resq 1
smp_job_items: resq 1
smp_job_chunk: resq 1
smp_job_each: resd 1
smp_cores: resd 1
smp_pad 64
smp_next: resq 1
smp_pad 64
smp_done: resd 1
smp_pad 64
smp_online: resd 1
smp_pad 64
smp_faults: resd 1
smp_pad 64
smp_bar_count: resd 1
smp_pad 64
smp_bar_sense: resd 1
smp_pad 64
smp_bar_local: resb 64*BIOS_MAX_CPUS
section .text
