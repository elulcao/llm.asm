; The production WPR builder is exercised against memory backed registers on Linux.
bits 64
default rel
global _start
%macro say 1
    ud2
%endmacro
%imacro reserve_align 1
    resb (%1 - ($-$$) % %1) % %1
%endmacro

section .text
hex:
nl:
puts:
    ud2
translate_cpu:
    mov rax,rdi
    ret
%define GP10X_MODEL_BASE 0x4000000
%include "drivers/nvidia_gp10x/gp10x.inc"

%include "drivers/nvidia_gp10x/gp10x_compute.inc"

_start:
    cld
    lea rax,[bar]
    mov [gpu_bar0],rax
    mov dword [rax+GP10X_FB_VIDMEM],0x188
    call gp10x_stage_vram
    test eax,eax
    jz .fail
    mov rax,[gp10x_wpr]
    cmp [m2_vram_limit],rax
    ja .fail
    call gp10x_wpr_build
    test eax,eax
    jz .fail
    lea r15,[bar+GP10X_FLCN_SEC2]
    ; The photographed halt state selects the alias before the mock message is parsed.
    mov dword [r15+0x100],0x50
    mov dword [r15+0x008],0x40
    mov dword [r15+0xa30],32
    call gp10x_sec2_initmsg
    cmp dword [gp10x_sub],0x0a
    jne .fail
    cmp dword [r15+0x004],0x10
    jne .fail
    cmp dword [r15+0x014],-1
    jne .fail
    cmp dword [r15+0x130],2
    jne .fail
    cmp dword [r15+0x100],0x50
    jne .fail
    mov edi,GP10X_FLCN_FECS
    call gp10x_flcn_start
    cmp dword [bar+GP10X_FLCN_FECS+0x100],2
    jne .fail
    cmp dword [bar+GP10X_FLCN_FECS+0x130],0
    jne .fail
    mov dword [r15+0x1c0],0
    lea rsi,[gp10x_cmd]
    mov dword [rsi],0x12345678
    mov edx,4
    mov ecx,0x01000080
    call gp10x_dmem_put
    cmp dword [r15+0xac0],0x01000080
    jne .fail
    cmp dword [r15+0xac4],0x12345678
    jne .fail
    cmp dword [r15+0x1c0],0
    jne .fail
    lea rdi,[gp10x_msg]
    mov edx,4
    mov ecx,0x01000080
    call gp10x_dmem_get
    cmp dword [r15+0xac0],0x02000080
    jne .fail
    cmp dword [gp10x_msg],0x12345678
    jne .fail
    ; GP106 layout overrides are checked against the shipped noncontext table.
    lea rsi,[gp10x_fw_sw_nonctx]
    mov ecx,(gp10x_fw_sw_nonctx_end-gp10x_fw_sw_nonctx)/8
    call gp10x_gr_mmio
    mov dword [bar+0x409604],2
    mov dword [bar+0x502608],5
    mov dword [bar+0x50a608],5
    mov dword [bar+0x500c50],7
    mov dword [bar+0x508c50],7
    mov dword [bar+0x12006c],6
    mov dword [bar+0x100800],6
    mov dword [bar+0x100804],2
    mov dword [bar+0x408958],0x34
    call gp10x_gr_layout
    cmp eax,1
    jne .fail
    cmp dword [bar+0x503018],1
    jne .fail
    cmp dword [bar+0x418980],0x33221100
    jne .fail
    cmp dword [bar+0x418984],0x44
    jne .fail
    cmp dword [bar+0x418988],0
    jne .fail
    cmp dword [bar+0x500910],0x4000a
    jne .fail
    cmp dword [bar+0x508914],0x605
    jne .fail
    cmp dword [bar+0x500918],0xccccd
    jne .fail
    cmp dword [bar+0x41bfd4],0xccccd
    jne .fail
    cmp dword [bar+0x4188ac],6
    jne .fail
    cmp dword [bar+0x41833c],2
    jne .fail
    cmp dword [bar+0x408958],0x36
    jne .fail
    cmp dword [bar+0x4181d0],0x77
    jne .fail
    ; Unrelated status bits are ignored and simultaneous errors take priority.
    mov r12d,0x30
    mov ebx,0x10
    mov eax,0x11
    call gp10x_fecs_result
    cmp eax,1
    jne .fail
    mov eax,0x30
    call gp10x_fecs_result
    test eax,eax
    jnz .fail
    mov r12d,3
    mov ebx,1
    mov eax,0x12
    call gp10x_fecs_result
    test eax,eax
    jnz .fail
    ; A missing GR runlist must leave PMC unchanged.
    mov dword [bar+GP10X_PMC_ENABLE],0x40001000
    mov dword [bar+0x22700],0x80000006|(12<<9)
    mov dword [bar+0x22704],3
    call gp10x_runl_enable
    test eax,eax
    jnz .fail
    cmp dword [bar+GP10X_PMC_ENABLE],0x40001000
    jne .fail
    ; Only the CE on GR runlist three is selected, even when it precedes GR.
    mov dword [bar+0x22700],0x80000016|(3<<21)|(7<<9)
    mov dword [bar+0x22704],(0x13<<2)|3
    mov dword [bar+0x22708],0x80000016|(2<<21)|(8<<9)
    mov dword [bar+0x2270c],(0x13<<2)|3
    mov dword [bar+0x22710],0x80000016|(3<<21)|(12<<9)
    mov dword [bar+0x22714],3
    mov dword [bar+0x22718],0x80000016|(3<<21)|(14<<9)
    mov dword [bar+0x2271c],(0xd<<2)|3
    call gp10x_runl_enable
    cmp eax,1
    jne .fail
    cmp dword [gp10x_gr_runl],3
    jne .fail
    cmp dword [bar+GP10X_PMC_ENABLE],0x40001080
    jne .fail
    mov edi,0xd
    call gp10x_top_reset
    cmp eax,0x4000
    jne .fail
    ; Only the reported queues are enabled and configured.
    mov dword [bar+GP10X_FIFO_RUNQ_NR],0x102
    mov dword [bar+0x4013c],-1
    mov dword [bar+0x4412c],0xfeed
    call gp10x_fifo_init
    cmp eax,1
    jne .fail
    cmp dword [bar+GP10X_FIFO_PBDMA_MASK],3
    jne .fail
    cmp dword [bar+0x4013c],0xeffffeff
    jne .fail
    cmp dword [bar+0x4210c],0xfffffeff
    jne .fail
    cmp dword [bar+0x4214c],-1
    jne .fail
    cmp dword [bar+0x4212c],1000000
    jne .fail
    cmp dword [bar+0x4412c],0xfeed
    jne .fail
    ; The current pointer and channel control must retain unrelated bits.
    mov dword [bar+0x409b00],0x80001234
    mov dword [bar+GP10X_CHAN_BIND+4],0x10000
    mov qword [gp10x_vr_cur],0x3000
    mov r13d,0x1234
    call gp10x_chan_publish
    cmp eax,1
    jne .fail
    cmp qword [gp10x_vr_cur],0x4000
    jne .fail
    cmp dword [bar+0x409b00],0x1234
    jne .fail
    cmp dword [bar+GP10X_CHAN_BIND],0x80001234
    jne .fail
    cmp dword [bar+GP10X_CHAN_BIND+4],0x10400
    jne .fail
    cmp dword [bar+GP10X_PRAMIN_DATA+0x3000],0x0600e000
    jne .fail
    cmp dword [bar+GP10X_PRAMIN_DATA+0x3004],0
    jne .fail
    cmp dword [bar+GP10X_PRAMIN_DATA+0x3008],GP10X_CHID
    jne .fail
    cmp dword [bar+GP10X_PRAMIN_DATA+0x300c],0x1234
    jne .fail
    cmp dword [bar+GP10X_FIFO_RUNL_BASE],3
    jne .fail
    cmp dword [bar+GP10X_FIFO_RUNL_SUBMIT],0x300002
    jne .fail
    call gp10x_add_prepare
    mov rbx,rax
    lea rax,[gp10x_arena+0x41000]
    cmp rbx,rax
    jne .fail
    lea rdi,[rbx+ADD_QMD]
    cmp dword [rdi+8*4],ebx
    jne .fail
    cmp dword [rdi+18*4],0x10021
    jne .fail
    cmp dword [rdi+19*4],0x10001
    jne .fail
    bt dword [rdi+4*4],10
    jnc .fail
    bt dword [rdi+11*4],14
    jnc .fail
    lea rax,[rbx+ADD_DONE]
    cmp [rdi+23*4],eax
    jne .fail
    cmp dword [rdi+24*4],0x80000000
    jne .fail
    cmp dword [rdi+25*4],1
    jne .fail
    lea rax,[rbx+ADD_CBUF]
    cmp [rdi+32*4],eax
    jne .fail
    lea rcx,[rbx+ADD_RESULT]
    cmp [rax+0x140],rcx
    jne .fail
    mov edx,[rax+0x148]
    add edx,[rax+0x14c]
    cmp edx,42
    jne .fail
    lea rsi,[rbx+ADD_PUSH]
    cmp dword [rsi],0x20012000
    jne .fail
    cmp dword [rsi+4],0xc1c0
    jne .fail
    shr rdi,8
    cmp [rsi+40],edi
    jne .fail
    cmp dword [rsi+44],0x200120af
    jne .fail
    cmp dword [rsi+48],3
    jne .fail
    mov [rcx],edx
    call gp10x_add_passed
    test eax,eax
    jnz .fail
    mov qword [rbx+ADD_DONE],1
    call gp10x_add_passed
    test eax,eax
    jz .fail
    dec dword [rbx+ADD_RESULT]
    call gp10x_add_passed
    test eax,eax
    jnz .fail
    call gp10x_vector_prepare
    test rax,rax
    jz .fail
    mov rbx,rax
    cmp qword [rbx+ADD_DONE],0
    jne .fail
    cmp dword [rbx+ADD_QMD+12*4],4
    jne .fail
    cmp dword [rbx+ADD_QMD+18*4],0x400021
    jne .fail
    cmp dword [rbx+ADD_PUSH],0x20012000
    jne .fail
    lea rdx,[rbx+ADD_QMD]
    shr rdx,8
    cmp [rbx+ADD_PUSH+40],edx
    jne .fail
    lea rdx,[rbx+ADD_DONE]
    cmp [rbx+ADD_QMD+23*4],edx
    jne .fail
    cmp [rbx+ADD_QMD+8*4],ebx
    jne .fail
    lea rdi,[rbx+VEC_A]
    cmp [rbx+ADD_CBUF+0x140],rdi
    jne .fail
    lea rdi,[rbx+VEC_B]
    cmp [rbx+ADD_CBUF+0x148],rdi
    jne .fail
    lea rdi,[rbx+VEC_OUT]
    cmp [rbx+ADD_CBUF+0x150],rdi
    jne .fail
    lea rsi,[gp10x_vector_code]
    mov rdi,rbx
    mov ecx,160
    repe cmpsb
    jne .fail
    xor ecx,ecx
.vector_fill:
    cmp dword [rbx+VEC_OUT+rcx*4],-1
    jne .fail
    lea edx,[rcx+3]
    imul edx,ecx
    add edx,42
    mov [rbx+VEC_OUT+rcx*4],edx
    inc ecx
    cmp ecx,256
    jb .vector_fill
    call gp10x_vector_check
    cmp ecx,256
    jne .fail
    dec dword [rbx+VEC_OUT+255*4]
    call gp10x_vector_check
    cmp ecx,255
    jne .fail
    cmp edx,65832
    jne .fail
    dec dword [rbx+VEC_OUT+64*4]
    call gp10x_vector_check
    cmp ecx,64
    jne .fail
    call gp10x_matrix_prepare
    test rax,rax
    jz .fail
    mov rbx,rax
    cmp qword [rbx+ADD_DONE],0
    jne .fail
    cmp dword [rbx+ADD_QMD+12*4],16
    jne .fail
    cmp dword [rbx+ADD_QMD+18*4],0x100021
    jne .fail
    cmp byte [rbx+ADD_QMD+123],16
    jne .fail
    lea rsi,[gp10x_matrix_code]
    mov rdi,rbx
    mov ecx,640
    repe cmpsb
    jne .fail
    call gp10x_matrix_check
    test ecx,ecx
    jnz .fail
    cmp edx,__float32__(434.28125)
    jne .fail
    ; The product of the identity matrix and B must equal B at every index.
    lea rdi,[rbx+VEC_A]
    xor eax,eax
    mov ecx,256
    rep stosd
    xor ecx,ecx
.diagonal:
    mov dword [rbx+VEC_A+rcx*4],__float32__(1.0)
    add ecx,17
    cmp ecx,256
    jb .diagonal
    lea rsi,[rbx+VEC_B]
    lea rdi,[rbx+VEC_OUT]
    mov ecx,256
    rep movsd
    call gp10x_matrix_check
    cmp ecx,256
    jne .fail
    xor dword [rbx+VEC_OUT+255*4],1
    call gp10x_matrix_check
    cmp ecx,255
    jne .fail
    cmp edx,[rbx+VEC_B+255*4]
    jne .fail
    call gp10x_tiled_prepare
    test rax,rax
    jz .fail
    mov rbx,rax
    cmp qword [rbx+ADD_DONE],0
    jne .fail
    cmp dword [rbx+ADD_QMD+12*4],4
    jne .fail
    cmp dword [rbx+ADD_QMD+17*4],512
    jne .fail
    cmp dword [rbx+ADD_QMD+18*4],0x400021
    jne .fail
    cmp byte [rbx+ADD_QMD+123],16
    jne .fail
    test byte [rbx+ADD_QMD+119],8
    jz .fail
    lea rsi,[gp10x_tiled_code]
    mov rdi,rbx
    mov ecx,gp10x_tiled_end-gp10x_tiled_code
    repe cmpsb
    jne .fail
    call gp10x_matrix_check
    test ecx,ecx
    jnz .fail
    cmp edx,__float32__(434.28125)
    jne .fail
    %macro TEST_ELEMENTWISE 2
        call gp10x_%{1}_prepare
        test rax,rax
        jz .fail
        mov rbx,rax
        cmp dword [rbx+ADD_QMD+17*4],0
        jne .fail
        lea rsi,[gp10x_%{1}_code]
        mov rdi,rbx
        mov ecx,160
        repe cmpsb
        jne .fail
        xor ecx,ecx
    .%{1}_fill:
        cmp dword [rbx+VEC_OUT+rcx*4],-1
        jne .fail
        movups xmm0,[rbx+VEC_A+rcx*4]
        %2 xmm0,[rbx+VEC_B+rcx*4]
        movups [rbx+VEC_OUT+rcx*4],xmm0
        add ecx,4
        cmp ecx,256
        jb .%{1}_fill
        call gp10x_%{1}_check
        cmp ecx,256
        jne .fail
        xor dword [rbx+VEC_OUT+255*4],1
        call gp10x_%{1}_check
        cmp ecx,255
        jne .fail
    %endmacro
    TEST_ELEMENTWISE residual,addps
    TEST_ELEMENTWISE gate,mulps
    ; Two adjacent model leaves are mapped within one emulated PRAMIN window.
    mov qword [gp10x_vr_cur],GP10X_VR_CTRL_BASE
    call gp10x_vr_page
    mov [gp10x_root_gr],rax
    mov rdi,rax
    mov esi,0x11a00000
    mov edx,0x201000
    call gp10x_map_host
    test eax,eax
    jz .fail
    ; The PTE for the first QKV projection must reference its system RAM page.
    mov rdi,[gp10x_root_gr]
    mov esi,0x11a2f4c0
    call gp10x_pd0_slot
    lea rdi,[rax+8]
    call gp10x_vr32
    and eax,0xffffff00
    shl rax,4
    lea rdi,[rax+0x2f*8]
    call gp10x_vr32
    cmp eax,(0x11a2f000 >> 4) | GP10X_PTE_VALID | (GP10X_APER_SYS_COH << 1) | GP10X_PTE_VOL
    jne .fail
    mov rdi,[gp10x_root_gr]
    mov esi,0x11a00000
    mov edx,4096
    call gp10x_map_host
    test eax,eax
    jnz .fail
    lea rsi,[gp10x_wpr]
    mov edx,8
    call write_all
    lea rsi,[gp10x_arena+GP10X_WPR_STAGE_OFF]
    mov edx,GP10X_WPR_HALF
    call write_all
    xor edi,edi
    jmp exit_test
.fail:
    mov edi,1
exit_test:
    mov eax,60
    syscall
write_all:
    mov edi,1
    mov eax,1
    syscall
    test rax,rax
    jle _start.fail
    add rsi,rax
    sub rdx,rax
    jnz write_all
    ret

section .rodata
%include "drivers/nvidia_gp10x/gp10x_data.inc"
section .bss align=4096
bar: resb 0x801000
gpu_bar0: resq 1
gpu_bar1: resq 1
m1_usable_fb: resq 1
m2_vram_limit: resq 1
m2_vram_base: resq 1
m2_vram_cur: resq 1
hud_temp_c: resd 1
hud_pstate_num: resd 1
%include "drivers/nvidia_gp10x/gp10x_state.inc"
