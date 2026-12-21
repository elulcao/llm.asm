; BIOS HAL for the driver payload: config writes, BAR sizing and assignment, E820 frames, PIT-calibrated delay, GPU probe.
%define UC_BITS 0x18
%define WC_BITS 0x80
; 96 frames cover 36 GB of 2 MiB leaves above 4 GiB (36 tables + 1 directory pointer table) plus BAR mappings.
%define BIOS_PT_PAGES 96

; EDI = bdf, ESI = offset, R8D = value.
pci_write32:
    call pci_cfg_select
    mov eax,r8d
    out dx,eax
    ret

; Writes all ones to a config dword, returns the read-back in EAX and restores the original.
pci_probe_dword:
    push rbx
    call pci_read32
    mov ebx,eax
    mov r8d,-1
    call pci_write32
    call pci_read32
    push rax
    mov r8d,ebx
    call pci_write32
    pop rax
    pop rbx
    ret

; EDI = bdf. Fills bar_len per BAR slot with decode disabled; 64-bit BARs leave the high slot at zero.
pci_size_bars:
    push rbx
    push rbp
    push r12
    mov ebp,edi
    mov esi,4
    call pci_read32
    movzx r12d,ax
    mov r8d,r12d
    and r8d,0xfffc
    call pci_write32
    xor ebx,ebx
.bar:
    cmp ebx,6
    jae .done
    mov edi,ebp
    lea esi,[0x10+rbx*4]
    call pci_read32
    mov r9d,eax
    test r9b,1
    jnz .next
    call pci_probe_dword
    mov r10d,eax
    and r10d,0xfffffff0
    jz .next
    and r9d,6
    mov rax,r10
    cmp r9d,4
    jne .size
    lea esi,[0x14+rbx*4]
    call pci_probe_dword
    shl rax,32
    or rax,r10
.size:
    mov rcx,rax
    neg rcx
    and rax,rcx
    lea rcx,[bar_len]
    mov [rcx+rbx*8],rax
    cmp r9d,4
    jne .next
    inc ebx
.next:
    inc ebx
    jmp .bar
.done:
    mov edi,ebp
    mov esi,4
    mov r8d,r12d
    call pci_write32
    pop r12
    pop rbp
    pop rbx
    ret

; R12 = pci_list record. Places sized BARs that firmware left at zero in a window above E820 RAM below 4 GiB.
pci_assign_bars:
    push rbx
    push rbp
    xor ebx,ebx
.slot:
    cmp ebx,6
    jae .done
    lea rcx,[bar_len]
    mov rbp,[rcx+rbx*8]
    test rbp,rbp
    jz .next
    cmp qword [r12+8+rbx*8],0
    jne .next
    cmp qword [bar_window],0
    jne .have
    call bar_window_init
.have:
    mov rax,[bar_window]
    lea rax,[rax+rbp-1]
    mov rdx,rbp
    neg rdx
    and rax,rdx
    lea rdx,[rax+rbp]
    mov rcx,0xfe000000
    cmp rdx,rcx
    ja fail
    mov [bar_window],rdx
    mov [r12+8+rbx*8],rax
    mov edi,[r12]
    lea esi,[0x10+rbx*4]
    call pci_read32
    mov ecx,eax
    and ecx,0xf
    or ecx,[r12+8+rbx*8]
    mov r8d,ecx
    call pci_write32
    test cl,4
    jz .next
    lea esi,[0x14+rbx*4]
    mov r8d,[r12+8+rbx*8+4]
    call pci_write32
.next:
    inc ebx
    jmp .slot
.done:
    pop rbp
    pop rbx
    ret

bar_window_init:
    xor ecx,ecx
    xor eax,eax
.e:
    cmp ecx,[abs BIOS_E820_COUNT]
    jae .set
    imul edx,ecx,24
    inc ecx
    mov r8,[BIOS_E820_ENTRIES+rdx]
    mov r9d,0xc0000000
    cmp r8,r9
    jae .e
    add r8,[BIOS_E820_ENTRIES+rdx+8]
    cmp r8,rax
    cmova rax,r8
    jmp .e
.set:
    add rax,0xffffff
    and rax,-0x1000000
    mov [bar_window],rax
    ret

; RAX = next free 4 KiB frame of E820 usable RAM below 4 GiB and above the payload, 0 when exhausted.
frame_alloc:
    push rcx
    push rdx
    mov rax,[alloc_next]
.check:
    cmp rax,[alloc_limit]
    jb .take
    mov ecx,[alloc_idx]
    cmp ecx,[abs BIOS_E820_COUNT]
    jae .empty
    inc dword [alloc_idx]
    imul edx,ecx,24
    cmp dword [BIOS_E820_ENTRIES+rdx+16],1
    jne .check
    mov rax,[BIOS_E820_ENTRIES+rdx]
    mov rcx,[BIOS_E820_ENTRIES+rdx+8]
    add rcx,rax
    lea rdx,[bss_end+4095]
    and rdx,-4096
    cmp rax,rdx
    cmovb rax,rdx
    mov rdx,0x100000000
    cmp rcx,rdx
    cmova rcx,rdx
    and rcx,-4096
    add rax,4095
    and rax,-4096
    mov [alloc_limit],rcx
    jmp .check
.take:
%ifdef QWEN_BYTES
    cmp rax,0x4000000
    jae .empty
%endif
    lea rdx,[rax+4096]
    mov [alloc_next],rdx
    pop rdx
    pop rcx
    ret
.empty:
    xor eax,eax
    pop rdx
    pop rcx
    ret

; Page-table pool: consecutive frames from frame_alloc feed pt_alloc.
pt_pool_init:
    mov rax,cr3
    and rax,-4096
    mov [pt_base],rax
    call frame_alloc
    test rax,rax
    jz fail
    mov [pt_next],rax
    mov r12,rax
    mov r13d,BIOS_PT_PAGES-1
.more:
    add r12,4096
    call frame_alloc
    cmp rax,r12
    jne fail
    dec r13d
    jnz .more
    lea rax,[r12+4096]
    mov [pt_limit],rax
    ret

; Stage 2 may map 4 GiB with 1 GiB leaves; pte_slot only splits 2 MiB leaves.
split_1g_pages:
    mov rbx,[pt_base]
    mov rbx,[rbx]
    and rbx,-4096
    xor ecx,ecx
.l:
    mov rdx,[rbx+rcx*8]
    test dl,0x80
    jz .next
    mov r8,rdx
    call pt_alloc
    mov rdi,rax
    and r8,-0x40000000
    or r8,0x83
    mov edx,512
.fill:
    mov [rdi],r8
    add rdi,8
    add r8,0x200000
    dec edx
    jnz .fill
    or al,3
    mov [rbx+rcx*8],rax
.next:
    inc ecx
    cmp ecx,4
    jb .l
    ret

; Identity-maps every usable E820 range above 4 GiB write-back with 2 MiB leaves and records each mapped range for high_alloc.
map_high_ram:
    push rbx
    push r12
    xor ebx,ebx
.e:
    cmp ebx,[abs BIOS_E820_COUNT]
    jae .done
    imul edx,ebx,24
    inc ebx
    cmp dword [BIOS_E820_ENTRIES+rdx+16],1
    jne .e
    mov rsi,[BIOS_E820_ENTRIES+rdx]
    mov rax,[BIOS_E820_ENTRIES+rdx+8]
    add rax,rsi
    jc fail
    and rax,-0x200000
    add rsi,0x1fffff
    jc fail
    and rsi,-0x200000
    mov rdx,0x100000000
    cmp rsi,rdx
    cmovb rsi,rdx
    cmp rax,rsi
    jbe .e
    mov r12d,[high_count]
    cmp r12d,BIOS_E820_MAX
    jae fail
    shl r12d,4
    lea rdx,[high_ranges]
    add r12,rdx
    mov [r12],rsi
    mov [r12+8],rax
    inc dword [high_count]
    sub rax,rsi
    shr rax,12
    mov r8,rax
    mov rdi,rsi
    xor r9d,r9d
    call map_pages
    jmp .e
.done:
    pop r12
    pop rbx
    ret

; RSI = bytes. RAX = 64-byte aligned identity-mapped address above 4 GiB, 0 when exhausted. Callers keep the result in 64-bit registers.
high_alloc:
    push rcx
    push rdx
    add rsi,63
    and rsi,-64
    xor ecx,ecx
    lea rdx,[high_ranges]
.range:
    cmp ecx,[high_count]
    jae .none
    mov rax,[rdx]
    lea r8,[rax+rsi]
    cmp r8,rax
    jb .next
    cmp r8,[rdx+8]
    ja .next
    mov [rdx],r8
    pop rdx
    pop rcx
    ret
.next:
    inc ecx
    add rdx,16
    jmp .range
.none:
    xor eax,eax
    pop rdx
    pop rcx
    ret

; Sums usable E820 RAM into ram_total_mib.
ram_total:
    xor ecx,ecx
    xor eax,eax
.e:
    cmp ecx,[abs BIOS_E820_COUNT]
    jae .done
    imul edx,ecx,24
    inc ecx
    cmp dword [BIOS_E820_ENTRIES+rdx+16],1
    jne .e
    add rax,[BIOS_E820_ENTRIES+rdx+8]
    jmp .e
.done:
    shr rax,20
    mov [ram_total_mib],eax
    ret

report_e820:
    xor ebx,ebx
.e:
    cmp ebx,[abs BIOS_E820_COUNT]
    jae .done
    imul edx,ebx,24
    lea rbp,[BIOS_E820_ENTRIES+rdx]
    field k_e820,[rbp]
    field k_len,[rbp+8]
    say k_type
    mov eax,[rbp+16]
    call hex32
    call nl
    inc ebx
    jmp .e
.done:
    ret

; TSC ticks per microsecond from one 11932 count PIT channel 2 interval (about 10 ms).
pit_calibrate:
    in al,0x61
    and al,0xfc
    out 0x61,al
    mov al,0xb0
    out 0x43,al
    mov al,11932&0xff
    out 0x42,al
    mov al,11932>>8
    out 0x42,al
    in al,0x61
    or al,1
    out 0x61,al
    rdtsc
    shl rdx,32
    or rax,rdx
    mov r8,rax
.wait:
    in al,0x61
    test al,0x20
    jz .wait
    rdtsc
    shl rdx,32
    or rax,rdx
    sub rax,r8
    xor edx,edx
    mov ecx,10000
    div rcx
    test rax,rax
    jnz .ok
    inc eax
.ok:
    mov [tsc_per_us],rax
    ret

; EDI = microseconds.
udelay:
    push rax
    push rdx
    push r8
    mov r8d,edi
    imul r8,[tsc_per_us]
    rdtsc
    shl rdx,32
    or rax,rdx
    add r8,rax
.spin:
    pause
    rdtsc
    shl rdx,32
    or rax,rdx
    cmp rax,r8
    jb .spin
    pop r8
    pop rdx
    pop rax
    ret

%ifdef BIOS_ETHERNET_DIAGNOSTICS
; BAR0 (64 KiB) is mapped uncached only outside usable RAM and below 4 GiB.
bcm5761_map:
    test edi,0xffff
    jnz .invalid
    cmp rdi,0x40000000
    jb .invalid
    mov eax,0xfff00000
    cmp rdi,rax
    jae .invalid
    mov ecx,[abs BIOS_E820_COUNT]
    test ecx,ecx
    jz .invalid
    cmp ecx,BIOS_E820_MAX
    ja .invalid
    mov esi,BIOS_E820_ENTRIES
    lea r8,[rdi+0x10000]
.region:
    cmp dword [rsi+16],1
    jne .next
    mov rax,[rsi]
    cmp rax,r8
    jae .next
    add rax,[rsi+8]
    jc .invalid
    cmp rax,rdi
    ja .invalid
.next:
    add esi,24
    loop .region
    mov rax,[pt_next]
    cmp rax,[pt_limit]
    jae .invalid
    push rdi
    mov rsi,rdi
    mov r8d,16
    mov r9d,UC_BITS
    call map_pages
    pop rax
    mov ecx,16
.flush:
    invlpg [rax]
    add rax,4096
    loop .flush
    sub rax,0x10000
    ret
.invalid:
    xor eax,eax
    ret
%endif

; Locates the GPU in pci_list, assigns BARs if needed, maps them UC and runs the driver.
gpu_probe:
    push rbx
    push r12
    push r13
    push r14
    lea r12,[pci_list]
    mov r13d,[pci_count]
    xor ebx,ebx
.find:
    cmp ebx,r13d
    jae .none
    mov eax,[r12+4]
    call gpu_match_pci_id
    test rax,rax
    jnz .found
    add r12,64
    inc ebx
    jmp .find
.none:
    say k_no_gpu
    xor eax,eax
    jmp .out
.found:
    mov edi,[r12]
    call pci_size_bars
    call pci_assign_bars
    mov edi,[r12]
    mov esi,4
    call pci_read32
    movzx r8d,ax
    or r8d,6
    call pci_write32
    mov edi,1000
    call udelay
    xor r14d,r14d
.map:
    lea rcx,[bar_len]
    mov r8,[rcx+r14*8]
    shr r8,12
    jz .skip
    mov rdi,[r12+8+r14*8]
    test rdi,rdi
    jz .skip
    mov rsi,rdi
    mov r9d,UC_BITS
    call map_pages
.skip:
    inc r14d
    cmp r14d,6
    jb .map
    call install_pat
%ifdef QWEN_TUNED
    mov eax,[r12]
    mov [q8_gpu_bdf],eax
%endif
    mov rax,[r12+8]
    mov [gpu_bar0],rax
    field k_bar0,rax
    mov rax,[r12+16]
    mov [gpu_bar1],rax
    field k_bar1,rax
    mov rax,[r12+32]
    mov [gpu_bar3],rax
    field k_bar3,rax
    call nl
    call driver_init_hw
.out:
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

k_e820: db `e820 base=`,0
k_len: db ` len=`,0
k_type: db ` type=`,0
k_no_gpu: db `no supported GPU\r\n`,0
k_bar0: db `BAR0=`,0
k_bar1: db ` BAR1=`,0
k_bar3: db ` BAR3=`,0

section .bss
bar_len: resq 6
bar_window: resq 1
alloc_next: resq 1
alloc_limit: resq 1
alloc_idx: resd 1
ram_total_mib: resd 1
high_count: resd 1
high_ranges: resq 2*BIOS_E820_MAX
tsc_per_us: resq 1
section .text
