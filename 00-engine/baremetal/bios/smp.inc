; ACPI topology inventory for /cpu and AP startup: MADT processors, local APIC mode and SRAT memory ranges.
%define SMP_SRAT_MAX 16
%define SMP_SEAL 0x10000
%define SMP_ST_IDLE 0
%define SMP_ST_OK 1
%define SMP_ST_SINGLE 2
%define SMP_ST_NO_APIC 3
%define SMP_ST_HIGH_APIC 4
%define SMP_ST_MISSING 5
%include "bios/smp_queue.inc"

; RAX = RSDP address or 0. Scans the first KiB of the EBDA, then 0xE0000-0xFFFFF on 16-byte boundaries.
acpi_find_rsdp:
    movzx esi,word [abs 0x40e]
    shl esi,4
    jz .bios
    lea edi,[rsi+1024]
    call .scan
    test eax,eax
    jnz .out
.bios:
    mov esi,0xe0000
    mov edi,0x100000
.scan:
    cmp dword [rsi],'RSD '
    jne .next
    cmp dword [rsi+4],'PTR '
    jne .next
    xor eax,eax
    xor ecx,ecx
.sum:
    add al,[rsi+rcx]
    inc ecx
    cmp ecx,20
    jb .sum
    test al,al
    jnz .next
    mov eax,esi
    ret
.next:
    add esi,16
    cmp esi,edi
    jb .scan
    xor eax,eax
.out:
    ret

; ESI = table address. EAX = length when the byte sum is zero and the length is sane, else 0.
acpi_table_len:
    mov ecx,[rsi+4]
    cmp ecx,36
    jb .bad
    cmp ecx,0x100000
    ja .bad
    mov edx,ecx
    xor eax,eax
.sum:
    add al,[rsi+rdx-1]
    dec edx
    jnz .sum
    test al,al
    jnz .bad
    mov eax,ecx
    ret
.bad:
    xor eax,eax
    ret

; Fills smp_* counters from the RSDT or XSDT. Pointers at or above 4 GiB are ignored because only RAM is mapped there.
smp_discover:
    push rbx
    push r12
    push r13
    mov dword [smp_cpus],0
    mov dword [smp_x2apic_entries],0
    mov dword [smp_ranges],0
    mov dword [smp_cpu_doms],0
    mov dword [smp_id_count],0
    mov byte [smp_found],0
    call acpi_find_rsdp
    test eax,eax
    jz .out
    mov ebx,eax
    mov r12d,4
    mov esi,[rbx+16]
    cmp byte [rbx+15],2
    jb .root
    mov rax,[rbx+24]
    mov rdx,0x100000000
    cmp rax,rdx
    jae .root
    test eax,eax
    jz .root
    mov esi,eax
    mov r12d,8
.root:
    test esi,esi
    jz .out
    mov rbx,rsi
    call acpi_table_len
    test eax,eax
    jz .out
    mov byte [smp_found],1
    lea r13d,[rax-36]
    shr r13d,2
    cmp r12d,8
    jne .entry_count
    shr r13d,1
.entry_count:
    lea rbx,[rbx+36]
.table:
    test r13d,r13d
    jz .out
    dec r13d
    mov esi,[rbx]
    mov eax,[rbx+4]
    cmp r12d,8
    jne .have
    test eax,eax
    jnz .skip
.have:
    add rbx,r12
    test esi,esi
    jz .table
    mov ecx,[rsi]
    cmp ecx,'APIC'
    je .madt
    cmp ecx,'SRAT'
    je .srat
    jmp .table
.skip:
    add rbx,r12
    jmp .table
.madt:
    call acpi_table_len
    test eax,eax
    jz .table
    call smp_parse_madt
    jmp .table
.srat:
    call acpi_table_len
    test eax,eax
    jz .table
    call smp_parse_srat
    jmp .table
.out:
    pop r13
    pop r12
    pop rbx
    ret

; ESI = MADT, EAX = length. Counts enabled type 0 (xAPIC) and type 9 (x2APIC) processor entries.
smp_parse_madt:
    lea edi,[rsi+rax]
    add esi,44
.entry:
    lea eax,[rsi+2]
    cmp eax,edi
    ja .done
    movzx ecx,byte [rsi+1]
    cmp ecx,2
    jb .done
    lea eax,[rsi+rcx]
    cmp eax,edi
    ja .done
    movzx edx,byte [rsi]
    test edx,edx
    jz .lapic
    cmp edx,9
    jne .next
    cmp ecx,16
    jb .next
    test byte [rsi+8],1
    jz .next
    inc dword [smp_x2apic_entries]
    inc dword [smp_cpus]
    mov eax,[rsi+4]
    call smp_add_id
    jmp .next
.lapic:
    cmp ecx,8
    jb .next
    test byte [rsi+4],1
    jz .next
    inc dword [smp_cpus]
    movzx eax,byte [rsi+3]
    call smp_add_id
.next:
    add esi,ecx
    jmp .entry
.done:
    ret

; EAX = APIC ID. Appends to smp_ids while room remains; clobbers EDX and R8.
smp_add_id:
    mov edx,[smp_id_count]
    cmp edx,BIOS_MAX_CPUS
    jae .full
    lea r8,[smp_ids]
    mov [r8+rdx*4],eax
    inc dword [smp_id_count]
.full:
    ret

; ESI = SRAT, EAX = length. Records enabled type 1 memory affinity ranges as domain, base, length.
smp_parse_srat:
    lea edi,[rsi+rax]
    add esi,48
.entry:
    lea eax,[rsi+2]
    cmp eax,edi
    ja .done
    movzx ecx,byte [rsi+1]
    cmp ecx,2
    jb .done
    lea eax,[rsi+rcx]
    cmp eax,edi
    ja .done
    cmp byte [rsi],0
    je .cpu_apic
    cmp byte [rsi],2
    je .cpu_x2
    cmp byte [rsi],1
    jne .next
    cmp ecx,40
    jb .next
    test byte [rsi+28],1
    jz .next
    mov eax,[smp_ranges]
    cmp eax,SMP_SRAT_MAX
    jae .done
    shl eax,5
    lea rdx,[smp_srat]
    add rdx,rax
    mov eax,[rsi+2]
    mov [rdx],rax
    mov rax,[rsi+8]
    mov [rdx+8],rax
    mov rax,[rsi+16]
    mov [rdx+16],rax
    inc dword [smp_ranges]
.next:
    add esi,ecx
    jmp .entry
.cpu_apic:
    cmp ecx,16
    jb .next
    test byte [rsi+4],1
    jz .next
    movzx eax,byte [rsi+3]
    movzx edx,byte [rsi+2]
    mov r8d,[rsi+8]
    and r8d,0xffffff00
    or edx,r8d
    jmp .cpu_add
.cpu_x2:
    cmp ecx,24
    jb .next
    test byte [rsi+12],1
    jz .next
    mov eax,[rsi+8]
    mov edx,[rsi+4]
.cpu_add:
    mov r8d,[smp_cpu_doms]
    cmp r8d,BIOS_MAX_CPUS
    jae .next
    lea r9,[smp_cpu_dom]
    mov [r9+r8*8],eax
    mov [r9+r8*8+4],edx
    inc dword [smp_cpu_doms]
    jmp .next
.done:
    ret

; EAX receives the running processor's SRAT domain, with carry set for missing affinity.
smp_current_domain:
    call smp_apic_id
    xor ecx,ecx
    lea rdx,[smp_cpu_dom]
.cpu:
    cmp ecx,[smp_cpu_doms]
    jae .missing
    cmp [rdx+rcx*8],eax
    je .got
    inc ecx
    jmp .cpu
.missing:
    stc
    ret
.got:
    mov eax,[rdx+rcx*8+4]
    clc
    ret

; Local memory is preferred for allocations that may fall back to any high range.
high_alloc_local:
    xor eax,eax
    cmp rsi,-64
    ja .done
    call smp_current_domain
    jc .any
    push rsi
    call high_alloc_domain
    pop rsi
    test rax,rax
    jnz .done
.any:
    push r8
    call high_alloc
    pop r8
.done:
    ret

; RSI bytes are reserved above 4 GiB in domain EAX only, with zero returned on failure.
high_alloc_domain:
    push rbx
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    mov r13d,eax
    mov r12,rsi
    add r12,63
    jc .none
    and r12,-64
    xor ebx,ebx
.srat:
    cmp ebx,[smp_ranges]
    jae .none
    mov eax,ebx
    shl eax,5
    lea rdx,[smp_srat]
    add rdx,rax
    inc ebx
    cmp [rdx],r13
    jne .srat
    mov r8,[rdx+8]
    mov r9,r8
    add r9,[rdx+16]
    jc .srat
    mov rax,0x100000000
    cmp r9,rax
    jbe .srat
    cmp r8,rax
    cmovb r8,rax
    xor ecx,ecx
    lea r10,[high_ranges]
.hr:
    cmp ecx,[high_count]
    jae .srat
    mov rax,[r10]
    mov r11,[r10+8]
    cmp rax,r8
    jae .fit
    lea rax,[r8+63]
    and rax,-64
.fit:
    mov r14,rax
    add r14,r12
    jc .hr_next
    cmp r14,r11
    ja .hr_next
    cmp r14,r9
    ja .hr_next
    mov rdx,[r10]
    cmp rdx,rax
    je .commit
    mov esi,[high_count]
    cmp esi,BIOS_E820_MAX
    jae .commit
    shl esi,4
    lea rcx,[high_ranges]
    add rsi,rcx
    mov [rsi],rdx
    mov [rsi+8],rax
    inc dword [high_count]
.commit:
    mov [r10],r14
    jmp .out
.hr_next:
    inc ecx
    add r10,16
    jmp .hr
.none:
    xor eax,eax
.out:
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rbx
    ret

; Starts every enabled MADT processor and parks it on the work queue; smp_cores stays 1 when any step fails.
smp_init:
    push rbx
    push r12
    push r13
    push r14
    push r15
    mov dword [smp_cores],1
    mov byte [smp_status],SMP_ST_SINGLE
    call smp_discover
    cmp dword [smp_id_count],2
    jb .out
    mov byte [smp_status],SMP_ST_NO_APIC
    mov eax,1
    cpuid
    test edx,0x200
    jz .out
    mov ecx,0x1b
    rdmsr
    test eax,0x800
    jz .out
    test eax,0x400
    setnz byte [smp_x2]
    and eax,-4096
    shl rdx,32
    or rax,rdx
    mov [smp_apic_base],rax
    cmp byte [smp_x2],0
    jne .enable
    mov byte [smp_status],SMP_ST_HIGH_APIC
    mov rdx,0x100000000
    cmp rax,rdx
    jae .out
    mov r15,rax
    mov rdi,rax
    mov rsi,rax
    mov r8d,1
    mov r9d,UC_BITS
    call map_pages
    invlpg [r15]
.enable:
    cmp byte [smp_x2],0
    jne .svr_x2
    mov eax,[r15+0xf0]
    test eax,0x100
    jnz .have_svr
    or eax,0x1ff
    mov [r15+0xf0],eax
    jmp .have_svr
.svr_x2:
    mov ecx,0x80f
    rdmsr
    test eax,0x100
    jnz .have_svr
    or eax,0x1ff
    wrmsr
.have_svr:
    call smp_apic_id
    mov [smp_bsp_id],eax
    call smp_build_idt
    call smp_install_tramp
    mov byte [smp_status],SMP_ST_SINGLE
    mov esi,0x4500
    call smp_ipi_all
    test eax,eax
    jz .out
    mov r12d,eax
    mov edi,10000
    call udelay
    mov esi,0x4600|BIOS_TRAMP_VECTOR
    call smp_ipi_all
    mov edi,200
    call udelay
    mov esi,0x4600|BIOS_TRAMP_VECTOR
    call smp_ipi_all
    mov edi,r12d
    mov esi,200000
    call smp_wait_online
    mov eax,SMP_SEAL
    xchg eax,[smp_ticket]
    mov r13d,eax
    mov byte [smp_status],SMP_ST_MISSING
    mov edi,r13d
    mov esi,50000
    call smp_wait_online
    cmp eax,r13d
    jne .out
    inc eax
    mov [smp_cores],eax
    cmp r13d,r12d
    jne .out
    mov byte [smp_status],SMP_ST_OK
.out:
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

; EAX = APIC ID of the running core (x2APIC ID from leaf 0xB when valid, else the 8-bit initial ID).
smp_apic_id:
    push rbx
    xor eax,eax
    cpuid
    cmp eax,0xb
    jb .leaf1
    mov eax,0xb
    xor ecx,ecx
    cpuid
    test ebx,0xffff
    jz .leaf1
    mov eax,edx
    pop rbx
    ret
.leaf1:
    mov eax,1
    cpuid
    shr ebx,24
    mov eax,ebx
    pop rbx
    ret

; EDI = destination APIC ID, ESI = ICR low dword; xAPIC MMIO or x2APIC MSR 0x830. Clobbers RAX, RCX, RDX.
smp_ipi:
    cmp byte [smp_x2],0
    jne .x2
    mov rdx,[smp_apic_base]
    call .idle
    mov dword [rdx+0x280],0
    mov eax,edi
    shl eax,24
    mov [rdx+0x310],eax
    mov [rdx+0x300],esi
.idle:
    mov ecx,1000000
.poll:
    test dword [rdx+0x300],0x1000
    jz .ret
    pause
    dec ecx
    jnz .poll
.ret:
    ret
.x2:
    mov ecx,0x830
    mov eax,esi
    mov edx,edi
    wrmsr
    ret

; ESI = ICR low. Sends to every listed APIC ID except the BSP, at most BIOS_MAX_CPUS-1 targets. EAX = target count.
smp_ipi_all:
    push rbx
    push r12
    push r13
    mov r12d,esi
    xor ebx,ebx
    xor r13d,r13d
.next:
    cmp ebx,[smp_id_count]
    jae .done
    lea rax,[smp_ids]
    mov edi,[rax+rbx*4]
    inc ebx
    cmp edi,[smp_bsp_id]
    je .next
    cmp r13d,BIOS_MAX_CPUS-1
    jae .done
    inc r13d
    mov esi,r12d
    call smp_ipi
    jmp .next
.done:
    mov eax,r13d
    pop r13
    pop r12
    pop rbx
    ret

; EDI = expected count, ESI = microseconds. EAX = smp_online when it reaches EDI or the TSC deadline passes.
smp_wait_online:
    mov r8d,esi
    imul r8,[tsc_per_us]
    rdtsc
    shl rdx,32
    or rax,rdx
    add r8,rax
.poll:
    mov eax,[smp_online]
    cmp eax,edi
    jae .out
    pause
    rdtsc
    shl rdx,32
    or rax,rdx
    cmp rax,r8
    jb .poll
    mov eax,[smp_online]
.out:
    ret

; Every AP vector lands in ap_fault; gates use IST 0 because the single TSS belongs to the BSP.
smp_build_idt:
    lea rdi,[ap_idt]
    lea rsi,[ap_fault]
    mov ecx,256
.gate:
    mov rax,rsi
    mov [rdi],ax
    mov word [rdi+2],8
    mov word [rdi+4],0x8e00
    shr rax,16
    mov [rdi+6],ax
    shr rax,16
    mov [rdi+8],eax
    add rdi,16
    loop .gate
    mov word [ap_idtr],4095
    lea rax,[ap_idt]
    mov [ap_idtr+2],rax
    ret

; Records the fault in the slot derived from the 16 KiB stack, then parks without printing.
ap_fault:
    cli
    lea rax,[ap_stacks]
    mov rcx,rsp
    sub rcx,rax
    shr rcx,14
    cmp ecx,BIOS_MAX_CPUS
    jae .park
    lea rax,[smp_ap_err]
    mov byte [rax+rcx],1
    lock inc dword [smp_faults]
.park:
    hlt
    jmp .park

smp_install_tramp:
    lea rsi,[ap_tramp_start]
    mov edi,BIOS_TRAMP
    mov ecx,ap_tramp_end-ap_tramp_start
    rep movsb
    mov rax,[pt_base]
    mov [abs BIOS_TRAMP+(ap_tramp_cr3-ap_tramp_start)],eax
    lea rax,[ap_entry64]
    mov [abs BIOS_TRAMP+(ap_tramp_entry-ap_tramp_start)],rax
    mfence
    ret

; Long-mode entry of each AP: ticket picks the slot and stack; a ticket past the seal or the core limit parks.
ap_entry64:
    mov eax,1
    lock xadd [smp_ticket],eax
    cmp eax,BIOS_MAX_CPUS-1
    jae ap_park
    mov r15d,eax
    mov rax,r15
    shl rax,14
    lea rsp,[ap_stacks]
    add rsp,rax
    add rsp,BIOS_AP_STACK
    lgdt [gdtr]
    mov eax,0x10
    mov ds,ax
    mov es,ax
    mov ss,ax
    xor eax,eax
    mov fs,ax
    mov gs,ax
    lidt [ap_idtr]
    push 0
    popfq
    call setup_cpu
    lea edi,[r15+1]
    call smp_worker_loop
ap_park:
    cli
.halt:
    hlt
    jmp .halt

align 16
ap_tramp_start:
bits 16
default abs
    cli
    xor ax,ax
    mov ds,ax
    o32 lgdt [BIOS_TRAMP+(ap_tramp_gdtr-ap_tramp_start)]
    mov eax,cr0
    or eax,1
    mov cr0,eax
    jmp dword 0x18:BIOS_TRAMP+(ap_tramp_pm-ap_tramp_start)
align 4
bits 32
ap_tramp_pm:
    mov ax,0x20
    mov ds,ax
    mov es,ax
    mov ss,ax
    mov eax,[BIOS_TRAMP+(ap_tramp_cr3-ap_tramp_start)]
    mov cr3,eax
    mov eax,cr4
    or eax,0x20
    mov cr4,eax
; PAT index 0 WB, 3 UC, 4 WC as install_pat sets on the BSP, written before paging so no cached line is retyped.
    mov ecx,0x277
    mov eax,0x00070406
    mov edx,0x00070401
    wrmsr
    mov ecx,0xc0000080
    rdmsr
    or eax,0x100
    wrmsr
    mov eax,cr0
    or eax,0x80000000
    mov cr0,eax
    jmp 0x08:BIOS_TRAMP+(ap_tramp_lm-ap_tramp_start)
align 8
bits 64
ap_tramp_lm:
    mov eax,BIOS_TRAMP+(ap_tramp_entry-ap_tramp_start)
    mov rax,[rax]
    jmp rax
align 8
ap_tramp_gdt: dq 0,0x00af9a000000ffff,0x00cf92000000ffff,0x00cf9a000000ffff,0x00cf92000000ffff
ap_tramp_gdtr: dw 39
    dd BIOS_TRAMP+(ap_tramp_gdt-ap_tramp_start)
ap_tramp_cr3: dd 0
align 8
ap_tramp_entry: dq 0
ap_tramp_end:
default rel

; Prints the inventory; no register of the machine is written.
smp_report:
    push rbx
    call smp_discover
    cmp byte [smp_found],0
    jne .tables
    say smp_none
    jmp .mode
.tables:
    say smp_cpus_label
    mov esi,[smp_cpus]
    call cmd_decimal
    say smp_x2_label
    mov esi,[smp_x2apic_entries]
    call cmd_decimal
    say smp_end
.mode:
    say smp_started
    mov esi,[smp_cores]
    call cmd_decimal
    say smp_of
    mov esi,[smp_cpus]
    call cmd_decimal
    movzx eax,byte [smp_status]
    lea rdx,[smp_status_text]
    mov rdi,[rdx+rax*8]
    call puts
    say smp_mode
    mov eax,1
    cpuid
    test edx,0x200
    jz .no_apic
    mov ecx,0x1b
    rdmsr
    lea rdi,[smp_off]
    test eax,0x800
    jz .mode_text
    lea rdi,[smp_xapic]
    test eax,0x400
    jz .mode_text
    lea rdi,[smp_x2apic]
    jmp .mode_text
.no_apic:
    lea rdi,[smp_off]
.mode_text:
    call puts
    cmp byte [smp_found],0
    je .out
    cmp dword [smp_ranges],0
    jne .ranges
    say smp_no_srat
    jmp .out
.ranges:
    xor ebx,ebx
.range:
    say smp_domain
    mov eax,ebx
    shl eax,5
    lea rdx,[smp_srat]
    mov rsi,[rdx+rax]
    call cmd_decimal
    say smp_base
    mov eax,ebx
    shl eax,5
    lea rdx,[smp_srat]
    mov rax,[rdx+rax+8]
    call hex
    say smp_size
    mov eax,ebx
    shl eax,5
    lea rdx,[smp_srat]
    mov rsi,[rdx+rax+16]
    shr rsi,20
    call cmd_decimal
    say smp_mib
    inc ebx
    cmp ebx,[smp_ranges]
    jb .range
.out:
    pop rbx
    ret

smp_none: db `ACPI tables not found.\r\n`,0
smp_cpus_label: db 'CPUs ',0
smp_x2_label: db '  x2APIC entries ',0
smp_end: db `\r\n`,0
smp_mode: db 'APIC mode ',0
smp_off: db `disabled\r\n`,0
smp_xapic: db `xAPIC\r\n`,0
smp_x2apic: db `x2APIC\r\n`,0
smp_no_srat: db `No SRAT memory affinity.\r\n`,0
smp_domain: db 'Domain ',0
smp_base: db '  0x',0
smp_size: db '  ',0
smp_mib: db ` MiB\r\n`,0
smp_started: db 'Cores started ',0
smp_of: db ' of ',0
smp_st_idle: db `  (not started)\r\n`,0
smp_st_ok: db `\r\n`,0
smp_st_single: db `  (single processor or no ACPI)\r\n`,0
smp_st_no_apic: db `  (local APIC disabled)\r\n`,0
smp_st_high: db `  (local APIC above 4 GiB)\r\n`,0
smp_st_missing: db `  (some processors did not start)\r\n`,0
align 8
smp_status_text: dq smp_st_idle,smp_st_ok,smp_st_single,smp_st_no_apic,smp_st_high,smp_st_missing

section .bss
smp_cpus: resd 1
smp_x2apic_entries: resd 1
smp_ranges: resd 1
smp_found: resb 1
smp_x2: resb 1
smp_status: resb 1
smp_pad 8
smp_srat: resq 4*SMP_SRAT_MAX
smp_apic_base: resq 1
smp_id_count: resd 1
smp_cpu_doms: resd 1
smp_cpu_dom: resq BIOS_MAX_CPUS
smp_bsp_id: resd 1
smp_ticket: resd 1
smp_ids: resd BIOS_MAX_CPUS
smp_ap_err: resb BIOS_MAX_CPUS
ap_idtr: resb 16
smp_pad 4096
ap_idt: resb 4096
ap_stacks: resb (BIOS_MAX_CPUS-1)*BIOS_AP_STACK
section .text
