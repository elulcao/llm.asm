q8_prepare_host:
    %if (QWEN_BASE & 0x1fffff) || QWEN_BASE + QWEN_BYTES > 0x100000000
        %error "Direct weights require a 2 MiB aligned base and a single high address word"
    %endif
    ; One leaf table per 2 MiB and one directory per 512 MiB are reserved below user VRAM.
    mov rax,[gp10x_vr_cur]
    add rax,4095
    and rax,-4096
    add rax,4096 * (((QWEN_BYTES+0x1fffff)>>21) + ((QWEN_BASE+QWEN_BYTES+0x1fffffff)>>29))
%ifdef QWEN_TUNED
    mov byte [q8_why],GPU_HOST_SPACE
%endif
    cmp rax,GP10X_VR_USER_BASE
    ja .failed
    mov rdi,[gp10x_root_gr]
    mov esi,QWEN_BASE
    mov edx,QWEN_BYTES
%ifdef QWEN_TUNED
    mov byte [q8_why],GPU_HOST_MAP
%endif
    call gp10x_map_host
    test eax,eax
    jz .failed
    mov rdi,[gp10x_root_gr]
%ifdef QWEN_TUNED
    mov byte [q8_why],GPU_HOST_FLUSH
%endif
    call gp10x_mmu_flush
    test eax,eax
    jz .failed
%ifdef QWEN_TUNED
    mov byte [q8_why],0
%endif
    mov eax,1
    ret
.failed:
    xor eax,eax
    ret

%ifdef QWEN_TUNED
; The PCI capability list is bounded even if a device reports a cycle.
q8_read_link:
    mov edi,[q8_gpu_bdf]
    mov esi,4
    call pci_read32
    test eax,1 << 20
    jz .missing
    mov esi,0x34
    call pci_read32
    mov ecx,48
.next:
    mov esi,eax
    and esi,0xfc
    cmp esi,0x40
    jb .missing
    call pci_read32
    cmp al,0x10
    je .link
    shr eax,8
    dec ecx
    jnz .next
.missing:
    xor eax,eax
    ret
.link:
    cmp esi,0xec
    ja .missing
    add esi,0x10
    call pci_read32
    shr eax,16
    and eax,0x3ff
    test al,15
    jz .missing
    cmp eax,0x20f
    ja .missing
    cmp eax,16
    jb .missing
    ret

q8_start_backend:
    cmp byte [q8_why],0
    jne q8_select_backend
    say qwen_copy
    jmp q8_init
%endif

; Only completed GPU passes are eligible for selection.
q8_select_backend:
    mov qword [q8_gpu_ticks],0
%ifdef QWEN_TUNED
    mov dword [q8_link],0
    cmp byte [q8_why],0
    jne .cpu
%else
    call q8_prepare_host
    test eax,eax
    jz .cpu
%endif
.gpu:
    ; Position zero is overwritten by the first prompt.
    call .measure
    cmp byte [q8_cpu],0
    jne .cpu
    mov [q8_gpu_ticks],rax
%ifdef QWEN_TUNED
    ; Link status is sampled outside the timed interval before CPU benchmarking.
    call q8_read_link
    mov [q8_link],eax
%endif
.cpu:
    mov r12,[q8_gpu_ticks]
%ifdef QWEN_TUNED
    mov byte [q8_packed],0
    mov byte [q8_schedule],0
    mov byte [q8_numa],0
    mov qword [q8_static_ticks],0
    mov qword [q8_numa_ticks],0
%endif
    mov byte [q8_cpu],1
    call .measure
    mov [q8_cpu_ticks],rax
%ifdef QWEN_TUNED
    mov [q8_float_ticks],rax
    ; The original floating point path is retained on a tie.
    mov byte [q8_packed],1
    call .measure
    mov [q8_packed_ticks],rax
    cmp rax,[q8_cpu_ticks]
    jb .packed
    mov byte [q8_packed],0
    jmp .bytes
.packed:
    mov [q8_cpu_ticks],rax
.bytes:
    cmp byte [q8_has_ssse3],0
    je .compare
    movzx r14d,byte [q8_packed]
    mov byte [q8_packed],2
    call .measure
    mov [q8_byte_ticks],rax
    cmp rax,[q8_cpu_ticks]
    jb .faster
    mov [q8_packed],r14b
    jmp .compare
.faster:
    mov [q8_cpu_ticks],rax
.compare:
    cmp byte [q8_packed],0
    je .finish
    cmp dword [smp_cores],2
    jb .finish
    ; Scheduling is compared with the winning packed kernel and the same position zero input.
    xor r14d,r14d
    mov byte [q8_schedule],1
    call .measure
    mov [q8_wide_ticks],rax
    cmp rax,[q8_cpu_ticks]
    jae .static
    mov [q8_cpu_ticks],rax
    mov r14b,1
.static:
    mov byte [q8_schedule],2
    call .measure
    mov [q8_static_ticks],rax
    cmp rax,[q8_cpu_ticks]
    jae .restore
    mov [q8_cpu_ticks],rax
    mov r14b,2
.restore:
    mov [q8_schedule],r14b
    cmp byte [q8_numa_ready],0
    je .finish
    ; Queue contention and row ownership can change when reads are local to both sockets.
    mov byte [q8_numa],1
    mov byte [q8_schedule],0
    mov qword [q8_numa_ticks],-1
.local:
    call .measure
    cmp rax,[q8_numa_ticks]
    jae .next
    mov [q8_numa_ticks],rax
    mov cl,[q8_schedule]
    mov [q8_numa_schedule],cl
.next:
    inc byte [q8_schedule]
    cmp byte [q8_schedule],3
    jb .local
    mov rax,[q8_numa_ticks]
    cmp rax,[q8_cpu_ticks]
    jae .single
    mov [q8_cpu_ticks],rax
    mov r14b,[q8_numa_schedule]
    jmp .winner
.single:
    mov byte [q8_numa],0
.winner:
    mov [q8_schedule],r14b
.finish:
    mov rax,[q8_cpu_ticks]
%endif
    test r12,r12
    jz .selected
    cmp rax,r12
    jb .selected
    mov byte [q8_cpu],0
    say .direct
    ret
.selected:
    say .selected_cpu
    ret
.measure:
    lfence
    call gp10x_tsc
    mov r13,rax
    xor edi,edi
    xor esi,esi
    mov edx,1
    call transformer_forward
    lfence
    call gp10x_tsc
    sub rax,r13
    ret
.direct: db `SM61 projections selected.\r\n`,0
.selected_cpu: db `CPU projections selected.\r\n`,0

section .bss
q8_gpu_ticks: resq 1
q8_cpu_ticks: resq 1
%ifdef QWEN_TUNED
q8_fb_remap: resd 1
q8_fb_mode: resd 1
q8_gpu_bdf: resd 1
q8_link: resd 1
q8_wide_ticks: resq 1
q8_static_ticks: resq 1
q8_numa_ticks: resq 1
q8_float_ticks: resq 1
q8_packed_ticks: resq 1
q8_byte_ticks: resq 1
q8_numa_schedule: resb 1
q8_fb_sampled: resb 1
q8_has_ssse3: resb 1
q8_packed: resb 1
%endif
section .text
