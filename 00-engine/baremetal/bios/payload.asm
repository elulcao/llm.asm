; Long-mode payload for the BIOS boot path: GP10X driver without UEFI services.
%ifndef GPU_TARGET_GP10X
%error "the BIOS payload supports GPU_TARGET_GP10X only"
%endif
%include "bios/entry.inc"
%ifdef QWEN_BYTES
%include "bios/dashboard.inc"
%endif
%include "bios/platform.inc"
%include "hal/gpu_ops.inc"
%include "bios/hal.inc"
%include "runtime.inc"
%define QWEN_BASE 0x4000000
%ifdef QWEN_TUNED
%define GP10X_MODEL_BASE QWEN_BASE
%endif
%include "drivers/nvidia_gp10x/gp10x.inc"
%include "drivers/nvidia_gp10x/pci_ids.inc"
%include "drivers/nvidia_gp10x/gp10x_compute.inc"
%include "bios/sm61_decoder.inc"

%ifdef BIOS_NET
%include "bios/net.inc"
%endif
%ifdef QWEN_BYTES
%include "bios/smp.inc"
%include "bios/qwen.inc"
%endif

main:
    call serial_init
    call vga_clear
    say k_banner
    call install_descriptors
    call setup_cpu
%ifdef QWEN_TUNED
    mov eax,1
    cpuid
    bt ecx,9
    setc [q8_has_ssse3]
%endif
    call pt_pool_init
    call split_1g_pages
    call map_high_ram
    call ram_total
    call report_e820
    call pit_calibrate
    call scan_pci
    call gpu_probe
    test eax,eax
%ifdef QWEN_TUNED
    jnz .gpu_ready
    mov byte [q8_why],GPU_INIT
    cmp dword [gp10x_sub],0x76
    jne .cpu_boot
    mov byte [q8_why],GPU_RUNLIST
.cpu_boot:
    call smp_init
    jmp qwen_start
.gpu_ready:
%else
    jz halt
%endif
%ifdef QWEN_BYTES
    call smp_init
%endif
    say k_compute
    call gp10x_add_prepare
    test rax,rax
    jz .alloc
    mov rbx,rax
    call gp10x_submit_launch
    test eax,eax
    jz .timeout
    call gp10x_add_passed
    test eax,eax
    jz .wrong
    say k_pass
    say k_sm61_vadd_banner
    call gp10x_vector_prepare
    test rax,rax
    jz .alloc
    mov rbx,rax
    call gp10x_submit_launch
    test eax,eax
    jz .vector_timeout
    cmp qword [rbx+ADD_DONE],1
    jne .vector_done
    call gp10x_vector_check
    cmp ecx,VEC_COUNT
    jne .vector_wrong
    say k_vector_pass
    %macro CHECK_FP32 3
        say k_sm61_%{1}_banner
        call gp10x_%{2}_prepare
        test rax,rax
        jz .alloc
        mov rbx,rax
        call gp10x_submit_launch
        test eax,eax
        jz .%{1}_timeout
        cmp qword [rbx+ADD_DONE],1
        jne .%{1}_done
        call gp10x_%{3}_check
        cmp ecx,VEC_COUNT
        jne .%{1}_wrong
        say k_sm61_%{1}_pass
        jmp .%{1}_passed
    .%{1}_timeout:
        say k_sm61_%{1}_timeout
        jmp .done
    .%{1}_done:
        say k_sm61_%{1}_done
        jmp .done
    .%{1}_wrong:
        lea rdi,[k_sm61_%{1}_wrong]
        jmp .mismatch
    .%{1}_passed:
    %endmacro
    CHECK_FP32 mm,matrix,matrix
    CHECK_FP32 tiled,tiled,matrix
    CHECK_FP32 residual,residual,residual
    CHECK_FP32 gate,gate,gate
    call sm61_decode
    cmp eax,1
%ifdef QWEN_BYTES
    je qwen_start
%else
    je halt
%endif
    test eax,eax
    jz .alloc
    jmp .done
.vector_timeout:
    say k_vector_timeout
    jmp .done
.vector_done:
    say k_vector_done
    jmp .done
.vector_wrong:
    lea rdi,[k_vector_wrong]
.mismatch:
    mov r12d,ecx
    mov r13d,edx
    call puts
    mov eax,r12d
    call hex32
    say k_expected
    mov eax,r13d
    call hex32
    say k_actual
    mov eax,[rbx+VEC_OUT+r12*4]
    call hex32
    call nl
    jmp .done
.alloc:
    say k_alloc
%ifdef QWEN_TUNED
    jmp q8_alloc_failed
%else
    jmp halt
%endif
.timeout:
    say k_timeout
    jmp .diag
.wrong:
    say k_wrong
.diag:
    mov eax,[rbx+ADD_RESULT]
    call hex32
.done:
    call sm61_launch_status
%ifdef QWEN_TUNED
    mov byte [q8_why],GPU_SELF_TEST
    jmp qwen_start
q8_alloc_failed:
    mov byte [q8_why],GPU_ALLOC
    jmp qwen_start
%else
    jmp halt
%endif

sm61_launch_status:
    say k_done
    mov rax,[rbx+ADD_DONE]
    call hex
    call nl
    say k_gp10x_get
    mov rax,[gpu_bar1]
    add rax,[gp10x_userd]
    mov eax,[rax+GP10X_USERD_GPGET]
    call hex32
    say k_gp10x_put
    mov rax,[gpu_bar1]
    add rax,[gp10x_userd]
    mov eax,[rax+GP10X_USERD_GPPUT]
    call hex32
    say k_gr_intr
    mov rax,[gpu_bar0]
    mov eax,[rax+0x400100]
    call hex32
    call nl
    ; Trap and MMU status are sampled without acknowledging pending faults.
    say .trap
    mov rax,[gpu_bar0]
    mov eax,[rax+0x400108]
    call hex32
    say .gpc
    mov rax,[gpu_bar0]
    mov eax,[rax+0x400118]
    call hex32
    say .faults
    mov rax,[gpu_bar0]
    mov eax,[rax+0x259c]
    call hex32
    mov rax,[gpu_bar0]
    test dword [rax+0x259c],1
    jz nl
    call nl
    say .address
    mov rax,[gpu_bar0]
    mov eax,[rax+0x2808]
    call hex32
    mov rax,[gpu_bar0]
    mov eax,[rax+0x2804]
    call hex32
    say .info
    mov rax,[gpu_bar0]
    mov eax,[rax+0x280c]
    call hex32
    jmp nl
.trap: db 'TRAP=',0
.gpc: db ' GPC=',0
.faults: db ' MMU=',0
.address: db 'GR fault VA=',0
.info: db ' info=',0

k_compute: db `SM61 ADD 19 + 23 expected=0000002A\r\n`,0
k_pass: db `SM61 PASS result=0000002A\r\n`,0
k_sm61_vadd_banner: db `SM61 VADD blocks=4 threads=64\r\n`,0
k_vector_pass: db `SM61 VADD PASS 256/256\r\n`,0
k_vector_timeout: db 'SM61 VADD TIMEOUT',0
k_vector_done: db 'SM61 VADD FAIL completion',0
k_vector_wrong: db 'SM61 VADD FAIL index=',0
%macro FP32_MESSAGES 3
k_sm61_%{1}_banner: db 'SM61 ',%2,' FP32 ',%3,13,10,0
k_sm61_%{1}_pass: db 'SM61 ',%2,' PASS 256/256',13,10,0
k_sm61_%{1}_timeout: db 'SM61 ',%2,' TIMEOUT',0
k_sm61_%{1}_done: db 'SM61 ',%2,' FAIL completion',0
k_sm61_%{1}_wrong: db 'SM61 ',%2,' FAIL index=',0
%endmacro
FP32_MESSAGES mm,'MATMUL','16x16'
FP32_MESSAGES tiled,'TILED','16x16 tile=8x8'
FP32_MESSAGES residual,'RESIDUAL','256'
FP32_MESSAGES gate,'GATE','256'
k_expected: db ' expected=',0
k_actual: db ' actual=',0
k_alloc: db `SM61 FAIL allocation\r\n`,0
k_timeout: db 'SM61 TIMEOUT result=',0
k_wrong: db 'SM61 FAIL result=',0
k_done: db ' done=',0
k_gr_intr: db ' GR_INTR=',0

align 8,db 0
gdt: dq 0,0x00af9a000000ffff,0x00cf92000000ffff,0,0
gdtr: dw 39
    dq 0
idtr: dw 4095
    dq 0
k_banner: db `llm.asm BIOS payload\r\n`,0
k_vector: db `exception vector=`,0
k_rip: db ` RIP=`,0
k_cs: db ` CS=`,0
k_flags: db ` RFLAGS=`,0
k_cr2: db ` CR2=`,0
k_error: db ` error=`,0
%include "drivers/nvidia_gp10x/gp10x_data.inc"
%ifdef BIOS_NET
%include "bios/net_data.inc"
%endif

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
m1_usable_fb: resq 1
m2_vram_base: resq 1
m2_vram_cur: resq 1
m2_vram_limit: resq 1
hud_pstate_num: resd 1
hud_temp_c: resd 1
%include "drivers/nvidia_gp10x/gp10x_state.inc"
%ifdef BIOS_NET
timer_port: resw 1
tui_active: resb 1
foreground: resd 1
%include "net/net_state.inc"
%endif
section .text
bios_image_end
