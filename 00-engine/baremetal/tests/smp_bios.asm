; BIOS payload that starts every AP, runs a row-split job and a barrier job on all cores, and reports on serial.
%include "bios/entry.inc"
%include "bios/platform.inc"
%define GPU_TARGET_GP10X
%define JOB_ITEMS 1000
%define PHASE_OK 0x5a5a
%define MOCK_ROWS 200
%define MOCK_K 128
%include "bios/hal.inc"
%include "runtime.inc"
%include "bios/smp.inc"
%include "build/bios/smp_q8_kernels.inc"
%include "bios/qwen_cpu.inc"
%define QWEN_BASE 0x4000000
%define QWEN_BYTES 4096
%include "bios/qwen_numa.inc"
section .bss
q8_worker_offset: resq BIOS_MAX_CPUS
qwen_ram_model: resq 1
qwen_high_bytes: resq 1
section .text

main:
    call serial_init
    call vga_clear
    say k_banner
    call install_descriptors
    call setup_cpu
    call pt_pool_init
    call split_1g_pages
    call map_high_ram
    call pit_calibrate
    call smp_init
    call smp_report
    lea rdi,[job_square]
    xor esi,esi
    mov edx,JOB_ITEMS
    mov ecx,16
    call smp_run
    test eax,eax
    jnz .bad
    lea rdi,[job_phase]
    xor esi,esi
    call smp_run_each
    test eax,eax
    jnz .bad
    xor ecx,ecx
    xor ebx,ebx
.sum:
    lea rax,[results]
    mov eax,[rax+rcx*4]
    mov rdx,rcx
    imul rdx,rcx
    cmp eax,edx
    jne .bad
    add ebx,eax
    inc ecx
    cmp ecx,JOB_ITEMS
    jb .sum
    lea rax,[phase_seen]
    xor ecx,ecx
.phase:
    cmp dword [rax+rcx*4],PHASE_OK
    jne .bad
    inc ecx
    cmp ecx,[smp_cores]
    jb .phase
    mov edi,0x123400
    mov esi,8191
    mov rdx,0x43db504f3
    mov ecx,32
    call tp_gqa_attn
    xor ecx,ecx
    lea rax,[head_seen]
.head:
    cmp dword [rax+rcx*4],1
    jne .bad
    inc ecx
    cmp ecx,32
    jb .head
    call q8_mock
    test eax,eax
    jnz .bad_q8
    say k_q8_pass
    call high_test
    test eax,eax
    jnz .bad_high
    mov dword [abs QWEN_BASE],0x12345678
    call q8_prepare_numa
    cmp dword [high_count],0
    je .single
    cmp byte [q8_numa_ready],1
    jne .bad_high
    xor ecx,ecx
    xor edx,edx
    lea rsi,[q8_worker_offset]
.workers:
    mov rax,[rsi+rcx*8]
    test rax,rax
    jz .next
    add rax,QWEN_BASE
    mov rdi,0x140000000
    cmp rax,rdi
    jb .bad_high
    cmp dword [rax],0x12345678
    jne .bad_high
    inc edx
.next:
    inc ecx
    cmp ecx,[smp_cores]
    jb .workers
    cmp edx,2
    jne .bad_high
    say k_numa_pass
    jmp .checked
.single:
    cmp byte [q8_numa_ready],0
    jne .bad_high
.checked:
    say k_pass
    mov rax,rbx
    call hex32
    call nl
    jmp halt
.bad:
    say k_fail_job
    jmp halt
.bad_q8:
    say k_fail_q8
    jmp halt
.bad_high:
    say k_fail_high
    jmp halt

; The attention arguments and exclusive head ranges are checked independently of the math kernels.
gqa_attn_range:
    cmp rdi,0x123400
    jne .bad
    cmp rsi,8191
    jne .bad
    mov rax,0x43db504f3
    cmp rdx,rax
    jne .bad
    cmp r8,32
    ja .bad
    cmp rcx,r8
    jae .bad
    lea rax,[head_seen]
.loop:
    lock inc dword [rax+rcx*4]
    inc rcx
    cmp rcx,r8
    jb .loop
    ret
.bad:
    mov dword [head_seen],-1
    ret

; Allocates 1 MiB with high_alloc_local, writes and reads it back above 4 GiB and reports the SRAT domain holding it. EAX = 0 on a match or when no RAM lies above 4 GiB.
high_test:
    push rbx
    push r12
    cmp dword [high_count],0
    je .skip
    ; An absent affinity domain must leave the high memory ranges available.
    mov eax,-1
    mov esi,1 << 20
    call high_alloc_domain
    test rax,rax
    jnz .fail
    mov esi,1 << 20
    call high_alloc_local
    mov rbx,rax
    mov rdx,0x100000000
    cmp rax,rdx
    jb .fail
    test bl,63
    jnz .fail
    mov rdi,rbx
    mov ecx,(1 << 20) / 8
    mov rax,0x0123456789abcdef
.wr:
    mov [rdi],rax
    add rax,rcx
    add rdi,8
    dec ecx
    jnz .wr
    mov rdi,rbx
    mov ecx,(1 << 20) / 8
    mov rax,0x0123456789abcdef
.rd:
    cmp [rdi],rax
    jne .fail
    add rax,rcx
    add rdi,8
    dec ecx
    jnz .rd
    mov esi,1 << 20
    call high_alloc_local
    lea rdx,[rbx+(1 << 20)]
    cmp rax,rdx
    jb .fail
    mov r12d,0xffffffff
    xor ecx,ecx
.dom:
    cmp ecx,[smp_ranges]
    jae .report
    mov eax,ecx
    shl eax,5
    lea rdx,[smp_srat]
    add rdx,rax
    inc ecx
    mov rax,[rdx+8]
    cmp rbx,rax
    jb .dom
    add rax,[rdx+16]
    cmp rbx,rax
    jae .dom
    mov r12d,[rdx]
    jmp .dom
.report:
    say k_high_pass
    mov rax,rbx
    call hex
    say k_high_dom
    mov eax,r12d
    call hex32
    call nl
.skip:
    xor eax,eax
    jmp .out
.fail:
    mov eax,1
.out:
    pop r12
    pop rbx
    ret

; Builds a mock Q8_0 matrix and compares the row-split result of q8_cpu_job on all cores with a single-core pass bit for bit. EAX = 0 on a match.
q8_mock:
    push rbx
    mov ebx,12345
    lea rdi,[mock_w]
    mov ecx,MOCK_ROWS
.fill_row:
    push rcx
    mov ecx,MOCK_K
.fill_byte:
    imul ebx,ebx,1103515245
    add ebx,12345
    mov eax,ebx
    shr eax,16
    stosb
    dec ecx
    jnz .fill_byte
    pop rcx
    xor edx,edx
.fill_scale:
    lea eax,[rcx+rdx]
    and eax,15
    inc eax
    cvtsi2ss xmm0,eax
    mulss xmm0,[mock_scale]
    movss [rdi+rdx*4],xmm0
    inc edx
    cmp edx,MOCK_K/32
    jb .fill_scale
    add rdi,MOCK_K/8
    dec ecx
    jnz .fill_row
    lea rdi,[mock_x]
    xor ecx,ecx
.fill_x:
    mov eax,ecx
    imul eax,eax,13
    and eax,31
    sub eax,16
    cvtsi2ss xmm0,eax
    mulss xmm0,[mock_x_scale]
    movss [rdi+rcx*4],xmm0
    inc ecx
    cmp ecx,MOCK_K
    jb .fill_x
    lea rax,[mock_w]
    mov [q8_mp],rax
    mov qword [q8_mp+8],MOCK_K+MOCK_K/8
    mov qword [q8_mp+16],MOCK_K
    lea rax,[mock_x]
    mov [q8_mp+24],rax
    mov dword [q8_mp+40],0
    lea rax,[mock_single]
    mov [q8_mp+32],rax
    lea rdi,[q8_mp]
    xor esi,esi
    mov edx,MOCK_ROWS
    xor ecx,ecx
    call q8_cpu_job
    lea rax,[mock_multi]
    mov [q8_mp+32],rax
    lea rdi,[q8_cpu_job]
    lea rsi,[q8_mp]
    mov edx,MOCK_ROWS
    mov ecx,Q8_CPU_CHUNK
    call smp_run
    test eax,eax
    jnz .q8_fail
    cmp dword [q8_mp+40],0
    jne .q8_fail
    lea rsi,[mock_single]
    lea rdi,[mock_multi]
    mov ecx,MOCK_ROWS
    repe cmpsd
    jne .q8_fail
    cmp dword [mock_single+4],0
    je .q8_fail
    xor eax,eax
    jmp .q8_out
.q8_fail:
    mov eax,1
.q8_out:
    pop rbx
    ret

; Writes i*i for each item of the chunk and counts claims per core.
job_square:
    mov rax,rsi
.item:
    cmp rax,rdx
    jae .done
    mov r8,rax
    imul r8,rax
    lea r9,[results]
    mov [r9+rax*4],r8d
    inc rax
    jmp .item
.done:
    ret

; Runs once per core: each core publishes a value, crosses the barrier, then checks every other core's value.
job_phase:
    push rbx
    mov ebx,ecx
    lea rax,[phase_val]
    mov dword [rax+rbx*4],PHASE_OK
    mov edi,ebx
    call smp_barrier
    lea rax,[phase_val]
    xor ecx,ecx
    mov r8d,PHASE_OK
.chk:
    cmp ecx,[smp_cores]
    jae .okc
    cmp [rax+rcx*4],r8d
    jne .fail
    inc ecx
    jmp .chk
.fail:
    mov r8d,0
.okc:
    lea rax,[phase_seen]
    mov [rax+rbx*4],r8d
    pop rbx
    ret

%define JOB_ITEMS 1000
%define PHASE_OK 0x600dcafe
mock_scale: dd 0.01
mock_x_scale: dd 0.0625
k_q8_pass: db `Q8 SMP PASS\r\n`,0
k_fail_high: db `HIGH FAIL\r\n`,0
k_high_pass: db `HIGH PASS 0x`,0
k_numa_pass: db `NUMA COPY PASS\r\n`,0
k_high_dom: db ` domain 0x`,0
k_fail_q8: db `Q8 SMP FAIL\r\n`,0
k_banner: db `smp BIOS test\r\n`,0
k_pass: db `SMP PASS sum=`,0
k_fail_job: db `SMP FAIL\r\n`,0
align 8,db 0
gdt: dq 0,0x00af9a000000ffff,0x00cf92000000ffff,0,0
gdtr: dw 39
    dq 0
idtr: dw 4095
    dq 0
k_vector: db `exception vector=`,0
k_rip: db ` RIP=`,0
k_cs: db ` CS=`,0
k_flags: db ` RFLAGS=`,0
k_cr2: db ` CR2=`,0
k_error: db ` error=`,0
cmd_decimal:
    mov rax,rsi
    mov ecx,10
    xor r8d,r8d
.d:
    xor edx,edx
    div rcx
    push rdx
    inc r8d
    test rax,rax
    jnz .d
.p:
    pop rax
    add al,'0'
    call emit
    dec r8d
    jnz .p
    ret
gpu_match_pci_id:
    xor eax,eax
    ret
driver_init_hw:
    ret

section .bss
draw_enabled: resb 1
resb (16 - ($-$$) % 16) % 16
idt: resb 4096
tss: resb 104
resb (16 - ($-$$) % 16) % 16
resb 16384
exception_top:
pt_base: resq 1
pt_next: resq 1
pt_limit: resq 1
gpu_bar0: resq 1
gpu_bar1: resq 1
gpu_bar3: resq 1
head_seen: resd 32
results: resd JOB_ITEMS
mock_w: resb MOCK_ROWS*(MOCK_K+MOCK_K/8)
mock_x: resd MOCK_K
mock_single: resd MOCK_ROWS
mock_multi: resd MOCK_ROWS
phase_val: resd BIOS_MAX_CPUS
phase_seen: resd BIOS_MAX_CPUS
section .text
bios_image_end
