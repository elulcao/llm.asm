%macro GP10X_VW 2
    lea rdi,[r12+%1]
    mov esi,%2
    call gp10x_vw32
%endmacro

; Only copy engines assigned to the graphics runlist are enabled with GR.
gp10x_runl_enable:
    xor edi,edi
    call gp10x_top_reset
    test eax,eax
    jz .bad
    cmp r10d,-1
    je .bad
    mov [gp10x_gr_runl],r10d
    mov r11d,eax
    xor ecx,ecx
.next:
    call gp10x_top_next
    test eax,eax
    jz .enable
    cmp r10d,[gp10x_gr_runl]
    jne .next
    cmp r9d,0x13
    je .copy
    dec r9d
    cmp r9d,2
    ja .next
.copy:
    or r11d,eax
    jmp .next
.enable:
    mov [gp10x_runl_mask],r11d
    mov rdx,[gpu_bar0]
    mov eax,[rdx+GP10X_PMC_ENABLE]
    mov [gp10x_pmc_before],eax
    or eax,r11d
    mov [rdx+GP10X_PMC_ENABLE],eax
    mov eax,[rdx+GP10X_PMC_ENABLE]
    and eax,r11d
    cmp eax,r11d
    sete al
    movzx eax,al
    ret
.bad:
    xor eax,eax
    ret

gp10x_fifo_init:
    mov r8,[gpu_bar0]
    mov ecx,[r8+GP10X_FIFO_RUNQ_NR]
    and ecx,0xff
    test ecx,ecx
    jz .bad
    cmp ecx,32
    ja .bad
    mov eax,-1
    neg ecx
    add ecx,32
    shr eax,cl
    mov [r8+GP10X_FIFO_PBDMA_MASK],eax
    or dword [r8+GP10X_FIFO_MISC],0xbfffffff
    lea rdx,[r8+0x40000]
.queue:
    ; The GP100 FIFO uses the GK208 setup for each enabled PBDMA.
    and dword [rdx+0x13c],0xeffffeff
    mov dword [rdx+0x108],-1
    mov dword [rdx+0x10c],0xfffffeff
    mov dword [rdx+0x148],-1
    mov dword [rdx+0x14c],-1
    mov dword [rdx+0x12c],1000000
    add rdx,0x2000
    shr eax,1
    jnz .queue
    mov eax,1
    ret
.bad:
    xor eax,eax
    ret

gp10x_chan_init:
    push rbx
    push r12
    push r13
    call gp10x_runl_enable
    GP10X_NZ 0x7e,.out
    call gp10x_fifo_init
    GP10X_NZ 0x7d,.out
    call gp10x_vr_page
    mov [gp10x_userd],rax
    shr rax,12
    or eax,0x10000000
    mov esi,eax
    mov edi,GP10X_FIFO_USERD
    call gp10x_wr
    GP10X_WR GP10X_FIFO_INTR,-1
    GP10X_WR GP10X_FIFO_INTR_EN,0x7fffffff
    mov rdi,[gp10x_root_gr]
    call gp10x_inst_new
    mov r12,rax
    mov [gp10x_gr_inst],rax
    mov rax,[gp10x_userd]
    lea rdi,[r12+0x08]
    mov esi,eax
    call gp10x_vw32
    GP10X_VW 0x0c,0
    GP10X_VW 0x10,0xface
    GP10X_VW 0x30,0xfffff902
    lea rax,[gp10x_arena]
    mov r13,rax
    lea rdi,[r12+0x48]
    mov esi,eax
    call gp10x_vw32
    shr r13,32
    or r13d,(9<<16)
    lea rdi,[r12+0x4c]
    mov esi,r13d
    call gp10x_vw32
    GP10X_VW 0x84,0x20400000
    GP10X_VW 0x9c,0x100
    GP10X_VW 0x94,(0x30000000|GP10X_UNV_DEVM)
    GP10X_VW 0xac,0x1f
    GP10X_VW 0xb8,0xf8000000
    GP10X_VW 0xe4,0
    GP10X_VW 0xe8,GP10X_CHID
    GP10X_VW 0xf8,0x10003080
    GP10X_VW 0xfc,0x10000010
    GP10X_WR 0x404170,0x12
    GP10X_WAIT 0x404170,0x10,0
    GP10X_NZ 0x71,.out
    GP10X_WR 0x409614,0x70
    call gp10x_udelay
    GP10X_MASK 0x409614,0x700,0x700
    call gp10x_udelay
    mov edi,0x409614
    call gp10x_rd
    GP10X_WR 0x404170,0x10
    GP10X_WAIT 0x404170,0x10,0
    GP10X_NZ 0x72,.out
    GP10X_WR 0x40802c,1
    mov rax,[gp10x_gr_ctx_size]
    add rax,GP10X_GR_CB_RESERVED+4095
    and rax,-4096
    mov rdi,rax
    mov esi,4096
    call gp10x_vr_alloc
    mov [gp10x_gr_ctx_base],rax
    mov rdi,rax
    mov rdx,[gp10x_gr_ctx_size]
    add rdx,GP10X_GR_CB_RESERVED
    call gp10x_vzero
    mov rbx,GP10X_VRAM_VA+GP10X_GR_CB_RESERVED
    add rbx,[gp10x_gr_ctx_base]
    lea rdi,[r12+0x210]
    mov esi,ebx
    or esi,4
    call gp10x_vw32
    shr rbx,32
    lea rdi,[r12+0x214]
    mov esi,ebx
    call gp10x_vw32
    mov rax,r12
    shr rax,12
    mov r13d,eax
    mov edi,r13d
    or edi,0x80000000
    mov esi,3
    mov edx,0x10
    mov ecx,0x20
    call gp10x_fecs_ack
    GP10X_NZ 0x73,.out
    mov rdi,[gp10x_gr_ctx_base]
    add rdi,0x1c
    mov esi,1
    call gp10x_vw32
    call gp10x_gr_main
    test eax,eax
    jz .out
    mov edi,r13d
    or edi,0x80000000
    mov esi,9
    mov edx,1
    mov ecx,2
    call gp10x_fecs_ack
    GP10X_NZ 0x75,.out
    call gp10x_chan_publish
    GP10X_NZ 0x76,.out
.out:
    pop r13
    pop r12
    pop rbx
    ret

; The saved context is released before the channel is made runnable.
gp10x_chan_publish:
    push rbx
    GP10X_MASK 0x409b00,0x80000000,0
    mov eax,r13d
    or eax,0x80000000
    mov esi,eax
    mov edi,GP10X_CHAN_BIND+GP10X_CHID*8
    call gp10x_wr
    GP10X_MASK GP10X_CHAN_BIND+GP10X_CHID*8+4,0x400,0x400
    call gp10x_vr_page
    mov rbx,rax
    ; A single channel is scheduled in hardware group zero on GP106.
    mov rdi,rax
    mov esi,(1<<26)|(128<<18)|(3<<14)|0x2000
    call gp10x_vw64
    lea rdi,[rbx+8]
    mov esi,GP10X_CHID
    call gp10x_vw32
    lea rdi,[rbx+12]
    mov esi,r13d
    call gp10x_vw32
    mov rsi,rbx
    shr rsi,12
    mov edi,GP10X_FIFO_RUNL_BASE
    call gp10x_wr
    mov esi,[gp10x_gr_runl]
    shl esi,20
    or esi,2
    mov edi,GP10X_FIFO_RUNL_SUBMIT
    call gp10x_wr
    mov edi,[gp10x_gr_runl]
    lea edi,[rdi*8+0x2284]
    mov esi,GP10X_UNV_RUNL_PENDING
    xor edx,edx
    xor ecx,ecx
    call gp10x_wait
    pop rbx
    ret

driver_alloc:
    test esi,2
    jz .vram
    mov rax,[gp10x_arena_cur]
    add rax,255
    and rax,-256
    lea rdx,[rax+rdi]
    lea rcx,[gp10x_arena+GP10X_HOST_ARENA_BYTES]
    cmp rdx,rcx
    ja .fail
    mov [gp10x_arena_cur],rdx
    ret
.vram:
    mov rax,[m2_vram_cur]
    add rax,255
    and rax,-256
    lea rdx,[rax+rdi]
    cmp rdx,[m2_vram_limit]
    ja .fail
    mov [m2_vram_cur],rdx
    mov rcx,GP10X_VRAM_VA
    add rax,rcx
    ret
.fail:
    xor eax,eax
    ret

driver_dma_copy:
    mov rax,GP10X_VRAM_VA
    cmp rdi,rax
    jae .dvram
    cmp rsi,rax
    jae .rd
    mov rcx,rdx
    cld
    rep movsb
    jmp .ok
.dvram:
    cmp rsi,rax
    jae .fail
    test edx,3
    jnz .fail
    sub rdi,rax
    call gp10x_vcopy
    jmp .ok
.rd:
    test edx,3
    jnz .fail
    sub rsi,rax
    xchg rdi,rsi
    call gp10x_vread
.ok:
    mov eax,1
    ret
.fail:
    xor eax,eax
    ret

driver_submit_compute:
    mov rax,[gp10x_gpfifo_put]
    mov ecx,eax
    and ecx,511
    lea r8,[gp10x_arena+rcx*8]
    mov rdx,rdi
    and rdx,-4
    mov [r8],edx
    mov rdx,rdi
    shr rdx,32
    and edx,0xff
    shl esi,10
    or edx,esi
    mov [r8+4],edx
    inc rax
    mov [gp10x_gpfifo_put],rax
    and eax,511
    mfence
    mov rcx,[gpu_bar1]
    add rcx,[gp10x_userd]
    mov [rcx+GP10X_USERD_GPPUT],eax
    sfence
    ret

; NOP GP entry; GPGet must reach GPPut without a doorbell (Pascal pre-Volta path)
gp10x_submit_check:
    xor edi,edi
    xor esi,esi
    call driver_submit_compute
    mov r8,[gpu_bar1]
    add r8,[gp10x_userd]
    mov r9d,[gp10x_gpfifo_put]
    and r9d,511
    mov r11d,GP10X_WAIT_TSC
    call gp10x_tsc
    mov r10,rax
.lp:
    mov eax,[r8+GP10X_USERD_GPGET]
    cmp eax,r9d
    je .ok
    pause
    call gp10x_tsc
    sub rax,r10
    cmp rax,r11
    jb .lp
    mov dword [gp10x_sub],0x81
    xor eax,eax
    ret
.ok:
    mov eax,1
    ret

driver_wait_u64:
    mov r8,rdi
    mov r9,rsi
    mov r11d,GP10X_WAIT_TSC
    call gp10x_tsc
    mov r10,rax
.lp:
    mov rax,[r8]
    cmp rax,r9
    jae .ok
    pause
    call gp10x_tsc
    sub rax,r10
    cmp rax,r11
    jb .lp
    xor eax,eax
    ret
.ok:
    mov eax,1
    ret

gp10x_qmd_set:
    mov r10d,ecx
    mov ecx,edx
    mov r9,1
    shl r9,cl
    dec r9
    mov eax,esi
    shr eax,5
    and esi,31
    mov ecx,esi
    and r10d,r9d
    shl r10d,cl
    shl r9d,cl
    not r9d
    and [rdi+rax*4],r9d
    or [rdi+rax*4],r10d
    ret

%macro GP10X_QMD 3
    mov esi,%1
    mov edx,%2-%1+1
    mov ecx,%3
    call gp10x_qmd_set
%endmacro

driver_fill_launch:
    push rbx
    push rbp
    push r12
    push r13
    push r14
    push r15
    mov rbx,rdi
    mov r12,rsi
    mov r13,rcx
    mov r14d,r8d
    mov r15d,r9d
    mov rbp,r10
    mov ecx,64
    xor eax,eax
    cld
    rep stosd
    mov rdi,rbx
    GP10X_QMD 580,583,2
    GP10X_QMD 576,579,1
    mov [rbx+GP10X_QMD_PROG_DW*4],r12d
    mov dword [rbx+12*4],1
    mov dword [rbx+13*4],1
    mov dword [rbx+14*4],1
    GP10X_QMD 592,607,1
    GP10X_QMD 608,623,1
    GP10X_QMD 624,639,1
    GP10X_QMD 544,561,r15d
    GP10X_QMD 984,991,r14d
    GP10X_QMD 955,959,1
    GP10X_QMD 1016,1023,GP10X_UNV_SASS_VERSION
    GP10X_QMD 640,640,1
    GP10X_QMD 1024,1055,r13d
    mov rax,r13
    shr rax,32
    GP10X_QMD 1056,1072,eax
    GP10X_QMD 1075,1087,(GP10X_UNV_CBUF0_BYTES>>4)
    mov rax,GP10X_UNV_SHARED_WIN
    mov [rbp+0x18],rax
    mov rax,GP10X_UNV_LOCAL_WIN
    mov [rbp+0x20],rax
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbp
    pop rbx
    ret

driver_query_telemetry:
    mov rax,[gpu_bar0]
    mov eax,[rax+GP10X_THERM_TSENSOR]
    test eax,0x20000000
    jz .p
    and eax,0x1fff8
    shr eax,8
    mov [hud_temp_c],eax
.p:
    mov dword [hud_pstate_num],0
    ret
