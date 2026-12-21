%macro GP10X_WAIT 3
    mov edi,%1
    mov esi,%2
    mov edx,%3
    xor ecx,ecx
    call gp10x_wait
%endmacro

%macro GP10X_WAIT_NE 3
    mov edi,%1
    mov esi,%2
    mov edx,%3
    mov ecx,1
    call gp10x_wait
%endmacro

%macro GP10X_WR 2
    mov edi,%1
    mov esi,%2
    call gp10x_wr
%endmacro

gp10x_rd:
    mov rax,[gpu_bar0]
    mov eax,[rax+rdi]
    ret

gp10x_wr:
    mov rax,[gpu_bar0]
    mov [rax+rdi],esi
    ret

gp10x_tsc:
    rdtsc
    shl rdx,32
    or rax,rdx
    ret

gp10x_wait:
    mov r8,[gpu_bar0]
    add r8,rdi
    mov r9d,edx
    mov r11d,GP10X_WAIT_TSC
    call gp10x_tsc
    mov r10,rax
.poll:
    mov eax,[r8]
    and eax,esi
    cmp eax,r9d
    sete al
    movzx eax,al
    xor eax,ecx
    jnz .ok
    pause
    call gp10x_tsc
    sub rax,r10
    cmp rax,r11
    jb .poll
    xor eax,eax
    ret
.ok:
    mov eax,1
    ret

gp10x_pramin:
    mov rax,rdi
    shr rax,16
    cmp rax,[gp10x_win]
    je .hit
    mov [gp10x_win],rax
    mov rcx,[gpu_bar0]
    mov [rcx+GP10X_PRAMIN_WIN],eax
    mov eax,[rcx+GP10X_PRAMIN_WIN]
.hit:
    mov rax,[gpu_bar0]
    mov ecx,edi
    and ecx,0xffff
    lea rax,[rax+rcx+GP10X_PRAMIN_DATA]
    ret

gp10x_vr32:
    call gp10x_pramin
    mov eax,[rax]
    ret

gp10x_vw32:
    call gp10x_pramin
    mov [rax],esi
    ret

gp10x_vw64:
    call gp10x_pramin
    mov [rax],esi
    shr rsi,32
    mov [rax+4],esi
    ret

gp10x_vzero:
    shr rdx,2
    mov r8,rdx
.lp:
    test r8,r8
    jz .done
    call gp10x_pramin
    mov dword [rax],0
    add rdi,4
    dec r8
    jmp .lp
.done:
    ret

gp10x_vcopy:
    shr rdx,2
    mov r8,rdx
.lp:
    test r8,r8
    jz .done
    call gp10x_pramin
    mov r9d,[rsi]
    mov [rax],r9d
    add rsi,4
    add rdi,4
    dec r8
    jmp .lp
.done:
    ret

gp10x_vread:
    shr rdx,2
    mov r8,rdx
.lp:
    test r8,r8
    jz .done
    call gp10x_pramin
    mov r9d,[rax]
    mov [rsi],r9d
    add rsi,4
    add rdi,4
    dec r8
    jmp .lp
.done:
    ret

gp10x_vr_alloc:
    mov rax,[gp10x_vr_cur]
    lea rcx,[rsi-1]
    add rax,rcx
    not rcx
    and rax,rcx
    lea rcx,[rax+rdi]
    mov [gp10x_vr_cur],rcx
    ret

gp10x_vr_page:
    mov edi,4096
    mov esi,4096
    call gp10x_vr_alloc
    push rax
    mov rdi,rax
    mov edx,4096
    call gp10x_vzero
    pop rax
    ret

%macro GP10X_WALK 2
    mov rbx,r13
    shr rbx,%1
    and ebx,%2
    lea rbx,[r12+rbx*8]
    mov rdi,rbx
    call gp10x_vr32
    test al,6
    jnz %%have
    call gp10x_vr_page
    mov r12,rax
    shr rax,4
    or rax,GP10X_PDE_VRAM
    mov rsi,rax
    mov rdi,rbx
    call gp10x_vw64
    jmp %%next
%%have:
    and eax,0xffffff00
    shl rax,4
    mov r12,rax
%%next:
%endmacro

gp10x_gmmu_pd0:
    push rbx
    push r12
    push r13
    mov r12,rdi
    mov r13,rsi
    GP10X_WALK 47,3
    GP10X_WALK 38,511
    GP10X_WALK 29,511
    mov rax,r12
    pop r13
    pop r12
    pop rbx
    ret

gp10x_pd0_slot:
    push rsi
    call gp10x_gmmu_pd0
    pop rsi
    shr rsi,21
    and esi,255
    shl esi,4
    add rax,rsi
    ret

gp10x_map_vram:
    push rbx
    push r12
    push r13
    push r14
    mov r12,rdi
    mov r13,rsi
    mov r14,rdx
    xor ebx,ebx
.lp:
    cmp rbx,r13
    jae .done
    mov rdi,r12
    lea rsi,[r14+rbx]
    call gp10x_pd0_slot
    mov rdi,rax
    mov rsi,rbx
    shr rsi,4
    or rsi,GP10X_PTE_VALID
    call gp10x_vw64
    add rbx,0x200000
    jmp .lp
.done:
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

gp10x_map_host:
    push rbx
    push rbp
    push r12
    push r13
    push r14
    push r15
    mov r12,rdi
    mov rbx,rsi
    lea r13,[rsi+rdx]
    xor ebp,ebp
.pg:
    cmp rbx,r13
    jae .ok
    mov rdi,rbx
    call translate_cpu
    cmp rax,rbx
    jne .bad
    ; The small page table is shared by all pages in the same 2 MiB slot.
    test rbp,rbp
    jz .walk
    test ebx,0x1fffff
    jnz .pte
.walk:
    mov rdi,r12
    mov rsi,rbx
    call gp10x_pd0_slot
    lea r15,[rax+8]
    mov rdi,r15
    call gp10x_vr32
%ifdef GP10X_MODEL_BASE
    ; A fresh model slot must be empty before a leaf table is allocated.
    cmp rbx,GP10X_MODEL_BASE
    jb .existing
    test eax,eax
    jnz .bad
.existing:
%endif
    test al,6
    jnz .have
    call gp10x_vr_page
    mov rbp,rax
    shr rax,4
    or rax,GP10X_PDE_VRAM
    mov rsi,rax
    mov rdi,r15
    call gp10x_vw64
    jmp .pte
.have:
    and eax,0xffffff00
    shl rax,4
    mov rbp,rax
.pte:
    mov rcx,rbx
    shr rcx,12
    and ecx,511
    lea rdi,[rbp+rcx*8]
    mov rsi,rbx
    shr rsi,4
    or rsi,GP10X_PTE_VALID|(GP10X_APER_SYS_COH<<1)|GP10X_PTE_VOL
    call gp10x_vw64
%ifdef GP10X_MODEL_BASE
    ; The first PTE in each model leaf and its directory entry are checked before submission.
    cmp rbx,GP10X_MODEL_BASE
    jb .advance
    test ebx,0x1fffff
    jnz .advance
    call gp10x_vr32
    mov rdx,rbx
    shr rdx,4
    or edx,GP10X_PTE_VALID|(GP10X_APER_SYS_COH<<1)|GP10X_PTE_VOL
    cmp eax,edx
    jne .bad
    mov rdi,r15
    call gp10x_vr32
    mov rdx,rbp
    shr rdx,4
    or edx,GP10X_PDE_VRAM
    cmp eax,edx
    jne .bad
.advance:
%endif
    add rbx,4096
    jmp .pg
.ok:
    mov eax,1
    jmp .out
.bad:
    xor eax,eax
.out:
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbp
    pop rbx
    ret

gp10x_mmu_flush:
    push rdi
    GP10X_WAIT_NE GP10X_MMU_CTRL,0x00ff0000,0
    pop rdi
    shr rdi,12
    shl edi,4
    mov esi,edi
    mov edi,GP10X_MMU_PDB
    call gp10x_wr
    GP10X_WR GP10X_MMU_PDB_HI,0
    GP10X_WR GP10X_MMU_TRIGGER,(0x80000000|GP10X_UNV_MMU_INVAL)
    GP10X_WAIT GP10X_MMU_CTRL,GP10X_UNV_MMU_BUSY,GP10X_UNV_MMU_BUSY
    ret

gp10x_inst_new:
    push rbx
    push r12
    mov r12,rdi
    call gp10x_vr_page
    mov rbx,rax
    lea rdi,[rbx+0x200]
    mov rsi,r12
    or rsi,0xc00
    call gp10x_vw64
    lea rdi,[rbx+0x208]
    mov rsi,0xffffffffffff
    call gp10x_vw64
    mov rax,rbx
    pop r12
    pop rbx
    ret

gp10x_vram_probe:
    mov edi,GP10X_FB_VIDMEM
    call gp10x_rd
    mov esi,eax
    mov ecx,eax
    and ecx,15
    add ecx,20
    mov edx,eax
    and edx,0x3f0
    shr edx,4
    shl rdx,cl
    mov rax,rdx
    test esi,0x40000000
    jz .done
    shr rdx,4
    sub rax,rdx
.done:
    ret

gp10x_gmmu_init:
    call gp10x_vr_page
    mov [gp10x_root_gr],rax
    call gp10x_vr_page
    mov [gp10x_root_bar],rax
    mov rdi,[gp10x_root_gr]
    mov rsi,[gp10x_vram_size]
    mov rdx,GP10X_VRAM_VA
    call gp10x_map_vram
    mov rdi,[gp10x_root_bar]
    mov esi,GP10X_VR_USER_BASE
    xor edx,edx
    call gp10x_map_vram
    mov rdi,[gp10x_root_gr]
    lea rsi,[gp10x_arena]
    mov edx,GP10X_HOST_ARENA_BYTES
    call gp10x_map_host
    test eax,eax
    jz .out
    mov rdi,[gp10x_root_gr]
    call gp10x_mmu_flush
    mov rdi,[gp10x_root_bar]
    call gp10x_mmu_flush
.out:
    ret

gp10x_fb_flush_page:
    call gp10x_vr_page
    mov rdx,[gpu_bar0]
%ifdef QWEN_TUNED
    ; The initial framebuffer configuration is recorded without changing the address remapper.
    mov eax,[rdx+0x100c14]
    mov [q8_fb_remap],eax
%endif
    mov eax,[rdx+0x100c80]
%ifdef QWEN_TUNED
    mov [q8_fb_mode],eax
    mov byte [q8_fb_sampled],1
%endif
    mov [rdx+0x1fac80],eax
    mov eax,[rdx+0x100cc4]
    mov [rdx+0x1facc4],eax
    mov eax,[rdx+0x100cc8]
    mov [rdx+0x1facc8],eax
    mov eax,[rdx+0x100ccc]
    mov [rdx+0x1faccc],eax
    lea rax,[gp10x_arena+0x40000]
    shr rax,8
    mov [rdx+0x100c10],eax
    ret

gp10x_bar_init:
    mov rdi,[gp10x_root_bar]
    call gp10x_inst_new
    shr rax,12
    or eax,0x80000000
    push rax
    or eax,0x40000000
    mov esi,eax
    mov edi,GP10X_BAR2_BLOCK
    call gp10x_wr
    pop rsi
    mov edi,GP10X_BAR1_BLOCK
    call gp10x_wr
    GP10X_WAIT GP10X_BAR_STATUS,GP10X_UNV_BAR_IDLE_MASK,0
    ret
