%macro GP10X_LSARG 2
    lea rax,[gp10x_fw_%2]
    mov [gp10x_ls_in+%1*8],rax
%endmacro

%macro GP10X_LSLEN 2
    mov qword [gp10x_ls_in+%1*8],gp10x_fw_%2_end-gp10x_fw_%2
%endmacro

%macro GP10X_NZ 2
    test eax,eax
    jnz %%ok
    mov dword [gp10x_sub],%1
    jmp %2
%%ok:
%endmacro

%macro GP10X_NZID 2
    test eax,eax
    jnz %%ok
    lea ecx,[rbx+%1]
    mov [gp10x_sub],ecx
    jmp %2
%%ok:
%endmacro

%macro GP10X_ALIGN 2
    add %1,%2-1
    and %1,-%2
%endmacro

gp10x_imem_put:
    mov eax,ecx
    or eax,0x01000000
    shl r8d,28
    or eax,r8d
    mov [r15+GP10X_FLCN_IMEMC],eax
    shr edx,2
    xor r10d,r10d
.lp:
    cmp r10d,edx
    jae .done
    test r10d,63
    jnz .w
    mov [r15+GP10X_FLCN_IMEMT],r9d
    inc r9d
.w:
    mov eax,[rsi+r10*4]
    mov [r15+GP10X_FLCN_IMEMD],eax
    inc r10d
    jmp .lp
.done:
    ret

gp10x_flcn_data_port:
    lea r11,[r15+GP10X_FLCN_DMEMC]
    cmp ecx,GP10X_SEC2_EMEM_ADDR
    jb .out
    sub ecx,GP10X_SEC2_EMEM_ADDR
    lea r11,[r15+GP10X_FLCN_EMEMC]
.out:
    ret

gp10x_dmem_put:
    call gp10x_flcn_data_port
    mov eax,ecx
    or eax,0x01000000
    mov [r11],eax
    shr edx,2
    xor r10d,r10d
.lp:
    cmp r10d,edx
    jae .done
    mov eax,[rsi+r10*4]
    mov [r11+4],eax
    inc r10d
    jmp .lp
.done:
    ret

gp10x_dmem_get:
    call gp10x_flcn_data_port
    mov eax,ecx
    or eax,0x02000000
    mov [r11],eax
    shr edx,2
    xor r10d,r10d
.lp:
    cmp r10d,edx
    jae .done
    mov eax,[r11+4]
    mov [rdi+r10*4],eax
    inc r10d
    jmp .lp
.done:
    ret

gp10x_flcn_bind:
    or dword [r15+GP10X_FLCN_ITFEN],1
    and dword [r15+GP10X_FBIF_BIND_MASK],~7
    shr rdi,12
    or edi,0x40000000
    mov [r15+GP10X_FBIF_INST],edi
    or dword [r15+GP10X_FBIF_CTL],0x10000
    or dword [r15+GP10X_FBIF_CFG],8
    GP10X_WAIT GP10X_FLCN_SEC2+GP10X_FLCN_IRQSTAT,8,8
    GP10X_NZ 3,.out
    GP10X_WAIT GP10X_FLCN_SEC2+GP10X_FLCN_BIND_STAT,0x7000,0x5000
    GP10X_NZ 4,.out
    or dword [r15+GP10X_FLCN_IRQSCLR],8
    or dword [r15+GP10X_FLCN_BIND_TRIG],2
    GP10X_WAIT GP10X_FLCN_SEC2+GP10X_FLCN_BIND_STAT,0x7000,0
    GP10X_NZ 5,.out
.out:
    ret

gp10x_flcn_base:
    mov r15,[gpu_bar0]
    add r15,rdi
    ret

gp10x_flcn_start:
    mov rax,[gpu_bar0]
    add rax,rdi
    test dword [rax+GP10X_FLCN_CPUCTL],GP10X_FLCN_CPUCTL_ALIAS_EN
    jz .direct
    mov dword [rax+GP10X_FLCN_CPUCTL_ALIAS],2
    ret
.direct:
    mov dword [rax+GP10X_FLCN_CPUCTL],2
    ret

gp10x_ls_compose:
    mov rsi,[r12+32]
    mov eax,[rsi+GP10X_BIN_HDR_OFF]
    lea rdx,[rsi+rax]
    mov eax,[rsi+GP10X_BIN_DATA_OFF]
    add rsi,rax
    mov eax,[rdx+8]
    add rsi,rax
    mov r8d,[rdx+0xc]
    mov eax,[rdx]
    shl eax,8
    mov [gp10x_ls_out+2*8],rax
    lea rdi,[rbx+r14]
    mov ecx,r8d
    cld
    rep movsb
    GP10X_ALIGN r8,256
    mov [gp10x_ls_out+1*8],r8
    mov [gp10x_ls_out+3*8],r8
    mov r9,[r12+48]
    GP10X_ALIGN r9,256
    mov r10,[r12+64]
    GP10X_ALIGN r10,256
    lea rdi,[rbx+r14]
    add rdi,r8
    mov rsi,[r12+40]
    mov rcx,[r12+48]
    rep movsb
    lea rdi,[rbx+r14]
    add rdi,r8
    add rdi,r9
    mov rsi,[r12+56]
    mov rcx,[r12+64]
    rep movsb
    mov [gp10x_ls_out+5*8],r9
    mov qword [gp10x_ls_out],0
    mov [gp10x_ls_out+8*8],r9
    mov [gp10x_ls_out+10*8],r10
    lea rax,[r9+r10]
    mov [gp10x_ls_out+4*8],rax
    add rax,r8
    mov [gp10x_ls_out+7*8],rax
    ret

gp10x_ls_desc:
    ; The SEC2 descriptor is stored directly at the start of desc.bin.
    mov rsi,[r12+56]
    mov eax,[rsi+GP10X_LS_DESC_RES_CODE_OFF]
    mov [gp10x_ls_out],rax
    mov eax,[rsi+GP10X_LS_DESC_BL_SIZE]
    GP10X_ALIGN rax,256
    mov [gp10x_ls_out+1*8],rax
    mov eax,[rsi+GP10X_LS_DESC_BL_IMEM]
    mov [gp10x_ls_out+2*8],rax
    mov eax,[rsi+GP10X_LS_DESC_APP_START]
    mov [gp10x_ls_out+3*8],rax
    mov eax,[rsi+GP10X_LS_DESC_APP_SIZE]
    GP10X_ALIGN rax,256
    mov [gp10x_ls_out+4*8],rax
    mov eax,[rsi+GP10X_LS_DESC_DATA_OFF]
    mov [gp10x_ls_out+5*8],rax
    mov eax,[rsi+GP10X_LS_DESC_RES_CODE_SIZE]
    mov [gp10x_ls_out+8*8],rax
    mov eax,[rsi+GP10X_LS_DESC_APP_ENTRY]
    mov [gp10x_ls_out+9*8],rax
    mov eax,[rsi+GP10X_LS_DESC_RES_DATA_SIZE]
    mov [gp10x_ls_out+10*8],rax
    mov rcx,[r12+48]
    lea rdi,[rbx+r14]
    mov rsi,[r12+40]
    cld
    rep movsb
    mov rax,[r12+48]
    GP10X_ALIGN rax,4
    mov [gp10x_ls_out+7*8],rax
    ret

; rbx=staging, [gp10x_ls_in]=descriptor, [gp10x_ls_idx], [gp10x_ls_cur]
gp10x_ls_add:
    push r12
    push r14
    lea r12,[gp10x_ls_in]
    ; Each LSB is placed after the previous loader data, outside the gaps cleared by ACR.
    mov r14,[gp10x_ls_cur]
    add r14,256
    GP10X_ALIGN r14,4096
    cmp qword [r12+64],0
    jne .comp
    call gp10x_ls_desc
    jmp .common
.comp:
    call gp10x_ls_compose
.common:
    mov rax,[gp10x_ls_out+7*8]
    lea rax,[r14+rax+255]
    and rax,-256
    mov [gp10x_ls_out+6*8],rax
    mov rcx,[gp10x_ls_idx]
    imul edx,ecx,24
    mov rax,[r12]
    mov [rbx+rdx],eax
    mov eax,[gp10x_ls_cur]
    mov [rbx+rdx+4],eax
    mov dword [rbx+rdx+8],GP10X_LSF_SEC2
    xor eax,eax
    cmp qword [r12],GP10X_LSF_SEC2
    setne al
    mov [rbx+rdx+12],eax
    mov dword [rbx+rdx+20],1
    mov r8,[gp10x_ls_out+1*8]
    mov r9,[gp10x_ls_out+5*8]
    mov rax,r9
    GP10X_ALIGN rax,256
    add rax,r8
    mov r10,rax
    mov rax,[gp10x_ls_out+4*8]
    add rax,r8
    sub rax,r10
    mov r11,rax
    mov rdi,[gp10x_ls_cur]
    add rdi,rbx
    mov rsi,[r12+16]
    mov rcx,[r12+24]
    cmp rcx,192
    jbe .sig
    mov ecx,192
.sig:
    cld
    rep movsb
    mov rax,[r12+16]
    mov eax,[rax+80]
    mov [rbx+rdx+16],eax
    mov rax,[gp10x_ls_cur]
    lea rdi,[rbx+rax+192]
    mov [rdi],r14d
    mov [rdi+4],r10d
    mov [rdi+8],r11d
    mov [rdi+12],r8d
    mov rax,[gp10x_ls_out+2*8]
    mov [rdi+16],eax
    mov rax,[gp10x_ls_out+6*8]
    mov [rdi+20],eax
    mov dword [rdi+24],256
    mov rax,[gp10x_ls_out+3*8]
    mov ecx,[gp10x_ls_out]
    add ecx,eax
    mov [rdi+28],ecx
    mov ecx,[gp10x_ls_out+8*8]
    mov [rdi+32],ecx
    add rax,r9
    mov [rdi+36],eax
    mov eax,[gp10x_ls_out+10*8]
    mov [rdi+40],eax
    mov rax,[r12+8]
    mov [rdi+44],eax
    mov rdx,[gp10x_ls_out+6*8]
    lea rdi,[rbx+rdx]
    mov rax,[gp10x_wpr]
    add rax,GP10X_WPR_HALF
    add rax,r14
    cmp qword [r12+64],0
    jne .gbld
    mov dword [rdi+4],GP10X_SEC2_DMAIDX_UCODE
    add rax,[gp10x_ls_out+3*8]
    mov [rdi+8],rax
    mov [rdi+40],rax
    add rax,[gp10x_ls_out+5*8]
    mov [rdi+28],rax
    mov rax,[gp10x_ls_out+4*8]
    mov [rdi+16],eax
    mov rax,[gp10x_ls_out+8*8]
    mov [rdi+20],eax
    mov rax,[gp10x_ls_out+9*8]
    mov [rdi+24],eax
    mov rax,[gp10x_ls_out+10*8]
    mov [rdi+36],eax
    mov dword [rdi+48],1
    mov dword [rdi+52],GP10X_SEC2_EMEM_ADDR
    jmp .bldfin
.gbld:
    add rax,[gp10x_ls_out+3*8]
    mov [rdi+0x24],rax
    mov [rdi+0x30],r9d
    add rax,r9
    mov [rdi+0x40],rax
    mov [rdi+0x48],r11d
.bldfin:
    mov rax,[gp10x_ls_out+6*8]
    add rax,256
    mov [gp10x_ls_cur],rax
    inc qword [gp10x_ls_idx]
    pop r14
    pop r12
    ret

gp10x_wpr_build:
    push rbx
    lea rbx,[gp10x_arena+GP10X_WPR_STAGE_OFF]
    mov rdi,rbx
    mov ecx,GP10X_WPR_HALF
    xor eax,eax
    cld
    rep stosb
    mov qword [gp10x_ls_idx],0
    mov qword [gp10x_ls_cur],0x300
    mov qword [gp10x_ls_in],GP10X_LSF_FECS
    mov qword [gp10x_ls_in+8],GP10X_LSF_FLAGS_FECS
    GP10X_LSARG 2,fecs_sig
    GP10X_LSLEN 3,fecs_sig
    GP10X_LSARG 4,fecs_bl
    GP10X_LSARG 5,fecs_inst
    GP10X_LSLEN 6,fecs_inst
    GP10X_LSARG 7,fecs_data
    GP10X_LSLEN 8,fecs_data
    call gp10x_ls_add
    mov qword [gp10x_ls_in],GP10X_LSF_GPCCS
    mov qword [gp10x_ls_in+8],GP10X_LSF_FLAGS_GPCCS
    GP10X_LSARG 2,gpccs_sig
    GP10X_LSLEN 3,gpccs_sig
    GP10X_LSARG 4,gpccs_bl
    GP10X_LSARG 5,gpccs_inst
    GP10X_LSLEN 6,gpccs_inst
    GP10X_LSARG 7,gpccs_data
    GP10X_LSLEN 8,gpccs_data
    call gp10x_ls_add
    mov qword [gp10x_ls_in],GP10X_LSF_SEC2
    mov qword [gp10x_ls_in+8],GP10X_LSF_FLAGS_SEC2
    GP10X_LSARG 2,sec2_sig
    GP10X_LSLEN 3,sec2_sig
    GP10X_LSARG 5,sec2_image
    GP10X_LSLEN 6,sec2_image
    GP10X_LSARG 7,sec2_desc
    mov qword [gp10x_ls_in+64],0
    call gp10x_ls_add
    mov rax,[gp10x_ls_idx]
    imul eax,eax,24
    mov dword [rbx+rax],0xffffffff
    xor eax,eax
    cmp qword [gp10x_ls_cur],GP10X_WPR_HALF
    ja .out
    mov eax,1
.out:
    pop rbx
    ret

gp10x_wpr_load:
    call gp10x_wpr_build
    test eax,eax
    jz .out
    mov rdi,[gp10x_wpr]
    lea rsi,[gp10x_arena+GP10X_WPR_STAGE_OFF]
    mov edx,GP10X_WPR_HALF
    call gp10x_vcopy
    mov rdi,[gp10x_wpr]
    add rdi,GP10X_WPR_HALF
    lea rsi,[gp10x_arena+GP10X_WPR_STAGE_OFF]
    mov edx,GP10X_WPR_HALF
    call gp10x_vcopy
    mov eax,1
.out:
    ret

gp10x_wpr_dump:
    xor ecx,ecx
.lp:
    mov rdi,[gp10x_wpr]
    add rdi,GP10X_WPR_HALF+20
    imul eax,ecx,24
    add rdi,rax
    lea rsi,[gp10x_pre+48+rcx*4]
    push rcx
    mov edx,4
    call gp10x_vread
    pop rcx
    inc ecx
    cmp ecx,4
    jb .lp
    ret

gp10x_acr_hs_load:
    push rbx
    push r12
    push r13
    push r14
    lea r12,[gp10x_fw_acr_load]
    mov eax,[r12+GP10X_BIN_HDR_OFF]
    lea r13,[r12+rax]
    mov eax,[r13+0x18]
    lea r14,[r12+rax]
    mov eax,[r12+GP10X_BIN_DATA_SIZE]
    add eax,4095
    and eax,-4096
    mov edi,eax
    mov esi,4096
    call gp10x_vr_alloc
    mov [gp10x_hs_img],rax
    mov rdi,rax
    mov eax,[r12+GP10X_BIN_DATA_OFF]
    lea rsi,[r12+rax]
    mov edx,[r12+GP10X_BIN_DATA_SIZE]
    call gp10x_vcopy
    mov ebx,[r14+8]
    mov eax,[r13+0x10]
    mov edi,[r12+rax]
    mov esi,[r13+0x14]
    mov esi,[r12+rsi]
    mov eax,[r13+8]
    add rsi,rax
    add rsi,r12
    add rdi,[gp10x_hs_img]
    mov edx,16
    call gp10x_vcopy
    lea rdi,[gp10x_acr_desc]
    mov eax,[r12+GP10X_BIN_DATA_OFF]
    add rax,rbx
    lea rsi,[r12+rax]
    mov ecx,0x280/4
    cld
    rep movsd
    lea rdi,[gp10x_acr_desc]
    mov dword [rdi+0x210],1
    mov dword [rdi+0x21c],2
    mov rax,[gp10x_wpr]
    mov rcx,rax
    add rax,GP10X_WPR_HALF
    shr rax,8
    mov [rdi+0x220],eax
    lea rax,[rcx+GP10X_WPR_HALF*2]
    shr rax,8
    mov [rdi+0x224],eax
    mov dword [rdi+0x228],1
    mov dword [rdi+0x22c],0xf
    mov dword [rdi+0x230],0xc
    mov dword [rdi+0x234],2
    shr rcx,8
    mov [rdi+0x238],ecx
    mov rdi,[gp10x_hs_img]
    add rdi,rbx
    lea rsi,[gp10x_acr_desc]
    mov edx,0x280
    call gp10x_vcopy
    mov eax,1
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

gp10x_vpr_scrub:
    push rbx
    push r12
    push r13
    push r14
    push r15
    mov rax,[gpu_bar0]
    mov eax,[rax+0x100cd0]
    test eax,0x10
    jz .out
    mov rdx,[gpu_bar0]
    and dword [rdx+GP10X_PMC_ENABLE],~GP10X_PMC_NVDEC
    mov ecx,[rdx+GP10X_PMC_ENABLE]
    mov ecx,[rdx+GP10X_PMC_ENABLE]
    or dword [rdx+GP10X_PMC_ENABLE],GP10X_PMC_NVDEC
    mov ecx,[rdx+GP10X_PMC_ENABLE]
    mov ecx,[rdx+GP10X_PMC_ENABLE]
    mov edi,GP10X_FLCN_NVDEC
    call gp10x_flcn_base
    GP10X_WAIT GP10X_FLCN_NVDEC+GP10X_FLCN_DMACTL,6,0
    mov eax,[r15+0x624]
    mov [gp10x_pre+172],eax
    mov rax,[gpu_bar0]
    mov eax,[rax]
    mov [r15+0x084],eax
    lea rbx,[gp10x_fw_nvdec_scrubber]
    mov eax,[rbx+GP10X_BIN_HDR_OFF]
    lea r13,[rbx+rax]
    mov eax,[rbx+GP10X_BIN_DATA_OFF]
    lea r12,[rbx+rax]
    mov eax,[r13+0x18]
    lea r14,[rbx+rax]
    mov eax,[r13+0x14]
    mov esi,[rbx+rax]
    mov eax,[r13+8]
    test dword [r15+0xd00],0x100000
    jz .prod
    mov eax,[r13]
.prod:
    add eax,esi
    lea rsi,[rbx+rax]
    mov eax,[r13+0x10]
    mov edi,[rbx+rax]
    add rdi,r12
    mov ecx,[r13+0xc]
    cld
    rep movsb
    or dword [r15+0x624],0x80
    mov dword [r15+GP10X_FLCN_DMACTL],0
    mov ecx,[r14]
    mov edx,[r14+4]
    mov r9d,ecx
    shr r9d,8
    xor r8d,r8d
    mov rsi,r12
    call gp10x_imem_put
    mov eax,[r14+0x14]
    lea rsi,[r12+rax]
    mov ecx,eax
    add ecx,255
    and ecx,-256
    mov r9d,ecx
    shr r9d,8
    mov eax,[r14+0x10]
    mov edx,[r14+0x14+rax*4]
    mov r8d,1
    call gp10x_imem_put
    mov eax,[r14+8]
    lea rsi,[r12+rax]
    mov edx,[r14+0xc]
    xor ecx,ecx
    call gp10x_dmem_put
    mov dword [r15+GP10X_FLCN_MBOX0],0xcafebeef
    mov eax,[r14]
    mov [r15+GP10X_FLCN_BOOTVEC],eax
    mov dword [r15+GP10X_FLCN_CPUCTL],2
    GP10X_WAIT GP10X_FLCN_NVDEC+GP10X_FLCN_CPUCTL,0x10,0x10
    mov eax,[r15+GP10X_FLCN_MBOX0]
    mov [gp10x_pre+84],eax
    mov eax,[r15+GP10X_FLCN_CPUCTL]
    mov [gp10x_pre+88],eax
    mov eax,[r15+GP10X_FLCN_SCTL]
    mov [gp10x_pre+92],eax
    mov dword [r15+0x608],4
    mov dword [r15+0x110],0x1050
    mov dword [r15+0x128],0
    mov dword [r15+0x114],0
    mov dword [r15+0x11c],0
    mov dword [r15+0x118],0x2600
    GP10X_WAIT GP10X_FLCN_NVDEC+0x118,2,2
    mov eax,[r15+0x118]
    mov [gp10x_pre+96],eax
    mov edi,0x10
    call gp10x_top_reset
    mov [gp10x_pre+124],eax
    mov eax,[r15+0x624]
    mov [gp10x_pre+100],eax
    mov eax,[r15+0x048]
    mov [gp10x_pre+104],eax
    mov eax,[r15+0x090]
    mov [gp10x_pre+108],eax
    mov rax,[gpu_bar0]
    mov eax,[rax+0x100cd0]
    mov [gp10x_pre+80],eax
.out:
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

gp10x_flcn_engrst:
    or dword [r15+GP10X_FLCN_ENGRST],1
    mov ecx,64
.rd:
    mov eax,[r15+GP10X_FLCN_ENGRST]
    dec ecx
    jnz .rd
    and dword [r15+GP10X_FLCN_ENGRST],-2
    ret

gp10x_top_reset:
    xor ecx,ecx
.next:
    call gp10x_top_next
    test eax,eax
    jz .out
    cmp r9d,edi
    jne .next
.out:
    ret

; ECX advances past each complete TOP record with a valid reset bit.
; EAX holds the PMC mask, R9D the type and R10D the runlist or -1.
gp10x_top_next:
.record:
    xor r8d,r8d
    mov r9d,-1
    mov r10d,-1
.lp:
    cmp ecx,64
    jae .end
    mov rax,[gpu_bar0]
    mov edx,[rax+rcx*4+0x22700]
    inc ecx
    mov eax,edx
    and eax,3
    jz .lp
    cmp eax,2
    jne .t3
    test edx,0x10
    jz .reset
    mov r10d,edx
    shr r10d,21
    and r10d,15
.reset:
    test edx,4
    jz .ck
    mov eax,edx
    shr eax,9
    bts r8d,eax
    jmp .ck
.t3:
    cmp eax,3
    jne .ck
    mov r9d,edx
    shr r9d,2
    and r9d,0x1fffffff
.ck:
    test edx,0x80000000
    jnz .lp
    mov eax,r8d
    test eax,eax
    jz .record
    ret
.end:
    xor eax,eax
    ret

gp10x_sec2_sync:
    mov rax,[gpu_bar0]
    mov eax,[rax]
    mov [r15+0x084],eax
    ret

gp10x_sec2_reset:
    and dword [r15+GP10X_FLCN_ITFEN],-4
    mov dword [r15+GP10X_FLCN_INTR_EN_CLR],-1
    mov rdx,[gpu_bar0]
    test esi,1
    jz .eng
    mov eax,ebx
    not eax
    and [rdx+GP10X_PMC_ENABLE],eax
    mov ecx,[rdx+GP10X_PMC_ENABLE]
    mov ecx,[rdx+GP10X_PMC_ENABLE]
.eng:
    test esi,2
    jz .on
    call gp10x_flcn_engrst
    call gp10x_flcn_engrst
.on:
    test esi,1
    jz .wt
    or [rdx+GP10X_PMC_ENABLE],ebx
    mov ecx,[rdx+GP10X_PMC_ENABLE]
    mov ecx,[rdx+GP10X_PMC_ENABLE]
.wt:
    GP10X_WAIT GP10X_FLCN_SEC2+GP10X_FLCN_DMACTL,6,0
    ret

gp10x_sec2_probe:
    mov dword [r15+0x608],4
    or dword [r15+0x624],0x80
    mov dword [r15+GP10X_FLCN_DMACTL],0
    mov dword [r15+0x110],0x1050
    mov dword [r15+0x128],0
    mov dword [r15+0x114],0
    mov dword [r15+0x11c],0
    mov dword [r15+0x118],0x2600
    GP10X_WAIT GP10X_FLCN_SEC2+0x118,2,2
    mov eax,[r15+0x118]
    ret

gp10x_acr_boot:
    push rbx
    push r12
    push r13
    push r14
    push r15
    call gp10x_wpr_load
    GP10X_NZ 1,.out
    call gp10x_acr_hs_load
    mov rdi,[gp10x_root_gr]
    call gp10x_inst_new
    mov r14,rax
    mov rax,[gpu_bar0]
    mov eax,[rax+GP10X_PMC_ENABLE]
    mov edi,0xd
    call gp10x_top_reset
    mov [gp10x_pre+120],eax
    mov ebx,eax
    test ebx,ebx
    jnz .pm
    mov ebx,GP10X_PMC_SEC2
.pm:
    mov edi,GP10X_FLCN_SEC2
    call gp10x_flcn_base
    mov esi,3
    call gp10x_sec2_reset
    GP10X_NZ 2,.out
    call gp10x_sec2_sync
    mov eax,[r15+0x624]
    mov [gp10x_pre+176],eax
    mov rdx,[gpu_bar0]
    xor ecx,ecx
.th:
    mov eax,[rdx+rcx*4+0x20200]
    mov [gp10x_pre+rcx*4+180],eax
    inc ecx
    cmp ecx,16
    jb .th
    mov esi,3
    call gp10x_sec2_reset
    GP10X_NZ 2,.out
    call gp10x_sec2_sync
    mov rdi,r14
    call gp10x_flcn_bind
    test eax,eax
    jz .out
    lea r12,[gp10x_fw_acr_bl]
    mov eax,[r12+GP10X_BIN_HDR_OFF]
    lea r13,[r12+rax]
    mov eax,[r15+GP10X_FLCN_HWCFG]
    and eax,0x1ff
    shl eax,8
    mov ebx,[r13+0xc]
    GP10X_ALIGN rbx,256
    sub eax,ebx
    mov ecx,eax
    mov eax,[r12+GP10X_BIN_DATA_OFF]
    lea rsi,[r12+rax]
    mov eax,[r13+8]
    add rsi,rax
    mov edx,[r13+0xc]
    GP10X_ALIGN rdx,4
    xor r8d,r8d
    mov r9d,[r13]
    call gp10x_imem_put
    mov dword [r15+GP10X_FLCN_IMEMC],0x0200FD00
    mov eax,[r15+GP10X_FLCN_IMEMD]
    mov [gp10x_pre+44],eax
    mov dword [r15+GP10X_FLCN_IMEMC],0x1200FD00
    mov eax,[r15+GP10X_FLCN_IMEMD]
    mov [gp10x_pre+48],eax
    lea rdi,[gp10x_bld]
    mov ecx,80/4
    xor eax,eax
    cld
    rep stosd
    lea rdi,[gp10x_bld]
    lea r12,[gp10x_fw_acr_load]
    mov eax,[r12+GP10X_BIN_HDR_OFF]
    add rax,r12
    mov eax,[rax+0x18]
    lea r13,[r12+rax]
    mov dword [rdi+0x20],1
    mov rax,GP10X_VRAM_VA
    add rax,[gp10x_hs_img]
    mov [rdi+0x24],rax
    mov ecx,[r13]
    mov [rdi+0x2c],ecx
    mov ecx,[r13+4]
    mov [rdi+0x30],ecx
    mov ecx,[r13+0x14]
    mov [rdi+0x34],ecx
    mov ecx,[r13+0x18]
    mov [rdi+0x38],ecx
    mov ecx,[r13+8]
    add rax,rcx
    mov [rdi+0x40],rax
    mov ecx,[r13+0xc]
    mov [rdi+0x48],ecx
    lea rsi,[gp10x_bld]
    mov edx,80
    xor ecx,ecx
    call gp10x_dmem_put
    mov dword [r15+GP10X_FLCN_MBOX0],0xdeada5a5
    lea r12,[gp10x_fw_acr_bl]
    mov eax,[r12+GP10X_BIN_HDR_OFF]
    mov eax,[r12+rax]
    shl eax,8
    mov [r15+GP10X_FLCN_BOOTVEC],eax
    mov eax,[r15+GP10X_FLCN_SCTL]
    mov [gp10x_pre],eax
    mov eax,[r15+GP10X_FLCN_CPUCTL]
    mov [gp10x_pre+4],eax
    mov eax,[r15+0x148]
    mov [gp10x_pre+8],eax
    mov dword [r15+GP10X_FLCN_DMEMC],0x02000020
    mov eax,[r15+GP10X_FLCN_DMEMD]
    mov [gp10x_pre+12],eax
    mov eax,[r15+GP10X_FLCN_DMEMD]
    mov [gp10x_pre+16],eax
    mov eax,[r15+GP10X_FLCN_BOOTVEC]
    or eax,0x02000000
    mov [r15+GP10X_FLCN_IMEMC],eax
    mov eax,[r15+GP10X_FLCN_IMEMD]
    mov [gp10x_pre+20],eax
    mov eax,[r15+GP10X_FLCN_IMEMD]
    mov [gp10x_pre+24],eax
    mov dword [r15+GP10X_FLCN_CPUCTL],2
    mov eax,[r15+GP10X_FLCN_CPUCTL]
    mov [gp10x_pre+28],eax
    mov eax,[r15+GP10X_FLCN_SCTL]
    mov [gp10x_pre+32],eax
    mov eax,[r15+0x148]
    mov [gp10x_pre+36],eax
    GP10X_WAIT_NE GP10X_FLCN_SEC2+GP10X_FLCN_MBOX0,-1,0xdeada5a5
    GP10X_NZ 9,.out
    GP10X_WAIT GP10X_FLCN_SEC2+GP10X_FLCN_CPUCTL,0x10,0x10
    GP10X_NZ 6,.out
    xor eax,eax
    cmp dword [r15+GP10X_FLCN_MBOX0],0
    sete al
    GP10X_NZ 7,.out
.out:
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

gp10x_sec2_initmsg:
    push r15
    mov edi,GP10X_FLCN_SEC2
    call gp10x_flcn_base
    ; The ACR halt is acknowledged before the authenticated SEC2 image is started.
    mov dword [r15+GP10X_FLCN_IRQSCLR],GP10X_FLCN_IRQ_HALT
    mov dword [r15+GP10X_FLCN_INTR_EN_CLR],-1
    call gp10x_flcn_start
    GP10X_WAIT GP10X_FLCN_SEC2+GP10X_FLCN_IRQSTAT,GP10X_FLCN_IRQ_MSG,GP10X_FLCN_IRQ_MSG
    GP10X_NZ 8,.out
    mov edi,GP10X_FLCN_SEC2+GP10X_FLCN_SEC2_MQ_HEAD
    mov esi,-1
    mov edx,[r15+GP10X_FLCN_SEC2_MQ_TAIL]
    mov ecx,1
    call gp10x_wait
    GP10X_NZ 0x0c,.out
    lea rdi,[gp10x_msg]
    mov ecx,[r15+GP10X_FLCN_SEC2_MQ_TAIL]
    mov edx,32
    call gp10x_dmem_get
    lea rdi,[gp10x_msg]
    cmp word [rdi],0x2001
    jne .bad
    cmp word [rdi+4],0x0200
    jne .bad
    movzx eax,byte [rdi+15]
    cmp eax,1
    ja .bad
    xor al,1
    cmp al,[rdi+23]
    jne .bad
    add dword [r15+GP10X_FLCN_SEC2_MQ_TAIL],32
    mov dword [r15+GP10X_FLCN_IRQSCLR],GP10X_FLCN_IRQ_MSG
    xor ecx,ecx
.q:
    movzx edx,byte [rdi+8+rcx*8+7]
    movzx eax,byte [rdi+8+rcx*8+6]
    cmp edx,GP10X_SEC2_QID_MSGQ
    jne .cq
    mov [gp10x_sec2_q+4],eax
    jmp .nx
.cq:
    mov [gp10x_sec2_q],eax
.nx:
    inc ecx
    cmp ecx,2
    jb .q
    mov eax,1
    jmp .out
.bad:
    mov dword [gp10x_sub],0x0a
    xor eax,eax
.out:
    pop r15
    ret

gp10x_acr_ls:
    push r15
    push r12
    push rbx
    mov ebx,edi
    mov edi,GP10X_FLCN_SEC2
    call gp10x_flcn_base
    mov eax,[gp10x_sec2_q]
    lea r12,[r15+rax*8+GP10X_FLCN_SEC2_CQ_HEAD]
    lea rdi,[gp10x_cmd]
    mov dword [rdi],GP10X_SEC2_ACR_CMD_HDR
    mov dword [rdi+4],0
    mov dword [rdi+8],0
    mov [rdi+12],ebx
    mov rsi,rdi
    mov edx,16
    mov ecx,[r12]
    call gp10x_dmem_put
    add dword [r12],16
    mov eax,[gp10x_sec2_q+4]
    lea r12,[r15+rax*8+GP10X_FLCN_SEC2_MQ_HEAD]
    lea edi,[rax*8+GP10X_FLCN_SEC2+GP10X_FLCN_SEC2_MQ_HEAD]
    mov esi,-1
    mov edx,[r12+4]
    mov ecx,1
    call gp10x_wait
    GP10X_NZID 0x20,.out
    lea rdi,[gp10x_msg]
    mov ecx,[r12+4]
    mov edx,16
    call gp10x_dmem_get
    lea rdi,[gp10x_msg]
    xor eax,eax
    cmp word [rdi],0x1008
    sete al
    GP10X_NZID 0x50,.out
    add dword [r12+4],16
    mov dword [r15+GP10X_FLCN_IRQSCLR],GP10X_FLCN_IRQ_MSG
    xor eax,eax
    cmp dword [rdi+8],0
    jne .st
    cmp [rdi+12],ebx
    sete al
    GP10X_NZID 0x40,.out
    jmp .out
.st:
    GP10X_NZID 0x30,.out
.out:
    pop rbx
    pop r12
    pop r15
    ret

gp10x_fecs_cmd:
    push rdi
    push rsi
    GP10X_WR GP10X_GR_FECS_STATUS,0
    pop rsi
    pop rdi
    mov rax,[gpu_bar0]
    mov [rax+GP10X_GR_FECS_ARG],edi
    mov [rax+GP10X_GR_FECS_METHOD],esi
    GP10X_WAIT_NE GP10X_GR_FECS_STATUS,0xffffffff,0
    test eax,eax
    jz .out
    mov edi,GP10X_GR_FECS_STATUS
    call gp10x_rd
.out:
    ret

gp10x_fecs_ack:
    push rbx
    push r12
    lea r12d,[rdx+rcx]
    mov ebx,edx
    mov rax,[gpu_bar0]
    mov r8d,r12d
    not r8d
    and [rax+GP10X_GR_FECS_STATUS],r8d
    mov [rax+GP10X_GR_FECS_ARG],edi
    mov [rax+GP10X_GR_FECS_METHOD],esi
    mov edi,GP10X_GR_FECS_STATUS
    mov esi,r12d
    xor edx,edx
    mov ecx,1
    call gp10x_wait
    test eax,eax
    jz .out
    mov edi,GP10X_GR_FECS_STATUS
    call gp10x_rd
    call gp10x_fecs_result
.out:
    pop r12
    pop rbx
    ret

; Only the success bit may be set within the response mask.
gp10x_fecs_result:
    and eax,r12d
    cmp eax,ebx
    sete al
    movzx eax,al
    ret

%macro GP10X_ST 2
    mov dword [%1],%2
%endmacro

gp10x_gr_exceptions:
    push rbx
    push r12
    push r13
    push r14
    mov rbx,[gpu_bar0]
    mov r13d,[gp10x_gr_gpc_nr]
    or dword [rbx+0x419cc0],8
    mov dword [gp10x_gr_ppc_tpc_max],0
    mov dword [gp10x_gr_ppc_tpc_min],0
    xor r12d,r12d
.gpc:
    cmp r12d,r13d
    jae .rop
    mov edx,r12d
    shl edx,15
    lea rsi,[rbx+rdx+0x500000]
    lea rdi,[gp10x_gr_tpc_nr]
    movzx r14d,byte [rdi+r12]
    lea rdi,[gp10x_gr_ppc_mask]
    mov byte [rdi+r12],0
    GP10X_ST rsi+0x420,0xc0000000
    GP10X_ST rsi+0x900,0xc0000000
    GP10X_ST rsi+0x1028,0xc0000000
    GP10X_ST rsi+0x824,0xc0000000
    xor ecx,ecx
.ppc:
    mov r9d,[rsi+0xc30+rcx*4]
    and r9d,0xff
    jz .nppc
    mov edx,ecx
    shl edx,9
    mov dword [rsi+rdx+0x3038],0xc0000000
    lea rdi,[gp10x_gr_ppc_tpc_mask]
    lea edx,[r12+r12*2]
    add edx,ecx
    mov [rdi+rdx],r9b
    popcnt r9d,r9d
    lea rdi,[gp10x_gr_ppc_tpc_nr]
    mov [rdi+rdx],r9b
    mov edx,[gp10x_gr_ppc_tpc_min]
    test edx,edx
    jz .setmin
    cmp r9d,edx
    jae .nomin
.setmin:
    mov [gp10x_gr_ppc_tpc_min],r9d
.nomin:
    lea rdi,[gp10x_gr_ppc_mask]
    mov edx,1
    shl edx,cl
    or [rdi+r12],dl
    cmp r9d,[gp10x_gr_ppc_tpc_max]
    jbe .nppc
    mov [gp10x_gr_ppc_tpc_max],r9d
.nppc:
    inc ecx
    cmp ecx,GP10X_GR_PPC_NR
    jb .ppc
    lea r8,[rsi+0x4000]
.tpc:
    test r14d,r14d
    jz .gdone
    GP10X_ST r8+0x508,0xffffffff
    GP10X_ST r8+0x50c,0xffffffff
    GP10X_ST r8+0x224,0xc0000000
    GP10X_ST r8+0x084,0xc0000000
    GP10X_ST r8+0x430,0xc0000000
    GP10X_ST r8+0x644,0x00dffffe
    GP10X_ST r8+0x64c,0x00000105
    GP10X_ST r8+0x48c,0xc0000000
    add r8,0x800
    dec r14d
    jmp .tpc
.gdone:
    GP10X_ST rsi+0x2c90,0xffffffff
    GP10X_ST rsi+0x2c94,0xffffffff
    inc r12d
    jmp .gpc
.rop:
    xor r12d,r12d
.rl:
    cmp r12d,[gp10x_gr_rop_nr]
    jae .out
    mov edx,r12d
    shl edx,10
    lea rsi,[rbx+rdx+0x410000]
    GP10X_ST rsi+0x144,0x40000000
    GP10X_ST rsi+0x070,0x40000000
    GP10X_ST rsi+0x204,0xffffffff
    GP10X_ST rsi+0x208,0xffffffff
    inc r12d
    jmp .rl
.out:
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

gp10x_gr_mmu:
    push rbx
    call gp10x_vr_page
    shr rax,8
    mov rbx,[gpu_bar0]
    mov [rbx+0x100cc8],eax
    call gp10x_vr_page
    shr rax,8
    mov rbx,[gpu_bar0]
    mov [rbx+0x100ccc],eax
    and dword [rbx+0x100cc4],~0x00060000
    mov eax,[rbx+0x100c80]
    and eax,0xf0001fff
    mov [rbx+0x418880],eax
    mov dword [rbx+0x418890],0
    mov dword [rbx+0x418894],0
    mov eax,[rbx+0x100cc8]
    mov [rbx+0x4188b4],eax
    mov eax,[rbx+0x100ccc]
    mov [rbx+0x4188b8],eax
    mov eax,[rbx+0x100cc4]
    mov [rbx+0x4188b0],eax
    pop rbx
    ret

gp10x_gr_idle:
    mov edi,0x400700
    call gp10x_rd
    GP10X_WAIT 0x40060c,1,0
    ret

; rsi=av pairs (addr,data), ecx=count; direct register writes
gp10x_gr_mmio:
    mov rdx,[gpu_bar0]
.l:
    test ecx,ecx
    jz .o
    mov eax,[rsi]
    mov r8d,[rsi+4]
    mov [rdx+rax],r8d
    add rsi,8
    dec ecx
    jmp .l
.o:
    ret

; rsi=aiv triples (addr,index,data), ecx=count; direct register writes
gp10x_gr_mmio_aiv:
    mov rdx,[gpu_bar0]
.l:
    test ecx,ecx
    jz .o
    mov eax,[rsi]
    mov r8d,[rsi+8]
    mov [rdx+rax],r8d
    add rsi,12
    dec ecx
    jmp .l
.o:
    ret

; rsi=av pairs (bundle addr,data), ecx=count; sw_bundle_init replay through ICMD
gp10x_gr_icmd:
    push rbx
    push r12
    push r13
    mov r12,rsi
    mov r13d,ecx
    GP10X_WR 0x400208,0x80000000
    mov eax,1
.l:
    test r13d,r13d
    jz .done
    mov edi,0x400204
    mov esi,[r12+4]
    call gp10x_wr
    mov edi,0x400200
    mov esi,[r12]
    call gp10x_wr
    mov eax,[r12]
    cmp ax,0xe100
    jne .w
    call gp10x_gr_idle
    GP10X_NZ 0x79,.done
.w:
    GP10X_WAIT 0x400700,4,0
    GP10X_NZ 0x7a,.done
    add r12,8
    dec r13d
    jmp .l
.done:
    mov rbx,[gpu_bar0]
    mov dword [rbx+0x400208],0
    pop r13
    pop r12
    pop rbx
    ret

; rsi=av pairs (class|method<<16,data), ecx=count; sw_method_init replay through MTHD
gp10x_gr_mthd:
    push r12
    push r13
    mov r12,rsi
    mov r13d,ecx
.l:
    test r13d,r13d
    jz .done
    mov edi,0x40448c
    mov esi,[r12+4]
    call gp10x_wr
    mov esi,[r12]
    or esi,0x80000000
    mov edi,0x404488
    call gp10x_wr
    add r12,8
    dec r13d
    jmp .l
.done:
    pop r13
    pop r12
    ret

gp10x_gr_init:
    push rbx
    GP10X_WR 0x400500,0
    call gp10x_gr_mmu
    lea rsi,[gp10x_fw_sw_nonctx]
    mov ecx,(gp10x_fw_sw_nonctx_end-gp10x_fw_sw_nonctx)/8
    call gp10x_gr_mmio
    GP10X_WAIT GP10X_GR_BUSY,1,0
    GP10X_NZ 0x70,.out
    call gp10x_gr_layout
    GP10X_NZ 0x7c,.out
    GP10X_WR 0x400500,0x00010001
    GP10X_WR 0x400100,0xffffffff
    GP10X_WR 0x40013c,0xffffffff
    GP10X_WR 0x400124,2
    GP10X_WR 0x409c24,0x000e0002
    GP10X_WR 0x405848,0xc0000000
    mov rax,[gpu_bar0]
    or dword [rax+0x40584c],1
    GP10X_WR 0x404000,0xc0000000
    GP10X_WR 0x404600,0xc0000000
    GP10X_WR 0x408030,0xc0000000
    GP10X_WR 0x406018,0xc0000000
    GP10X_WR 0x404490,0xc0000000
    GP10X_WR 0x407020,0x40000000
    GP10X_WR 0x405840,0xc0000000
    GP10X_WR 0x405844,0x00ffffff
    GP10X_WR 0x40011c,0xffffffff
    GP10X_WR 0x400134,0xffffffff
    GP10X_WR 0x400108,0xffffffff
    GP10X_WR 0x400138,0xffffffff
    GP10X_WR 0x400118,0xffffffff
    GP10X_WR 0x400130,0xffffffff
    call gp10x_gr_exceptions
    GP10X_WR GP10X_GR_FECS_STATUS,0
    GP10X_WR GP10X_FLCN_GPCCS+GP10X_FLCN_DMACTL,0
    GP10X_WR GP10X_FLCN_FECS+GP10X_FLCN_DMACTL,0
    mov edi,GP10X_FLCN_GPCCS
    call gp10x_flcn_start
    mov edi,GP10X_FLCN_FECS
    call gp10x_flcn_start
    GP10X_WAIT GP10X_GR_FECS_STATUS,1,1
    test eax,eax
    jz .out
    GP10X_WR GP10X_GR_FECS_STATUS,0
    GP10X_WR GP10X_GR_FECS_ARG,0x7fffffff
    GP10X_WR GP10X_GR_FECS_METHOD,0x21
    xor edi,edi
    mov esi,0x10
    call gp10x_fecs_cmd
    mov [gp10x_gr_ctx_size],rax
    test eax,eax
    jz .out
    xor edi,edi
    mov esi,0x16
    call gp10x_fecs_cmd
    mov [gp10x_gr_zcull_size],rax
    test eax,eax
    jz .out
    xor edi,edi
    mov esi,0x25
    call gp10x_fecs_cmd
    mov [gp10x_gr_pm_size],rax
    test eax,eax
    setnz al
    movzx eax,al
.out:
    pop rbx
    ret
