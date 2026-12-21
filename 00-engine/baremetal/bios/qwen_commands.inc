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
    test r8,r8
    jnz %%end
    lea rsi,[%%name]
    mov ecx,%%end-%%name-1
    call cmd_near
    jnc %%end
    lea r8,[%%name]
    jmp %%end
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
    ; A suggestion is deferred until every exact command has been checked.
    xor r8d,r8d
    QWEN_COMMAND '/reset',.reset
    QWEN_COMMAND '/context',.context
%ifdef BIOS_ETHERNET_DIAGNOSTICS
    QWEN_COMMAND '/network',.network
%endif
    QWEN_COMMAND '/display',.display
%ifdef QWEN_TUNED
    QWEN_COMMAND '/gpu',.gpu
%endif
    QWEN_COMMAND '/cpu',.cpu
%ifdef BIOS_NET
    QWEN_COMMAND '/tools',.tools
    QWEN_COMMAND '/httptools',.http_status
    QWEN_COMMAND '/httptools on',.http_on
    QWEN_COMMAND '/httptools off',.http_off
%endif
    QWEN_COMMAND '/help',.help
    test r8,r8
    jz .unknown
    push r8
    say cmd_suggest
    pop rdi
    call puts
    say cmd_question
    jmp .handled
.unknown:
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
    cmp qword [ui_first_ticks],0
    je .handled
    cmp qword [tsc_per_us],0
    je .handled
    say cmd_first
    mov rax,[ui_first_ticks]
    imul rcx,[tsc_per_us],1000
    xor edx,edx
    div rcx
    mov rsi,rax
    call cmd_decimal
    say cmd_ms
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
    cmp dword [rbx+4],0x27238086
    jne .ethernet
    say cmd_ax200
    jmp .next
.ethernet:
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
%ifdef BIOS_NET
    cmp byte [net_up],0
    jne .next
%endif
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
%ifdef BIOS_NET
    cmp byte [net_up],0
    je .down
    call net_print_status
    jmp .reported
.down:
%endif
    say cmd_offline
.reported:
    pop r13
    pop r12
    pop rbx
    jmp .handled
%endif
%ifdef BIOS_NET
.tools:
    xor byte [agent_tools_on],1
    call qwen_reset
    cmp byte [agent_tools_on],0
    je .disabled
    say cmd_tools_on
    call bios_status
    say bios_facts
    call nl
    jmp .handled
.disabled:
    say cmd_tools_off
    jmp .handled
.http_on:
    cmp byte [agent_tools_on],1
    jne .required
    mov byte [agent_http_tools],1
    jmp .http_status
.required:
    say cmd_required
    jmp .handled
.http_off:
    mov byte [agent_http_tools],0
.http_status:
    cmp byte [agent_http_tools],0
    je .denied
    say cmd_http_on
    jmp .handled
.denied:
    say cmd_http_off
    jmp .handled
%endif
%ifdef QWEN_TUNED
.gpu:
    call q8_report_status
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
%ifdef BIOS_NET
    mov byte [agent_http_tools],0
%endif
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
%ifdef BIOS_NET
    db `/tools    Toggle local system facts and clear history\r\n/httptools [on|off]  Share system facts with API chats\r\n`
%endif
%ifdef QWEN_TUNED
    db `/gpu      Projection benchmark and GPU failure reason\r\n`
%endif
    db `~prompt   Sample instead of greedy decoding\r\n`,0
%ifdef BIOS_ETHERNET_DIAGNOSTICS
cmd_ax200: db `Intel AX200 8086:2723 (Wi-Fi unsupported)\r\n`,0
cmd_bcm5761: db 'Broadcom BCM5761   ',0
cmd_bar0: db 'BAR0 0x',0
cmd_ethernet: db 'Ethernet PCI ',0
cmd_colon: db ':',0
cmd_no_nic: db `No PCI Ethernet controller detected.\r\n`,0
cmd_offline: db `API offline. Local chat only.\r\n`,0
%endif
cmd_first: db 'First token ',0
cmd_ms: db ' ms',`\r\n`,0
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

%ifdef BIOS_NET
; Only fixed labels and two unsigned 32 bit counts are included in the system turn.
bios_status:
    lea rdi,[bios_facts]
    lea rsi,[cmd_processors]
    call ui_append_str
    mov esi,[smp_cores]
    call ui_append_u64
    lea rsi,[cmd_ram]
    call ui_append_str
    mov esi,[ram_total_mib]
    call ui_append_u64
    lea rsi,[cmd_net_down]
    cmp byte [net_link_up],0
    je .finish
    lea rsi,[cmd_net_up]
.finish:
    jmp ui_append_str

section .bss
agent_tools_on: resb 1
agent_http_tools: resb 1
bios_facts: resb 128
section .text
cmd_processors: db 'System status. Active processors: ',0
cmd_ram: db '. RAM: ',0
cmd_net_down: db ' MiB. Ethernet offline.',0
cmd_net_up: db ' MiB. Ethernet link up.',0
cmd_tools_on: db `Local facts on. History cleared. HTTP facts off.\r\n`,0
cmd_tools_off: db `Local and HTTP facts off. History cleared.\r\n`,0
cmd_required: db `Enable /tools first.\r\n`,0
cmd_http_on: db `HTTP facts on. Disable with /httptools off or /reset.\r\n`,0
cmd_http_off: db `HTTP facts off. Enable with /httptools on.\r\n`,0
%endif
