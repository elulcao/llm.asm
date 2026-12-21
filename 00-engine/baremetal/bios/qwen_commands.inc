%ifdef BIOS_ETHERNET_DIAGNOSTICS
%include "drivers/net_bcm5761/probe.inc"
%endif
; A one-edit command typo is suggested without executing the command.
%macro QWEN_COMMAND 2
    lea rdi,[qwen_line]
    lea rsi,[%%name]
    mov ecx,%%end-%%name
    repe cmpsb
    je %2
    lea rsi,[%%name]
    mov ecx,%%end-%%name-1
    call cmd_near
    jnc %%end
    say cmd_suggest
    say %%name
    say cmd_question
    jmp .handled
%%name: db %1,0
%%end:
%endmacro

; ECX excludes the terminator. Only one insertion, deletion, substitution or adjacent swap is accepted.
cmd_near:
    lea rdi,[qwen_line]
    xor eax,eax
.len:
    cmp byte [rdi+rax],0
    je .compare
    inc eax
    cmp eax,ecx
    jbe .len
    cmp byte [rdi+rax],0
    jne .miss
.compare:
    sub eax,ecx
    cmp eax,-1
    jl .miss
    inc ecx
    repe cmpsb
    je .miss
    test eax,eax
    jz .equal_size
    js .short
    dec rsi
    inc ecx
    jmp .suffix
.short:
    dec rdi
    jmp .suffix
.equal_size:
    cmp ecx,2
    jb .suffix
    mov dl,[rdi-1]
    cmp dl,[rsi]
    jne .suffix
    mov dl,[rsi-1]
    cmp dl,[rdi]
    jne .suffix
    inc rdi
    inc rsi
    dec ecx
.suffix:
    repe cmpsb
    jne .miss
    stc
    ret
.miss:
    clc
    ret

qwen_command:
    QWEN_COMMAND '/reset',.reset
    QWEN_COMMAND '/context',.context
%ifdef BIOS_ETHERNET_DIAGNOSTICS
    QWEN_COMMAND '/network',.network
%endif
    QWEN_COMMAND '/display',.display
    QWEN_COMMAND '/cpu',.cpu
    QWEN_COMMAND '/help',.help
    clc
    ret
.reset:
    call qwen_reset
    say cmd_reset
    jmp .handled
.help:
    say cmd_help
    jmp .handled
.context:
    say cmd_prompt
    mov esi,[ui_prompt]
    call cmd_decimal
    say cmd_generated
    mov esi,[ui_tokens]
    call cmd_decimal
    say cmd_total
    mov esi,[ui_prompt]
    add esi,[ui_tokens]
    call cmd_decimal
    say cmd_limit
    jmp .handled
%ifdef BIOS_ETHERNET_DIAGNOSTICS
.network:
    push rbx
    push r12
    push r13
    lea rbx,[pci_list]
    mov r12d,[pci_count]
    xor r13d,r13d
.scan:
    test r12d,r12d
    jz .summary
    cmp word [rbx+58],0x0200
    jne .next
    inc r13d
    cmp dword [rbx+4],BCM5761_ID
    jne .generic
    say cmd_bcm5761
    jmp .id
.generic:
    say cmd_ethernet
.id:
    movzx eax,word [rbx+4]
    call hex16
    say cmd_colon
    movzx eax,word [rbx+6]
    call hex16
    call nl
    cmp dword [rbx+4],BCM5761_ID
    jne .next
    say cmd_bar0
    mov rax,[rbx+8]
    call hex
    call nl
    call bcm5761_probe
.next:
    add rbx,64
    dec r12d
    jmp .scan
.summary:
    test r13d,r13d
    jnz .offline
    say cmd_no_nic
.offline:
    say cmd_offline
    pop r13
    pop r12
    pop rbx
    jmp .handled
%endif
.cpu:
    call smp_report
    jmp .handled
.display:
    cmp qword [fb],0
    je .text
    say cmd_graphics
    mov esi,[width]
    call cmd_decimal
    say cmd_x
    mov esi,[height]
    call cmd_decimal
    movzx esi,byte [abs BIOS_VBE_WINDOW]
    test esi,esi
    jz .resolution
    say cmd_window
    movzx esi,byte [abs BIOS_VBE_WINDOW]
    call cmd_decimal
.resolution:
    call nl
    jmp .handled
.text:
    say cmd_vga
    movzx eax,byte [abs BIOS_VIDEO+10]
    bsr ecx,eax
    jnz .reason
    mov ecx,-1
.reason:
    inc ecx
    lea rdi,[cmd_reasons]
    movsxd rax,dword [rdi+rcx*4]
    add rdi,rax
    call puts
    call nl
    test byte [abs BIOS_VIDEO+10],16
    jz .handled
    say cmd_fb
    mov eax,[abs BIOS_VBE_CANDIDATE]
    call hex32
    say cmd_bar1
    mov eax,[abs BIOS_VBE_BAR1]
    call hex32
    call nl
    cmp dword [abs BIOS_VBE_BAR3],0
    je .handled
    say cmd_bar3
    mov eax,[abs BIOS_VBE_BAR3]
    call hex32
    mov esi,[abs BIOS_VBE_BAR3_SIZE]
    test esi,esi
    jz .bar_end
    say cmd_size
    mov esi,[abs BIOS_VBE_BAR3_SIZE]
    shr esi,20
    call cmd_decimal
    say cmd_mib
.bar_end:
    call nl
.handled:
    stc
    ret

; EAX contains the encoded turn length including any separators, R12D the cached prefix.
; R13D receives the prefill end, R14D the prompt byte offset and CF the rejection flag.
qwen_budget:
    xor r14d,r14d
    lea r13,[r12+rax]
    cmp r13,QWEN_PROMPT_LIMIT
    jbe .accept
    test r12d,r12d
    jz .reject
    lea r13d,[rax-2]
    cmp r13d,QWEN_PROMPT_LIMIT
    ja .reject
    mov r14d,8
    xor r12d,r12d
.accept:
    clc
    ret
.reject:
    stc
    ret

qwen_reset:
    mov dword [qwen_history],0
    UI_CALL ui_begin
    ret

cmd_decimal:
    lea rdi,[ui_num]
    xor edx,edx
    mov cl,' '
    call tui_fmt_u64
    mov rdi,rax
    jmp puts

cmd_suggest: db 'Did you mean ',0
cmd_question: db `?\r\n`,0
cmd_help: db `/context  Prompt includes chat history\r\n/reset    Start a new conversation\r\n/display  Active display and VBE status\r\n/cpu      ACPI processors, APIC mode and memory domains\r\n`
%ifdef BIOS_ETHERNET_DIAGNOSTICS
    db `/network  Ethernet adapters and API status\r\n`
%endif
    db `~prompt   Sample instead of greedy decoding\r\n`,0
%ifdef BIOS_ETHERNET_DIAGNOSTICS
cmd_bcm5761: db 'Broadcom BCM5761   ',0
cmd_bar0: db 'BAR0 0x',0
cmd_ethernet: db 'Ethernet PCI ',0
cmd_colon: db ':',0
cmd_no_nic: db `No PCI Ethernet controller detected.\r\n`,0
cmd_offline: db `API offline. Local chat only.\r\n`,0
%endif
cmd_prompt: db 'Prompt ',0
cmd_generated: db '  Generated ',0
cmd_total: db '  Total ',0
cmd_limit: db QWEN_CONTEXT_LIMIT,`\r\n`,0
cmd_reset: db `New conversation.\r\n`,0
cmd_graphics: db 'VBE  ',0
cmd_x: db ' x ',0
cmd_vga: db 'VGA 80x25  /  ',0
cmd_fb: db 'Last FB 0x',0
cmd_bar1: db '  BIOS BAR1 0x',0
cmd_window: db '   BAR',0
cmd_bar3: db 'BIOS BAR3 0x',0
cmd_size: db '  Size ',0
cmd_mib: db ' MiB',0
cmd_reasons:
    dd .shift-cmd_reasons,.controller-cmd_reasons,.depth-cmd_reasons
    dd .size-cmd_reasons,.layout-cmd_reasons,.address-cmd_reasons,.mode-cmd_reasons
.shift: db 'Shift held at boot',0
.controller: db 'VBE controller unavailable',0
.depth: db 'No linear 32 bit color mode',0
.size: db 'No matching resolution',0
.layout: db 'Unsupported color layout or pitch',0
.address: db 'Framebuffer outside safe range',0
.mode: db 'VBE mode switch failed',0
