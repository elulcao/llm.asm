%include "drivers/nvidia_gp10x/gp10x_regs.inc"
%include "drivers/nvidia_gp10x/gp10x_mem.inc"
%include "drivers/nvidia_gp10x/gp10x_acr.inc"
%include "drivers/nvidia_gp10x/gp10x_gr.inc"
%include "drivers/nvidia_gp10x/gp10x_chan.inc"

%macro GP10X_STAGE 2
    call %1
    test eax,eax
    jnz %%ok
    mov eax,%2
    jmp gp10x_stage_fail
%%ok:
%endmacro

gp10x_stage_fail:
    push rax
    say k_gp10x_fail
    pop rax
    call hex
    call nl
    mov eax,[gp10x_sub]
    test eax,eax
    jz .done
    say k_gp10x_sub
    mov eax,[gp10x_sub]
    call hex
    cmp dword [gp10x_sub],0x70
    jb .acr
    say k_gp10x_runl
    mov eax,[gp10x_gr_runl]
    call hex
    say k_gp10x_runl_status
    mov edi,[gp10x_gr_runl]
    lea edi,[rdi*8+0x2284]
    call gp10x_rd
    call hex
    say k_gp10x_runl_mask
    mov eax,[gp10x_runl_mask]
    call hex
    say k_gp10x_pmc_before
    mov eax,[gp10x_pmc_before]
    call hex
    cmp dword [gp10x_sub],0x81
    jne .context
    say k_gp10x_get
    mov rax,[gpu_bar1]
    add rax,[gp10x_userd]
    mov eax,[rax+GP10X_USERD_GPGET]
    call hex
    say k_gp10x_put
    mov rax,[gpu_bar1]
    add rax,[gp10x_userd]
    mov eax,[rax+GP10X_USERD_GPPUT]
    call hex
    say k_gp10x_vget
    mov rdi,[gp10x_userd]
    add rdi,GP10X_USERD_GPGET
    call gp10x_vr32
    call hex
    say k_gp10x_vput
    mov rdi,[gp10x_userd]
    add rdi,GP10X_USERD_GPPUT
    call gp10x_vr32
    call hex
    lea r12,[gp10x_fifo_dg]
    jmp .reg
.context:
    say k_gp10x_ctx
    mov rax,[gp10x_gr_ctx_size]
    call hex
    say k_gp10x_tpcs
    mov eax,[gp10x_gr_tpc_total]
    call hex
    lea r12,[gp10x_chan_dg]
    jmp .reg
.acr:
    say k_gp10x_wpr_start
    mov rax,[gp10x_wpr]
    add rax,GP10X_WPR_HALF
    call hex
    lea r12,[gp10x_dg_tab]
.reg:
    mov r13d,[r12]
    cmp r13d,-1
    je .end
    add r12,4
    mov rdi,r12
    call puts
.z:
    cmp byte [r12],0
    lea r12,[r12+1]
    jne .z
    mov rax,[gpu_bar0]
    mov eax,[rax+r13]
    call hex
    jmp .reg
.end:
    cmp dword [gp10x_sub],0x70
    jae .newline
    xor r14d,r14d
.tp:
    say k_gp10x_tp
    mov rax,[gpu_bar0]
    mov dword [rax+GP10X_FLCN_SEC2+0x148],r14d
    mov eax,[rax+GP10X_FLCN_SEC2+0x14c]
    call hex
    inc r14d
    cmp r14d,8
    jb .tp
    xor r14d,r14d
.pre:
    say k_gp10x_pre
    mov eax,[gp10x_pre+r14*4]
    call hex
    inc r14d
    cmp r14d,16
    jb .pre
.newline:
    call nl
.done:
    xor eax,eax
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbp
    pop rbx
    ret

gp10x_stage_vram:
    call gp10x_vram_probe
    mov [gp10x_vram_size],rax
    ; The shadow and protected ranges are excluded from user allocations.
    cmp rax,GP10X_WPR_MIN+0x200000+GP10X_WPR_HALF
    jb .bad
    sub rax,0x200000+GP10X_WPR_HALF*2
    and rax,-GP10X_ACR_WPR_ALIGN
    mov [gp10x_wpr],rax
    mov [m1_usable_fb],rax
    and rax,-0x200000
    mov ecx,GP10X_VR_USER_BASE
%ifdef GP10X_ALLOC_BASE
    ; The model window is bounded by the firmware reservation and the kernel address range.
    %if GP10X_ALLOC_BASE < GP10X_VR_USER_BASE || GP10X_ALLOC_BASE >= GP10X_ALLOC_END || GP10X_ALLOC_END > 0x100000000
        %error "Invalid GP10X allocation window"
    %endif
    mov rcx,GP10X_ALLOC_END
    cmp rax,rcx
    cmova rax,rcx
    mov ecx,GP10X_ALLOC_BASE
%endif
    mov [m2_vram_limit],rax
    mov [m2_vram_base],rcx
    mov [m2_vram_cur],rcx
    mov qword [gp10x_win],-1
    mov qword [gp10x_vr_cur],GP10X_VR_CTRL_BASE
    lea rax,[gp10x_arena+0x41000]
    mov [gp10x_arena_cur],rax
    call gp10x_fb_flush_page
    mov eax,1
    ret
.bad:
    xor eax,eax
    ret

gp10x_stage_vrcheck:
    xor eax,eax
    cmp qword [gp10x_vr_cur],GP10X_VR_USER_BASE
    setbe al
    ret

gp10x_stage_acr:
    mov dword [gp10x_sub],0
    call gp10x_vpr_scrub
    call gp10x_acr_boot
    test eax,eax
    jnz .bd
    call gp10x_wpr_dump
    xor eax,eax
    jmp .out
.bd:
    call gp10x_sec2_initmsg
    test eax,eax
    jz .out
    ; The GR enable mask is supplied by the type zero TOP entry.
    xor edi,edi
    call gp10x_top_reset
    GP10X_NZ 0x0b,.out
    mov rdx,[gpu_bar0]
    or [rdx+GP10X_PMC_ENABLE],eax
    and eax,[rdx+GP10X_PMC_ENABLE]
    GP10X_NZ 0x0b,.out
    mov edi,GP10X_LSF_FECS
    call gp10x_acr_ls
    test eax,eax
    jz .out
    mov edi,GP10X_LSF_GPCCS
    call gp10x_acr_ls
.out:
    ret

driver_init_hw:
    push rbx
    push rbp
    push r12
    push r13
    push r14
    push r15
    GP10X_STAGE gp10x_stage_vram,1
    GP10X_STAGE gp10x_gmmu_init,2
    GP10X_STAGE gp10x_bar_init,3
    GP10X_STAGE gp10x_stage_vrcheck,4
    GP10X_STAGE gp10x_stage_acr,5
    GP10X_STAGE gp10x_gr_init,6
    GP10X_STAGE gp10x_chan_init,7
    GP10X_STAGE gp10x_submit_check,8
    say k_gp10x_ready
    mov eax,1
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbp
    pop rbx
    ret
