; The production mapping and packed worker are exercised without a physical GPU.
bits 64
default rel
global _start
%define QWEN_TUNED
%define Q4_SSSE3
%define VEC_THREADS 256
%include "../../shared/constants.inc"
%define SSE2 1
%define BIOS_MAX_CPUS 2
%define Q8_CPU_CHUNK 16
%define QWEN_DEQUANT dequant_row_q4_0
%define Q8_SCRATCH (K*4)
%define K 9728
%define CACHE_BYTES 0x201000
%define CACHE_BASE 0x80000000
%macro say 1
%endmacro
%include "drivers/nvidia_gp10x/gp10x_regs.inc"
%include "../../shared/matmul_sse2.asm"
section .text
%include "bios/qwen_cpu.inc"
%include "bios/qwen_vram.inc"
%define QWEN_BASE 0x4000000
%define QWEN_BYTES 2273286336
%include "bios/qwen_auto.inc"

%macro select_backend 5
    mov byte [q8_cpu],0
    mov qword [gpu_ticks],%1
    mov qword [float_ticks],%2
    mov qword [packed_ticks],%3
    call q8_select_backend
    cmp byte [q8_cpu],%4
    jne fail
    cmp byte [q8_packed],%5
    jne fail
%endmacro

%undef QWEN_BASE
%undef QWEN_BYTES
%define TEST_BYTES (3*K*9/16)
%define QWEN_BASE weights
%define QWEN_BYTES TEST_BYTES
%include "bios/qwen_numa.inc"

smp_run_each:
    push rdi
    mov rdi,rsi
    xor ecx,ecx
    call [rsp]
    mov ecx,1
    call [rsp]
    pop rdi
    xor eax,eax
    ret
smp_current_domain:
    mov eax,1
    test ecx,ecx
    cmovnz eax,[worker_domain]
    ret
high_alloc_domain:
    test eax,eax
    jnz fail
    cmp esi,TEST_BYTES
    jne fail
    lea rax,[replica]
    ret

pci_read32:
    lea rax,[config]
    mov eax,[rax+rsi]
    ret
q8_init:
    jmp fail
%macro check_cpu_boot 1
    mov byte [q8_why],%1
    mov byte [q8_cpu],0
    mov qword [float_ticks],30
    mov qword [packed_ticks],20
    call q8_start_backend
    cmp byte [q8_why],%1
    jne fail
    cmp byte [q8_cpu],1
    jne fail
    cmp byte [q8_packed],1
    jne fail
    cmp qword [q8_gpu_ticks],0
    jne fail
    cmp dword [host_maps],0
    jne fail
%endmacro
_start:
    mov dword [config+4],1 << 20
    mov dword [config+0x34],0x41
    mov dword [config+0x40],0x4001
    call q8_read_link
    test eax,eax
    jnz fail
    mov dword [config+0x40],0x8001
    mov dword [config+0x80],0x10
    mov dword [config+0x90],0x01020000
    check_cpu_boot GPU_RUNLIST
    check_cpu_boot GPU_INIT
    check_cpu_boot GPU_SELF_TEST
    check_cpu_boot GPU_ALLOC
    mov byte [q8_why],0
    select_backend 10,30,20,0,1
    cmp dword [q8_link],0x102
    jne fail
    select_backend 30,10,20,1,0
    select_backend 30,20,10,1,1
    select_backend 30,10,10,1,0
    mov byte [q8_has_ssse3],1
    mov qword [byte_ticks],9
    select_backend 30,10,20,1,2
    cmp qword [q8_cpu_ticks],9
    jne fail
    select_backend 8,10,20,0,2
    mov qword [byte_ticks],10
    select_backend 30,20,10,1,1
    select_backend 30,10,20,1,0
    mov byte [q8_has_ssse3],0
    mov dword [smp_cores],2
    call q8_prepare_numa
    cmp byte [q8_numa_ready],0
    jne fail
    mov dword [worker_domain],0
    call q8_prepare_numa
    cmp byte [q8_numa_ready],1
    jne fail
    cmp qword [qwen_high_bytes],TEST_BYTES
    jne fail
    cmp qword [qwen_ram_model],2*TEST_BYTES
    jne fail
    select_backend 30,25,20,1,1
    cmp byte [q8_schedule],0
    jne fail
    cmp byte [q8_numa],1
    jne fail
    cmp qword [q8_cpu_ticks],8
    jne fail
    mov qword [numa_ticks],18
    select_backend 30,25,20,1,1
    cmp byte [q8_schedule],2
    jne fail
    cmp byte [q8_numa],0
    jne fail
    mov qword [numa_ticks+8],7
    select_backend 30,25,20,1,1
    cmp byte [q8_schedule],1
    jne fail
    cmp byte [q8_numa],1
    jne fail
    mov qword [numa_ticks+8],18
    mov qword [wide_ticks],10
    select_backend 30,25,20,1,1
    cmp byte [q8_schedule],1
    jne fail
    cmp byte [q8_numa],0
    jne fail
    select_backend 30,25,10,1,1
    cmp byte [q8_schedule],0
    jne fail
    mov dword [smp_cores],1
    mov qword [q8_end],0
    select_backend 10,20,30,0,0
    mov edi,CACHE_BYTES
    mov byte [corrupt_tag],2
    call q8_map_cache
    test rax,rax
    jnz fail
    cmp byte [q8_why],GPU_TAG
    jne fail
    cmp dword [q8_tag_addr],CACHE_BASE+0x200000
    jne fail
    cmp qword [gp10x_vr_cur],tables
    jne fail
    cmp qword [slots+8],0
    jne fail
    mov byte [corrupt_tag],0
    mov byte [bad_pte],1
    call q8_prepare_weights
    cmp byte [q8_why],GPU_TABLE_READ
    jne fail
    cmp qword [q8_end],0
    jne fail
    cmp dword [host_maps],0
    jne fail
    mov byte [bad_pte],0
    mov qword [gp10x_vr_cur],tables
    mov qword [slots+8],0
    call q8_prepare_weights
    mov rcx,QWEN_CACHE_VA-4096
    cmp [q8_weights],rcx
    jne fail
    cmp qword [q8_start],4096
    jne fail
    cmp qword [q8_end],CACHE_BYTES+4096
    jne fail
    cmp byte [q8_why],0
    jne fail
    mov edi,CACHE_BYTES
    cmp qword [tables],(CACHE_BASE >> 4) | 1
    jne fail
    cmp qword [tables+4096],((CACHE_BASE+0x200000) >> 4) | 1
    jne fail
    cmp qword [tables+4104],0
    jne fail
    cmp qword [slots+8],0
    je fail
    cmp qword [slots+24],0
    je fail
    call q8_map_cache
    test rax,rax
    jnz fail
    cmp byte [q8_why],GPU_SLOT
    jne fail
    mov dword [writes],0
    mov byte [corrupt_tag],1
    call q8_map_cache
    test rax,rax
    jnz fail
    cmp byte [q8_why],GPU_TAG
    jne fail
    cmp dword [q8_tag_addr],CACHE_BASE
    jne fail
    cmp dword [q8_tag_read],CACHE_BASE+1
    jne fail
    cmp dword [writes],1
    jne fail
    mov qword [q8_end],CACHE_BYTES
    mov dword [host_maps],0
    call q8_prepare_weights
    cmp dword [host_maps],1
    jne fail
    call q8_select_backend
    cmp dword [host_maps],1
    jne fail
    cmp byte [q8_why],0
    jne fail
    cmp byte [q8_cpu],0
    jne fail
    cmp qword [q8_gpu_ticks],10
    jne fail
    cmp dword [q8_tag_addr],CACHE_BASE
    jne fail
    mov byte [bad_host],1
    call q8_prepare_weights
    cmp byte [q8_why],GPU_HOST_MAP
    jne fail
    call q8_select_backend
    cmp qword [q8_gpu_ticks],0
    jne fail
    cmp byte [q8_cpu],1
    jne fail
    mov dword [host_maps],0
    mov byte [q8_why],2
    call q8_select_backend
    cmp dword [host_maps],0
    jne fail
    cmp byte [q8_cpu],1
    jne fail
    mov byte [bad_host],0
    mov byte [no_cache],1
    mov dword [writes],0
    mov byte [q8_cpu],0
    call q8_prepare_weights
    cmp dword [host_maps],1
    jne fail
    cmp dword [writes],0
    jne fail
    call q8_select_backend
    cmp qword [q8_gpu_ticks],10
    jne fail
    cmp byte [q8_cpu],0
    jne fail
    mov edi,CACHE_BYTES
    mov qword [gp10x_vr_cur],GP10X_VR_USER_BASE
    mov dword [writes],0
    call q8_map_cache
    test rax,rax
    jnz fail
    cmp byte [q8_why],GPU_TABLE_SPACE
    jne fail
    cmp dword [writes],0
    jne fail
    lea rdi,[activation]
    mov esi,K
    call quantize_x_q8_0
    lea rax,[weights]
    mov [q8_mp],rax
    mov qword [q8_mp+8],K*9/16
    mov qword [q8_mp+16],K
    lea rax,[activation]
    mov [q8_mp+24],rax
    lea rax,[output]
    mov [q8_mp+32],rax
    lea rdi,[q8_mp]
    mov esi,1
    mov edx,3
    call q8_packed_job
    cmp dword [output],0
    jne fail
    cmp dword [output+4],__float32__(1235456.0)
    jne fail
    cmp dword [output+8],__float32__(-1235456.0)
    jne fail
    cmp dword [output+12],0
    jne fail
    ; The remote worker must read its own copy for the larger half of an odd range.
    mov dword [smp_cores],2
    mov byte [q8_numa],1
    mov qword [q8_mp+8],3
    mov dword [output],-1
    mov qword [output+4],0
    mov byte [weights+K*9/16],0
    lea rdi,[q8_mp]
    xor ecx,ecx
    call q8_static_job
    cmp dword [output],0
    jne fail
    cmp qword [output+4],0
    jne fail
    lea rdi,[q8_mp]
    mov ecx,1
    call q8_static_job
    cmp dword [output+4],__float32__(1235456.0)
    jne fail
    cmp dword [output+8],__float32__(-1235456.0)
    jne fail
    cmp dword [output+12],0
    jne fail
    mov byte [weights+K*9/16],0x99
    mov byte [q8_numa],0
    mov dword [smp_cores],1
    mov qword [q8_mp+8],K*9/16
    mov qword [output+4],0
    lea rdi,[q8_mp]
    mov esi,1
    mov edx,3
    xor ecx,ecx
    call q8_cpu_job
    cmp dword [output+4],__float32__(1235456.0)
    jne fail
    cmp dword [output+8],__float32__(-1235456.0)
    jne fail
    mov eax,1
    cpuid
    bt ecx,9
    jnc .done
    ; Mixed signs and both nibble extremes are checked across the three projection widths and a tail.
    lea rdi,[activation]
    mov ecx,K
    mov eax,17
.mix:
    imul eax,eax,1664525
    add eax,1013904223
    mov edx,eax
    sar edx,24
    cvtsi2ss xmm0,edx
    movss [rdi],xmm0
    add rdi,4
    loop .mix
    mov r15d,64
    call compare_rows
    mov r15d,2560
    call compare_rows
    mov r15d,4096
    call compare_rows
    mov r15d,K
    call compare_rows
.done:
    xor edi,edi
    jmp finish

compare_rows:
    lea rdi,[weights]
    mov ebx,3
.row:
    mov ecx,r15d
    shr ecx,1
.codes:
    imul eax,eax,1664525
    add eax,1013904223
    mov edx,eax
    shr edx,24
    mov [rdi],dl
    inc rdi
    loop .codes
    mov ecx,r15d
    shr ecx,5
.scales:
    mov edx,ecx
    and edx,0x3ff
    or edx,0x3800
    mov [rdi],dx
    add rdi,2
    loop .scales
    dec ebx
    jnz .row
    lea rdi,[activation]
    mov rsi,r15
    call quantize_x_q8_0
    mov [q8_mp+16],r15
    mov byte [q8_packed],1
    call .run
    movq xmm0,[output+4]
    movq [expected_rows],xmm0
    mov qword [output+4],0
    mov rdi,r15
    call q4_pack_bytes
    mov byte [q8_packed],2
    call .run
    mov rax,[expected_rows]
    cmp rax,[output+4]
    jne fail
    ret
.run:
    lea rdi,[q8_mp]
    mov esi,1
    mov edx,3
    jmp q8_packed_job
smp_run:
gqa_attn_range:
halt:
fail:
    mov edi,1
finish:
    mov eax,60
    syscall

driver_alloc:
    cmp rdi,CACHE_BYTES
    jne fail
    xor eax,eax
    cmp byte [no_cache],0
    jne .out
    mov eax,CACHE_BASE
.out:
    ret
gp10x_map_host:
    inc dword [host_maps]
    cmp qword [q8_end],0
    jne fail
    xor eax,eax
    cmp byte [bad_host],0
    sete al
    ret
gp10x_tsc:
    mov rax,[cycles]
    ret
transformer_forward:
    mov rax,[gpu_ticks]
    cmp byte [q8_cpu],0
    je .count
    mov rax,[float_ticks]
    cmp byte [q8_packed],0
    cmovne rax,[packed_ticks]
    cmp byte [q8_packed],2
    cmove rax,[byte_ticks]
    cmp byte [q8_schedule],1
    cmove rax,[wide_ticks]
    cmp byte [q8_schedule],2
    cmove rax,[static_ticks]
    cmp byte [q8_numa],1
    jne .count
    movzx ecx,byte [q8_schedule]
    lea rdx,[numa_ticks]
    mov rax,[rdx+rcx*8]
.count:
    add [cycles],rax
    ret
gp10x_vw32:
    inc dword [writes]
    mov eax,edi
    sub eax,CACHE_BASE
    shr eax,21
    lea rcx,[tags]
    mov [rcx+rax*4],esi
    ret
gp10x_vr32:
    mov eax,CACHE_BASE
    cmp rdi,rax
    jb .slot
    mov eax,edi
    sub eax,CACHE_BASE
    shr eax,21
    lea rcx,[tags]
    mov edx,eax
    inc edx
    mov eax,[rcx+rax*4]
    cmp dl,[corrupt_tag]
    jne .valid
    xor al,1
.valid:
    ret
.slot:
    mov eax,[rdi]
    cmp rdi,tables
    jne .valid
    xor al,[bad_pte]
    ret
gp10x_pd0_slot:
    mov rax,QWEN_CACHE_VA
    sub rsi,rax
    shr rsi,17
    lea rax,[slots]
    add rax,rsi
    ret
gp10x_vr_page:
    mov rax,[gp10x_vr_cur]
    add qword [gp10x_vr_cur],4096
    ret
gp10x_vw64:
    mov [rdi],rsi
    ret
gp10x_mmu_flush:
    mov eax,1
    ret

section .data
qwen_header:
    times HDR_OFF_EMBED db 0
    dq 4096
    times HDR_OFF_FINAL_NORM-($-qwen_header) db 0
    dq CACHE_BYTES+4096
q8_start: dq 0
q8_weights: dq 0
q8_end: dq CACHE_BYTES
smp_cores: dd 1
smp_ranges: dd 1
smp_srat: dq 1,0,0x100000000,0
qwen_ram_model: dq TEST_BYTES
qwen_high_bytes: dq 0
wide_ticks: dq 16
static_ticks: dq 12
numa_ticks: dq 8,18,17
worker_domain: dd 1
gp10x_root_gr: dq 0
gp10x_vr_cur: dq tables
m2_vram_base: dq CACHE_BASE
m2_vram_cur: dq CACHE_BASE+CACHE_BYTES
activation: times K dd 127.0
weights:
    times K/2 db 0x88
    times K/32 dw 0x3c00
    times K/2 db 0x99
    times K/32 dw 0x3c00
    times K/2 db 0x77
    times K/32 dw 0x3c00
section .bss
alignb 4096
tables: resb 8192
slots: resq 4
tags: resd 2
host_maps: resd 1
writes: resd 1
corrupt_tag: resb 1
bad_pte: resb 1
bad_host: resb 1
no_cache: resb 1
config: resb 256
replica: resb TEST_BYTES
output: resd 4
expected_rows: resq 1
cycles: resq 1
gpu_ticks: resq 1
float_ticks: resq 1
packed_ticks: resq 1
byte_ticks: resq 1
q8_cpu: resb 1
q8_why: resb 1
