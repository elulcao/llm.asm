%macro GP10X_MASK 3
    mov edi,%1
    mov esi,%2
    mov edx,%3
    call gp10x_gr_mask
%endmacro

; edi=off, esi=mask, edx=val; returns the previous value in eax
gp10x_gr_mask:
    mov rax,[gpu_bar0]
    mov ecx,[rax+rdi]
    mov r8d,esi
    not r8d
    and r8d,ecx
    or r8d,edx
    mov [rax+rdi],r8d
    mov eax,ecx
    ret

; Firmware defaults are replaced with the active GP104 family topology before GR is enabled.
gp10x_gr_layout:
    push rbx
    push r12
    push r13
    mov rbx,[gpu_bar0]
    mov r13d,[rbx+0x409604]
    and r13d,0x1f
    mov [gp10x_gr_gpc_nr],r13d
    mov eax,[rbx+0x12006c]
    and eax,0xf
    mov [gp10x_gr_rop_nr],eax
    cmp r13d,6
    ja .bad
    xor r10d,r10d
    mov dword [gp10x_gr_tpc_total],0
    xor r12d,r12d
.gpc:
    cmp r12d,r13d
    jae .tiles
    mov edx,r12d
    shl edx,15
    lea rsi,[rbx+rdx+0x500000]
    mov eax,[rsi+0x2608]
    lea rdi,[gp10x_gr_tpc_nr]
    mov [rdi+r12],al
    movzx r9d,al
    add [gp10x_gr_tpc_total],r9d
    cmp r9d,5
    ja .bad
    mov r9d,[rsi+0xc50]
    and r9d,0xf
    lea ecx,[r12*4]
    shl r9d,cl
    or r10d,r9d
    inc r12d
    jmp .gpc
.tiles:
    cmp dword [gp10x_gr_tpc_total],0
    je .bad
    mov r12d,r10d
    call gp10x_gr_topo
    mov dword [rbx+0x503018],1
    ; Each tile stores its local bank index in a four bit field.
    push 0
    lea rsi,[gp10x_gr_tile]
    xor r8d,r8d
    xor r9d,r9d
.word:
    xor eax,eax
    xor ecx,ecx
.bank:
    cmp r8d,[gp10x_gr_tpc_total]
    jae .write
    movzx edx,byte [rsi+r8]
    movzx edi,byte [rsp+rdx]
    inc byte [rsp+rdx]
    shl edi,cl
    or eax,edi
    inc r8d
    add ecx,4
    cmp ecx,32
    jb .bank
.write:
    mov [rbx+r9*4+0x418980],eax
    inc r9d
    cmp r9d,4
    jb .word
    add rsp,8
    mov ecx,[gp10x_gr_tpc_total]
    lea eax,[rcx+0x7fffff]
    xor edx,edx
    div ecx
    or ecx,0x40000
    lea rsi,[rbx+0x500000]
    lea rdi,[gp10x_gr_tpc_nr]
    xor edx,edx
.unit:
    mov r8d,[gp10x_gr_row_off]
    shl r8d,8
    mov r8b,[rdi+rdx]
    mov [rsi+0x914],r8d
    mov [rsi+0x910],ecx
    mov [rsi+0x918],eax
    add rsi,0x8000
    inc edx
    cmp edx,r13d
    jb .unit
    mov [rbx+0x41bfd4],eax
    mov eax,[rbx+0x100800]
    mov [rbx+0x4188ac],eax
    mov eax,[rbx+0x100804]
    mov [rbx+0x41833c],eax
    GP10X_MASK 0x408850,0xf,[gp10x_gr_rop_nr]
    GP10X_MASK 0x408958,0xf,[gp10x_gr_rop_nr]
    mov [rbx+0x4181d0],r12d
    mov eax,1
    jmp .out
.bad:
    xor eax,eax
.out:
    pop r13
    pop r12
    pop rbx
    ret

; roughly 10 us from BAR0 reads
gp10x_udelay:
    mov rax,[gpu_bar0]
    mov ecx,64
.l:
    mov edx,[rax]
    dec ecx
    jnz .l
    ret

; gf100_gr_oneinit_sm_id and gf100_gr_oneinit_tiles from the captured TPC and PPC topology
gp10x_gr_topo:
    push rbx
    push r12
    push r13
    push r14
    push r15
    mov r14d,[gp10x_gr_gpc_nr]
    lea rbx,[gp10x_gr_tpc_nr]
    xor ecx,ecx
    xor r12d,r12d
.mx:
    cmp r12d,r14d
    jae .mxd
    movzx eax,byte [rbx+r12]
    cmp eax,ecx
    cmova ecx,eax
    inc r12d
    jmp .mx
.mxd:
    mov [gp10x_gr_tpc_max],ecx
    lea r8,[gp10x_gr_sm_gpc]
    lea r9,[gp10x_gr_sm_tpc]
    xor r10d,r10d
    xor r11d,r11d
.st:
    cmp r11d,[gp10x_gr_tpc_max]
    jae .std
    xor r12d,r12d
.sg:
    cmp r12d,r14d
    jae .sgd
    movzx eax,byte [rbx+r12]
    cmp r11d,eax
    jae .sn
    mov [r8+r10],r12b
    mov [r9+r10],r11b
    inc r10d
.sn:
    inc r12d
    jmp .sg
.sgd:
    inc r11d
    jmp .st
.std:
    mov [gp10x_gr_sm_nr],r10d
    mov eax,[gp10x_gr_tpc_total]
    lea rsi,[.ro]
.rl:
    movzx ecx,byte [rsi]
    test ecx,ecx
    jz .rdef
    cmp ecx,eax
    je .rfound
    add rsi,2
    jmp .rl
.rfound:
    movzx edx,byte [rsi+1]
    jmp .rset
.rdef:
    lea rsi,[.pr]
.pl:
    movzx ecx,byte [rsi]
    test ecx,ecx
    jz .pdef
    mov r9d,eax
    xor edx,edx
    div ecx
    mov eax,r9d
    test edx,edx
    jnz .pfound
    inc rsi
    jmp .pl
.pfound:
    mov edx,ecx
    jmp .rset
.pdef:
    mov edx,3
.rset:
    mov [gp10x_gr_row_off],edx
    lea rdi,[gp10x_gr_gpc_map]
    xor eax,eax
.gm:
    cmp eax,r14d
    jae .sort
    mov [rdi+rax],al
    inc eax
    jmp .gm
.sort:
    mov r8d,1
    xor eax,eax
    lea ecx,[r14-1]
.so:
    cmp eax,ecx
    jge .sod
    movzx r9d,byte [rdi+rax]
    movzx r10d,byte [rdi+rax+1]
    movzx edx,byte [rbx+r10]
    movzx esi,byte [rbx+r9]
    cmp edx,esi
    jbe .sk
    mov [rdi+rax],r10b
    mov [rdi+rax+1],r9b
    xor r8d,r8d
.sk:
    inc eax
    jmp .so
.sod:
    test r8d,r8d
    jz .sort
    mov eax,r14d
    imul eax,[gp10x_gr_tpc_max]
    mov r15d,1
    test al,1
    jz .m1
    mov r15d,2
.m1:
    imul eax,r15d
    mov r13d,eax
    shr eax,1
    mov esi,eax
    lea r8,[gp10x_gr_tl_frac]
    lea r9,[gp10x_gr_tl_run]
    xor r12d,r12d
.ie:
    cmp r12d,r14d
    jae .ied
    movzx eax,byte [rdi+r12]
    movzx eax,byte [rbx+rax]
    imul eax,r14d
    imul eax,r15d
    mov [r8+r12*4],eax
    mov edx,r12d
    imul edx,[gp10x_gr_tpc_max]
    imul edx,r15d
    sub edx,esi
    add eax,edx
    mov [r9+r12*4],eax
    inc r12d
    jmp .ie
.ied:
    lea r10,[gp10x_gr_tile]
    xor r11d,r11d
.tf:
    cmp r11d,[gp10x_gr_tpc_total]
    jae .tfd
    xor r12d,r12d
.tj:
    cmp r12d,r14d
    jae .tf
    mov eax,[r9+r12*4]
    add eax,eax
    cmp eax,r13d
    jb .low
    movzx edx,byte [rdi+r12]
    mov [r10+r11],dl
    inc r11d
    mov eax,[r8+r12*4]
    sub eax,r13d
    add [r9+r12*4],eax
    jmp .tn
.low:
    mov eax,[r8+r12*4]
    add [r9+r12*4],eax
.tn:
    inc r12d
    jmp .tj
.tfd:
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    ret
.ro: db 15,6,14,5,13,2,11,7,10,6,7,1,5,1,3,2,2,1,1,1,0
.pr: db 3,5,7,11,13,17,19,23,29,31,37,41,43,47,53,59,61,0

; gf100_grctx_generate_floorsweep with the gp104 hooks
gp10x_gr_floorsweep:
    push rbx
    push r12
    push r13
    mov rbx,[gpu_bar0]
    xor r12d,r12d
.sm:
    cmp r12d,[gp10x_gr_sm_nr]
    jae .smd
    lea rax,[gp10x_gr_sm_gpc]
    movzx ecx,byte [rax+r12]
    lea rax,[gp10x_gr_sm_tpc]
    movzx edx,byte [rax+r12]
    shl ecx,15
    shl edx,11
    lea rsi,[rbx+rcx]
    mov [rsi+rdx+0x504698],r12d
    mov [rsi+rdx+0x504088],r12d
    mov eax,edx
    shr eax,9
    mov [rsi+rax+0x500c10],r12d
    inc r12d
    jmp .sm
.smd:
    xor r12d,r12d
    xor r13d,r13d
.nt:
    cmp r12d,4
    jae .ntd
    xor eax,eax
    xor ecx,ecx
.nj:
    cmp ecx,8
    jae .njd
    cmp r13d,[gp10x_gr_gpc_nr]
    jae .njd
    lea rdx,[gp10x_gr_tpc_nr]
    movzx edx,byte [rdx+r13]
    push rcx
    shl ecx,2
    shl edx,cl
    pop rcx
    or eax,edx
    inc ecx
    inc r13d
    jmp .nj
.njd:
    mov [rbx+r12*4+0x405870],eax
    mov [rbx+r12*4+0x406028],eax
    inc r12d
    jmp .nt
.ntd:
    lea rdi,[gp10x_gr_dist]
    xor eax,eax
    mov ecx,32
    rep stosd
    lea rdi,[gp10x_gr_dist]
    lea rsi,[gp10x_gr_tile]
    xor r12d,r12d
.rm:
    cmp r12d,32
    jae .rmd
    mov eax,r12d
    xor edx,edx
    mov r8d,6
    div r8d
    lea ecx,[rdx+rdx*4]
    movzx r9d,byte [rsi+r12]
    and r9d,7
    shl r9d,cl
    or [rdi+rax*4],r9d
    inc r12d
    jmp .rm
.rmd:
    mov eax,[gp10x_gr_tpc_total]
    xor ecx,ecx
.ns:
    test al,16
    jnz .nsd
    shl eax,1
    and eax,0xff
    inc ecx
    jmp .ns
.nsd:
    mov r9d,eax
    mov r10d,ecx
    mov eax,32
    xor edx,edx
    div r9d
    mov r11d,r9d
    shl r11d,16
    mov eax,r10d
    shl eax,21
    or r11d,eax
    shl edx,24
    or r11d,edx
    xor r13d,r13d
    mov r8d,1
.d2:
    cmp r8d,7
    jae .d2d
    lea ecx,[r8+5]
    mov eax,1
    shl eax,cl
    xor edx,edx
    div r9d
    lea ecx,[r8-1]
    lea ecx,[rcx+rcx*4]
    shl edx,cl
    or r13d,edx
    inc r8d
    jmp .d2
.d2d:
    mov eax,[gp10x_gr_tpc_total]
    shl eax,8
    or eax,[gp10x_gr_row_off]
    mov [rbx+0x418bb8],eax
    mov [rbx+0x4078bc],eax
    or eax,r11d
    mov [rbx+0x41bfd0],eax
    mov [rbx+0x41bfe4],r13d
    xor r12d,r12d
.wd:
    cmp r12d,6
    jae .wdd
    mov eax,[rdi+r12*4]
    mov [rbx+r12*4+0x418b08],eax
    mov [rbx+r12*4+0x41bf00],eax
    mov [rbx+r12*4+0x40780c],eax
    inc r12d
    jmp .wd
.wdd:
    lea rdi,[gp10x_gr_dist]
    xor eax,eax
    mov ecx,32
    rep stosd
    xor r12d,r12d
.dg:
    cmp r12d,[gp10x_gr_gpc_nr]
    jae .dgd
    xor r13d,r13d
.dp:
    cmp r13d,GP10X_GR_PPC_NR
    jae .dpd
    lea r11d,[r12+r12*2]
    add r11d,r13d
    lea rsi,[gp10x_gr_ppc_tpc_nr]
    movzx ecx,byte [rsi+r11]
    lea rsi,[gp10x_gr_ppc_tpc_mask]
    movzx edx,byte [rsi+r11]
    mov r8d,edx
    mov r9d,[gp10x_gr_ppc_tpc_min]
.dw:
    cmp ecx,r9d
    jbe .dwd
    dec ecx
    lea r10d,[rdx-1]
    and edx,r10d
    jmp .dw
.dwd:
    xor edx,r8d
    lea rsi,[gp10x_gr_dist]
    or [rsi+r12],dl
    inc r13d
    jmp .dp
.dpd:
    inc r12d
    jmp .dg
.dgd:
    lea rsi,[gp10x_gr_dist]
    xor r12d,r12d
.dr:
    cmp r12d,8
    jae .drd
    mov eax,[rsi+r12*4]
    mov [rbx+r12*4+0x4064d0],eax
    inc r12d
    jmp .dr
.drd:
    mov dword [rbx+0x406500],0
    mov eax,[gp10x_gr_tpc_total]
    shl eax,8
    or eax,[gp10x_gr_gpc_nr]
    mov [rbx+0x405b00],eax
    xor eax,eax
    xor r12d,r12d
.tm:
    cmp r12d,[gp10x_gr_gpc_nr]
    jae .tmd
    lea rsi,[gp10x_gr_tpc_nr]
    movzx ecx,byte [rsi+r12]
    mov edx,1
    shl edx,cl
    dec edx
    lea ecx,[r12+r12*4]
    shl edx,cl
    or eax,edx
    inc r12d
    jmp .tm
.tmd:
    mov [rbx+0x4041c4],eax
    lea rdi,[gp10x_gr_dist]
    xor eax,eax
    mov ecx,32
    rep stosd
    xor r12d,r12d
.sc:
    cmp r12d,[gp10x_gr_sm_nr]
    jae .scd
    lea rsi,[gp10x_gr_sm_gpc]
    movzx r8d,byte [rsi+r12]
    lea rsi,[gp10x_gr_sm_tpc]
    movzx r9d,byte [rsi+r12]
    mov eax,r8d
    shl eax,4
    or eax,r9d
    mov ecx,r12d
    and ecx,3
    shl ecx,3
    shl eax,cl
    mov edx,r12d
    shr edx,2
    lea rsi,[gp10x_gr_dist]
    or [rsi+rdx*4],eax
    mov ecx,r9d
    and ecx,3
    shl ecx,3
    mov eax,r12d
    shl eax,cl
    mov edx,r9d
    shr edx,2
    lea edx,[rdx+rdx*2]
    add edx,edx
    add edx,r8d
    lea rsi,[gp10x_gr_gpcs]
    or [rsi+rdx*4],eax
    inc r12d
    jmp .sc
.scd:
    lea rsi,[gp10x_gr_dist]
    mov r13d,[gp10x_gr_tpc_total]
    add r13d,3
    shr r13d,2
    xor r12d,r12d
.sw1:
    cmp r12d,r13d
    jae .sw1d
    mov eax,[rsi+r12*4]
    mov [rbx+r12*4+0x405b60],eax
    inc r12d
    jmp .sw1
.sw1d:
    lea rsi,[gp10x_gr_gpcs]
    xor r12d,r12d
.sw2:
    cmp r12d,16
    jae .sw2d
    mov eax,[rsi+r12*4]
    mov [rbx+r12*4+0x405ba0],eax
    inc r12d
    jmp .sw2
.sw2d:
    pop r13
    pop r12
    pop rbx
    ret

; nvkm_wr32 equivalents of the gp104 attrib, pagepool, bundle and attrib_cb patches (chan->mmio absent)
gp10x_gr_attrib:
    push rbx
    push rbp
    push r12
    push r13
    push r14
    push r15
    mov rbx,[gpu_bar0]
    mov dword [rbx+0x405830],GP10X_GR_ATTRIB_NR
    mov dword [rbx+0x40585c],GP10X_GR_ALPHA_NR
    mov dword [rbx+0x4064c4],((GP10X_GR_ALPHA_NR/4)<<16)|0xffff
    mov ebp,[gp10x_gr_tpc_total]
    imul ebp,ebp,GP10X_GR_ALPHA_NR_MAX
    xor r15d,r15d
    xor r12d,r12d
.g:
    cmp r12d,[gp10x_gr_gpc_nr]
    jae .done
    xor r13d,r13d
.p:
    cmp r13d,GP10X_GR_PPC_NR
    jae .pd
    lea r14d,[r12+r12*2]
    add r14d,r13d
    lea rax,[gp10x_gr_ppc_mask]
    movzx eax,byte [rax+r12]
    bt eax,r13d
    jnc .skip
    lea rax,[gp10x_gr_ppc_tpc_nr]
    movzx r8d,byte [rax+r14]
    mov eax,r12d
    shl eax,15
    mov edx,r13d
    shl edx,9
    lea rsi,[rbx+rax]
    lea rdi,[rsi+rdx]
    imul r9d,r8d,GP10X_GR_ALPHA_NR
    mov r10d,[gp10x_gr_ppc_tpc_max]
    imul r11d,r10d,GP10X_GR_GFXP_NR
    imul r10d,r10d,GP10X_GR_ATTRIB_NR
    mov [rdi+0x5030c0],r11d
    lea ecx,[r13*4]
    mov [rsi+rcx+0x500c44],r10d
    mov [rdi+0x5030f4],ebp
    mov [rdi+0x5030f0],r10d
    add ebp,r11d
    mov [rdi+0x5030e4],r9d
    mov [rdi+0x5030f8],r15d
    imul r8d,r8d,GP10X_GR_ALPHA_NR_MAX
    add r15d,r8d
    mov [rbx+r14*4+0x418ea0],r10d
.skip:
    inc r13d
    jmp .p
.pd:
    inc r12d
    jmp .g
.done:
    mov dword [rbx+0x4181e4],0x100
    mov dword [rbx+0x41befc],0x100
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbp
    pop rbx
    ret

; gf100_grctx_generate_main with the gp104 hooks; returns eax=1 on success
gp10x_gr_main:
    push rbx
    push r12
    push r13
    push r14
    push r15
    mov eax,[gp10x_gr_tpc_total]
    GP10X_NZ 0x74,.out
    lea rsi,[gp10x_fw_sw_ctx]
    mov ecx,(gp10x_fw_sw_ctx_end-gp10x_fw_sw_ctx)/12
    call gp10x_gr_mmio_aiv
    call gp10x_gr_idle
    GP10X_NZ 0x77,.out
    GP10X_MASK 0x404154,-1,0
    mov [gp10x_gr_idle_to],eax
    mov edi,GP10X_GR_PAGEPOOL_SIZE
    mov esi,4096
    call gp10x_vr_alloc
    mov r12,GP10X_VRAM_VA
    add r12,rax
    mov edi,GP10X_GR_BUNDLE_SIZE
    mov esi,4096
    call gp10x_vr_alloc
    mov r13,GP10X_VRAM_VA
    add r13,rax
    mov eax,[gp10x_gr_tpc_total]
    imul eax,eax,GP10X_GR_ALPHA_NR_MAX
    mov ecx,[gp10x_gr_ppc_tpc_max]
    imul ecx,ecx,GP10X_GR_GFXP_NR*GP10X_GR_PPC_NR
    imul ecx,[gp10x_gr_gpc_nr]
    add eax,ecx
    shl eax,5
    add eax,127
    and eax,-128
    mov r14d,eax
    mov edi,eax
    mov esi,4096
    call gp10x_vr_alloc
    mov r15,GP10X_VRAM_VA
    add r15,rax
    mov rbx,[gpu_bar0]
    mov rax,r12
    shr rax,8
    mov [rbx+0x40800c],eax
    mov dword [rbx+0x408010],0x8007d800
    mov [rbx+0x419004],eax
    mov dword [rbx+0x419008],0
    mov rax,r13
    shr rax,8
    mov [rbx+0x408004],eax
    mov [rbx+0x418e24],eax
    mov dword [rbx+0x408008],0x80000000|(GP10X_GR_BUNDLE_SIZE>>8)
    mov dword [rbx+0x418e28],0x80000000|(GP10X_GR_BUNDLE_SIZE>>8)
    mov dword [rbx+0x4064c8],(GP10X_GR_BUNDLE_GPM<<16)|GP10X_GR_BUNDLE_TOKEN
    mov rax,r15
    shr rax,12
    mov edx,eax
    or edx,0x80000000
    mov [rbx+0x418810],edx
    mov edx,eax
    or edx,0x10000000
    mov [rbx+0x419848],edx
    mov [rbx+0x419c2c],edx
    mov [rbx+0x419b00],eax
    mov eax,r14d
    shr eax,7
    or eax,0x80000000
    mov [rbx+0x419b04],eax
    call gp10x_gr_attrib
    GP10X_MASK 0x418c6c,1,1
    GP10X_MASK 0x41980c,0x10,0x10
    GP10X_MASK 0x41be08,4,4
    GP10X_MASK 0x4064c0,0x80000000,0x80000000
    GP10X_MASK 0x405800,0x08000000,0x08000000
    GP10X_MASK 0x419c00,8,8
    call gp10x_gr_floorsweep
    call gp10x_gr_idle
    GP10X_NZ 0x78,.restore
    lea rsi,[gp10x_fw_sw_bundle_init]
    mov ecx,(gp10x_fw_sw_bundle_init_end-gp10x_fw_sw_bundle_init)/8
    call gp10x_gr_icmd
.restore:
    mov rbx,[gpu_bar0]
    mov ecx,[gp10x_gr_idle_to]
    mov [rbx+0x404154],ecx
    test eax,eax
    jz .out
    lea rsi,[gp10x_fw_sw_method_init]
    mov ecx,(gp10x_fw_sw_method_init_end-gp10x_fw_sw_method_init)/8
    call gp10x_gr_mthd
    GP10X_MASK 0x419a3c,0x14,0
    call gp10x_gr_idle
    GP10X_NZ 0x7b,.out
.out:
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    ret
