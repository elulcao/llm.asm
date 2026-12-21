; The production selector is exercised with deterministic cycle counts and device status.
bits 64
default rel
global _start
%include "drivers/nvidia_gp10x/gp10x_regs.inc"
%define QWEN_BASE 0x4000000
%define QWEN_BYTES 2273286336
%macro say 1
%endmacro
%include "bios/qwen_auto.inc"

%macro check 5
    mov byte [q8_cpu],0
    mov byte [fault],%1
    mov dword [calls],0
    mov qword [cycles],0
    mov qword [gpu_cost],%2
    mov qword [cpu_cost],%3
    call q8_select_backend
    cmp byte [q8_cpu],%4
    jne fail
    cmp qword [q8_cpu_ticks],%3
    jne fail
%if %1 = 0
    cmp qword [q8_gpu_ticks],%2
%else
    cmp qword [q8_gpu_ticks],0
%endif
    jne fail
    cmp dword [calls],%5
    jne fail
%endmacro

_start:
    check 0,10,20,0,2
    check 0,20,10,1,2
    check 0,10,10,0,2
    check 1,10,20,1,1
    check 2,10,20,1,1
    check 3,10,20,1,2
    mov qword [gp10x_vr_cur],GP10X_VR_USER_BASE-4096
    check 4,10,20,1,1
    xor edi,edi
    jmp finish
fail:
    mov edi,1
finish:
    mov eax,60
    syscall

gp10x_map_host:
    cmp byte [fault],4
    je fail
    cmp rdi,[gp10x_root_gr]
    jne fail
    cmp rsi,QWEN_BASE
    jne fail
    mov eax,QWEN_BYTES
    cmp rdx,rax
    jne fail
    xor eax,eax
    cmp byte [fault],1
    setne al
    ret
gp10x_mmu_flush:
    cmp rdi,[gp10x_root_gr]
    jne fail
    xor eax,eax
    cmp byte [fault],2
    setne al
    ret
gp10x_tsc:
    mov rax,[cycles]
    ret
transformer_forward:
    or rdi,rsi
    jnz fail
    cmp edx,1
    jne fail
    movzx eax,byte [q8_cpu]
    cmp byte [fault],0
    je .order
    cmp byte [fault],3
    je .order
    cmp eax,1
    jne fail
    jmp .count
.order:
    cmp eax,[calls]
    jne fail
.count:
    inc dword [calls]
    test eax,eax
    mov rax,[gpu_cost]
    cmovnz rax,[cpu_cost]
    add [cycles],rax
    cmp byte [fault],3
    jne .done
    mov byte [q8_cpu],1
.done:
    ret

section .data
gp10x_vr_cur: dq GP10X_VR_CTRL_BASE
gp10x_root_gr: dq GP10X_VR_CTRL_BASE+4096
section .bss
cycles: resq 1
gpu_cost: resq 1
cpu_cost: resq 1
calls: resd 1
q8_cpu: resb 1
fault: resb 1
