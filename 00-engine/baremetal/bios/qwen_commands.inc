; Only complete command names are intercepted before tokenization.
%macro QWEN_COMMAND 2
    lea rdi,[qwen_line]
    lea rsi,[%%name]
    mov ecx,%%end-%%name
    repe cmpsb
    je %2
    jmp %%end
%%name: db %1,0
%%end:
%endmacro

qwen_command:
    QWEN_COMMAND '/context',.context
    QWEN_COMMAND '/display',.display
    QWEN_COMMAND '/help',.help
    clc
    ret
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
.display:
    cmp qword [fb],0
    je .text
    say cmd_graphics
    mov esi,[width]
    call cmd_decimal
    say cmd_x
    mov esi,[height]
    call cmd_decimal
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
.handled:
    stc
    ret

cmd_decimal:
    lea rdi,[ui_num]
    xor edx,edx
    mov cl,' '
    call tui_fmt_u64
    mov rdi,rax
    jmp puts

cmd_help: db `/context  Last request token counts\r\n/display  Active display and VBE status\r\n~prompt   Sample instead of greedy decoding\r\n`,0
cmd_prompt: db 'Prompt ',0
cmd_generated: db '  Generated ',0
cmd_total: db '  Total ',0
cmd_limit: db ` / 512\r\nEach prompt starts a new context.\r\n`,0
cmd_graphics: db 'VBE  ',0
cmd_x: db ' x ',0
cmd_vga: db 'VGA 80x25  /  ',0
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
