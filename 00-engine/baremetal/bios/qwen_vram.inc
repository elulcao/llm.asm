%define GPU_RANGE 5
%define GPU_TABLE_SPACE 6
%define GPU_TAG 7
%define GPU_SLOT 8
%define GPU_FLUSH 9
%define GPU_HOST_SPACE 10
%define GPU_HOST_MAP 11
%define GPU_HOST_FLUSH 12
%define GPU_RESULT 13
%define GPU_CACHE_MISS 14
%define GPU_ALIGNMENT 15
%define GPU_TABLE_READ 16
%define GPU_RELEASE 17
%define GPU_RUNLIST 18
%define GPU_INIT 19
%define GPU_SELF_TEST 20
%define GPU_ALLOC 21

section .bss
q8_tag_addr: resd 1
q8_tag_read: resd 1
section .text
; A separate PD2 slot is used for the model so the driver's 2 MiB mappings are unchanged.
%define QWEN_CACHE_VA 0x4000000000

; Model mappings are installed only after channel submission and model validation.
q8_prepare_weights:
    mov qword [q8_end],0
    mov rdi,[qwen_header+HDR_OFF_FINAL_NORM]
    sub rdi,[qwen_header+HDR_OFF_EMBED]
    mov byte [q8_why],GPU_ALIGNMENT
    test edi,(4*VEC_THREADS)-1
    jnz .done
    xor esi,esi
    call driver_alloc
    test rax,rax
    jz q8_prepare_host
    call q8_map_cache
    test rax,rax
    jnz .cached
    cmp byte [q8_why],GPU_TAG
    je q8_prepare_host
.done:
    ret
.cached:
    mov rcx,[qwen_header+HDR_OFF_EMBED]
    mov [q8_start],rcx
    add rdi,rcx
    mov [q8_end],rdi
    sub rax,rcx
    mov [q8_weights],rax
    ret

; RDI contains the allocated byte count and RAX returns the GPU address or zero.
q8_map_cache:
    push rbx
    push rbp
    push r12
    push r13
    push r14
    push r15
    push rdi
    mov byte [q8_why],GPU_RANGE
    mov r12,[m2_vram_base]
    mov r13,[m2_vram_cur]
    cmp r13,r12
    jbe .fail
    sub r13,r12
    cmp r13,rdi
    jne .fail
    test r12d,4095
    jnz .fail
    mov byte [q8_why],GPU_TABLE_SPACE
    ; Space is reserved for leaf tables, PD0 directories and the two upper levels.
    lea rax,[r13+0x1fffff]
    shr rax,21
    lea rcx,[r13+0x1fffffff]
    shr rcx,29
    lea rax,[rax+rcx+2]
    shl rax,12
    add rax,[gp10x_vr_cur]
    add rax,4095
    and rax,-4096
    cmp rax,GP10X_VR_USER_BASE
    ja .fail
    ; Address tags are checked across the allocation before a GPU write is submitted.
    xor ebx,ebx
.tag:
    lea rdi,[r12+rbx]
    mov esi,edi
    xor esi,0xa55a5aa5
    call gp10x_vw32
    ; A rejected first access stops the probe before the remaining windows are touched.
    test rbx,rbx
    jnz .advance
    call gp10x_vr32
    xor eax,0xa55a5aa5
    cmp rax,rdi
    jne .tag_failed
.advance:
    add rbx,0x200000
    cmp rbx,r13
    jb .tag
    ; All tags are verified before any cache mapping is published.
    xor ebx,ebx
.verify:
    lea rdi,[r12+rbx]
    call gp10x_vr32
    xor eax,0xa55a5aa5
    cmp rax,rdi
    jne .tag_failed
    add rbx,0x200000
    cmp rbx,r13
    jb .verify
    xor ebx,ebx
.table:
    mov byte [q8_why],GPU_SLOT
    mov rdi,[gp10x_root_gr]
    mov rsi,QWEN_CACHE_VA
    add rsi,rbx
    call gp10x_pd0_slot
    mov r14,rax
    mov rdi,rax
    call gp10x_vr32
    test eax,eax
    jnz .fail
    lea rdi,[r14+8]
    call gp10x_vr32
    test eax,eax
    jnz .fail
    call gp10x_vr_page
    mov rbp,rax
    mov r15,rax
.page:
    mov rdi,r15
    lea rsi,[r12+rbx]
    shr rsi,4
    or rsi,GP10X_PTE_VALID
    call gp10x_vw64
    add r15,8
    add rbx,4096
    cmp rbx,r13
    jae .publish
    test ebx,0x1fffff
    jnz .page
.publish:
    lea rdi,[r14+8]
    mov rsi,rbp
    shr rsi,4
    or rsi,GP10X_PDE_VRAM
    call gp10x_vw64
    call gp10x_vr32
    mov rdx,rbp
    shr rdx,4
    or edx,GP10X_PDE_VRAM
    cmp eax,edx
    jne .verify_failed
    mov rdi,rbp
    call gp10x_vr32
    lea rdx,[rbx-1]
    and rdx,-0x200000
    add rdx,r12
    shr rdx,4
    or edx,GP10X_PTE_VALID
    cmp eax,edx
    jne .verify_failed
    cmp rbx,r13
    jb .table
    mov rdi,[gp10x_root_gr]
    mov byte [q8_why],GPU_FLUSH
    call gp10x_mmu_flush
    test eax,eax
    jz .fail
    mov byte [q8_why],0
    mov rax,QWEN_CACHE_VA
    jmp .out
.verify_failed:
    mov byte [q8_why],GPU_TABLE_READ
    jmp .fail
.tag_failed:
    mov byte [q8_why],GPU_TAG
    mov [q8_tag_addr],edi
    mov [q8_tag_read],eax
.fail:
    xor eax,eax
.out:
    pop rdi
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbp
    pop rbx
    ret
