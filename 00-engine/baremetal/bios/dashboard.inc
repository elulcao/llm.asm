; The shared drawing primitives accept a pixel stride and a 32 bit BGRX surface.
%define BIOS_FB_ONLY
%include "ui/tui_hud.inc"
%undef BIOS_FB_ONLY
font:
%include "font8x8.inc"

%define BG 0x0b0618
%define PANEL 0x140c29
%define CHAT 0x100921
%define TRACK 0x28144f
%define LINE 0x4c1d95
%define PINK 0xff2a9d
%define CYAN 0x00f0ff
%define MINT 0x00ffaa
%define GOLD 0xfacc15
%define LILAC 0xa78bfa
%define ICE 0xf5f3ff

; Console output and telemetry callbacks preserve the caller's integer state.
%macro UI_CALL 1
    cmp byte [ui_active],0
    je %%skip
    push rax
    push rcx
    push rdx
    push rdi
    push rsi
    push r8
    push r9
    push r10
    push r11
    call %1
    pop r11
    pop r10
    pop r9
    pop r8
    pop rsi
    pop rdi
    pop rdx
    pop rcx
    pop rax
%%skip:
%endmacro

%macro UI_TEXT 4-5 fb_text1x
    jmp %%draw
%%str: db %3,0
%%draw:
    mov edi,%1
    mov esi,%2
    lea rdx,[%%str]
    mov ecx,%4
    mov r8d,0xff000000
    call %5
%endmacro

%macro UI_CARD 3
    mov edi,[ui_side]
    sub edi,12
    mov esi,%1
    mov edx,304
    mov ecx,%2
    mov r8d,PANEL
    mov r9d,LINE
    call fb_box
    UI_TEXT [ui_side],%1+12,%3,PINK
%endmacro

%include "bios/dashboard_vga.inc"

ui_init:
    mov eax,[abs BIOS_VIDEO]
    test eax,eax
    jz .out
    mov [fb],rax
    mov byte [ui_active],1
    movzx eax,word [abs BIOS_VIDEO+4]
    mov [width],eax
    sub eax,304
    mov [ui_side],eax
    sub eax,48
    shr eax,3
    mov [ui_cols],eax
    movzx eax,word [abs BIOS_VIDEO+6]
    mov [height],eax
    sub eax,112
    xor edx,edx
    mov ecx,10
    div ecx
    mov [ui_rows],eax
    imul eax,[ui_cols]
    mov [ui_cells],eax
    movzx eax,word [abs BIOS_VIDEO+8]
    mov [stride],eax
    xor edi,edi
    xor esi,esi
    mov edx,[width]
    mov ecx,[height]
    mov r8d,BG
    call fb_rect
    UI_TEXT 14,16,'llm.asm',PINK,fb_text2x
%ifdef QWEN_DEMO
    UI_TEXT 150,20,'SYNTHETIC Q8   /   2 LAYERS',LILAC
%else
    UI_TEXT 150,20,'Qwen3 0.6B   /   Q8_0   /   28 LAYERS',LILAC
%endif
    UI_TEXT [ui_side],20,'PASCAL   /   SM61   /   RING 0',CYAN
    mov eax,[height]
    sub eax,21
    UI_TEXT 14,eax,'ENTER  Send     ~  Sample     BACKSPACE  Edit',LILAC
    UI_CARD 48,128,'01   GPU  /  GP106'
    UI_TEXT [ui_side],86,'GeForce GTX 1060',ICE,fb_text2x
    UI_TEXT [ui_side],120,'Q8 launches',LILAC
    UI_TEXT [ui_side],146,'Widths checked',LILAC
    UI_CARD 184,112,'02   MEMORY  /  MiB'
    UI_TEXT [ui_side],222,'Layer cache',LILAC
    UI_TEXT [ui_side],244,'Total VRAM',LILAC
    UI_CARD 304,158,'03   INFERENCE'
    UI_TEXT [ui_side],382,'Prompt tokens',LILAC
    UI_TEXT [ui_side],406,'Generated',LILAC
    UI_TEXT [ui_side],430,'Context / 512',LILAC
    UI_CARD 470,94,'04   RUNTIME'
    UI_TEXT [ui_side],508,'BIOS   /   PS/2 + COM1',LILAC
    UI_TEXT [ui_side],536,'Projections',LILAC
    mov dword [ui_color],LILAC
    call ui_clear
    UI_TEXT 24,45,' BOOT LOG ',CYAN
.out:
    ret

ui_clear:
    mov edi,12
    mov esi,48
    mov edx,[ui_side]
    sub edx,36
    mov ecx,[height]
    sub ecx,84
    mov r8d,CHAT
    mov r9d,PINK
    call fb_box
    lea rdi,[ui_buf]
    mov ecx,[ui_cells]
    xor eax,eax
    mov [ui_pos],eax
    rep stosd
    ret

ui_chat:
    mov byte [ui_live],1
    mov byte [ui_active],1
    mov dword [ui_color],CYAN
    mov rax,[gp10x_gpfifo_put]
    mov [ui_base],rax
    cmp qword [fb],0
    je vga_dashboard
    shr dword [ui_cols],1
    shr dword [ui_rows],1
    mov eax,[ui_rows]
    imul eax,[ui_cols]
    mov [ui_cells],eax
    call ui_clear
    UI_TEXT 24,45,' CHAT ',CYAN
    cmp dword [height],700
    jb .memory
    mov edi,[ui_side]
    sub edi,12
    mov esi,572
    mov edx,304
    mov ecx,[height]
    sub ecx,608
    mov r8d,PANEL
    mov r9d,LINE
    call fb_box
    UI_TEXT [ui_side],584,'05   DECODE  /  0 to 20 tok/s',PINK
.memory:
    xor esi,esi
    cmp qword [q8_end],0
    je .size
    mov rsi,[m2_vram_cur]
    sub rsi,[m2_vram_base]
.size:
    mov rax,rsi
    shr rsi,20
    push rax
    mov r10d,222
    call ui_number
    mov rsi,[gp10x_vram_size]
    shr rsi,20
    mov r10d,244
    call ui_number
    pop rax
    mov rcx,[gp10x_vram_size]
    mov esi,270
    call ui_bar
    mov dword [ui_color],CYAN
    jmp ui_stats

; The fraction in RAX/RCX is bounded to the 280 pixel track.
ui_bar:
    imul rax,280
    xor edx,edx
    test rcx,rcx
    jz .out
    div rcx
    cmp rax,280
    ja .out
    push rax
    mov edi,[ui_side]
    mov edx,280
    mov ecx,8
    mov r8d,TRACK
    call fb_rect
    pop rdx
    mov edi,[ui_side]
    mov ecx,8
    mov r8d,CYAN
    call fb_rect
.out:
    ret

ui_number:
    lea rdi,[ui_num]
    mov edx,12
    mov cl,' '
    call tui_fmt_u64
    mov edi,[ui_side]
    add edi,184
    mov esi,r10d
    lea rdx,[ui_num]
    mov ecx,ICE
    mov r8d,PANEL
    jmp fb_text1x

ui_stats:
    cmp qword [fb],0
    je vga_stats
    mov rsi,[gp10x_gpfifo_put]
    sub rsi,[ui_base]
    mov r10d,120
    call ui_number
    mov eax,[q8_checked]
    shr eax,1
    xor esi,esi
.bits:
    shr eax,1
    adc esi,0
    test eax,eax
    jnz .bits
    mov r10d,146
    call ui_number
    mov esi,[ui_prompt]
    mov r10d,382
    call ui_number
    mov esi,[ui_tokens]
    mov r10d,406
    call ui_number
    mov esi,[ui_prompt]
    add esi,[ui_tokens]
    mov r10d,430
    call ui_number
    mov eax,[ui_prompt]
    add eax,[ui_tokens]
    mov ecx,512
    mov esi,446
    call ui_bar
    mov edi,[ui_side]
    add edi,184
    mov esi,536
    lea rdx,[.gpu_name]
    mov ecx,MINT
    mov r8d,PANEL
    cmp byte [q8_cpu],0
    je .backend
    lea rdx,[.cpu_name]
    mov ecx,GOLD
.backend:
    call fb_text1x
    mov edi,[ui_side]
    mov esi,340
    mov edx,280
    mov ecx,18
    mov r8d,PANEL
    call fb_rect
    lea rdi,[ui_num]
    mov rsi,[ui_rate]
    call tui_fmt_fixed1
    mov edi,[ui_side]
    mov esi,340
    mov rdx,rax
    mov ecx,MINT
    mov r8d,PANEL
    call fb_text2x
    add eax,10
    UI_TEXT eax,348,'tok/s',LILAC
    ret
.gpu_name: db '    SM61 GPU',0
.cpu_name: db '    SSE2 CPU',0

ui_cursor:
    cmp qword [fb],0
    jne .graphics
    mov r10d,[ui_pos]
    mov eax,('_' << 24) | CYAN
    jmp ui_draw
.graphics:
    mov eax,[ui_pos]
    xor edx,edx
    div dword [ui_cols]
    imul esi,eax,20
    add esi,80
    shl edx,4
    lea edi,[rdx+24]
    mov edx,14
    mov ecx,2
    mov r8d,CYAN
    jmp fb_rect

ui_cursor_clear:
    mov r10d,[ui_pos]
    xor eax,eax
    jmp ui_draw

ui_begin:
    xor eax,eax
    mov [ui_tokens],eax
    mov [ui_prompt],eax
    mov [ui_rate],rax
    mov dword [ui_color],LILAC
    cmp dword [height],700
    jb .done
    mov edi,[ui_side]
    mov esi,606
    mov edx,280
    mov ecx,[height]
    sub ecx,654
    mov r8d,CHAT
    call fb_rect
.done:
    jmp ui_stats

ui_prefill:
    inc dword [ui_prompt]
    jmp ui_stats

; Decode throughput is measured between generated tokens, excluding prompt time.
ui_token:
    inc dword [ui_tokens]
    call gp10x_tsc
    mov ecx,[ui_tokens]
    dec ecx
    jnz .elapsed
    mov [ui_start],rax
    jmp ui_stats
.elapsed:
    sub rax,[ui_start]
    jbe .done
    mov rsi,rax
    imul rax,rcx,10000000
    mul qword [tsc_per_us]
    cmp rdx,rsi
    jae .done
    div rsi
    mov [ui_rate],rax
    ; Up to 64 samples are plotted against a ceiling of 20 tokens per second.
    cmp dword [height],700
    jb .done
    cmp rax,200
    jbe .scale
    mov eax,200
.scale:
    mov ecx,[height]
    sub ecx,654
    imul eax,ecx
    xor edx,edx
    mov ecx,200
    div ecx
    mov ecx,eax
    mov edi,[ui_tokens]
    shl edi,2
    add edi,[ui_side]
    add edi,8
    mov esi,[height]
    sub esi,48
    sub esi,ecx
    mov edx,3
    mov r8d,GOLD
    call fb_rect
.done:
    jmp ui_stats

; Each cell contains an ASCII code in the high byte and the foreground RGB below.
ui_emit:
    cmp al,8
    je .back
    cmp al,13
    je .cr
    cmp al,10
    je .lf
    cmp al,32
    jb .out
    cmp al,126
    jbe .store
    mov al,'?'
.store:
    shl eax,24
    or eax,[ui_color]
    mov r10d,[ui_pos]
    lea r11,[ui_buf]
    mov [r11+r10*4],eax
    call ui_draw
    inc dword [ui_pos]
    jmp .limit
.cr:
    mov eax,[ui_pos]
    xor edx,edx
    div dword [ui_cols]
    sub [ui_pos],edx
    ret
.lf:
    mov eax,[ui_cols]
    add [ui_pos],eax
.limit:
    mov eax,[ui_cells]
    cmp [ui_pos],eax
    jb .out
    mov edx,[ui_cols]
    sub [ui_pos],edx
    lea rdi,[ui_buf]
    lea rsi,[rdi+rdx*4]
    mov ecx,eax
    sub ecx,edx
    rep movsd
    mov ecx,edx
    xor eax,eax
    rep stosd
    xor r10d,r10d
.redraw:
    lea r11,[ui_buf]
    mov eax,[r11+r10*4]
    call ui_draw
    inc r10d
    cmp r10d,[ui_cells]
    jb .redraw
.out:
    ret
.back:
    cmp dword [ui_pos],0
    je .out
    dec dword [ui_pos]
    mov r10d,[ui_pos]
    lea r11,[ui_buf]
    mov dword [r11+r10*4],0
    xor eax,eax
ui_draw:
    mov ecx,eax
    and ecx,0xffffff
    shr eax,24
    jnz .char
    mov al,32
.char:
    mov [ui_char],al
    mov eax,r10d
    xor edx,edx
    div dword [ui_cols]
    cmp qword [fb],0
    je vga_cell
    cmp byte [ui_live],0
    je .small
    imul esi,eax,20
    add esi,66
    shl edx,4
    lea edi,[rdx+24]
    lea rdx,[ui_char]
    mov r8d,CHAT
    jmp fb_text2x

.small:
    imul esi,eax,10
    add esi,66
    lea edi,[rdx*8+24]
    mov al,[ui_char]
    mov r8d,CHAT
    jmp fb_glyph1x

section .bss
fb: resq 1
width: resd 1
height: resd 1
stride: resd 1
ui_side: resd 1
ui_cols: resd 1
ui_cells: resd 1
ui_pos: resd 1
ui_color: resd 1
ui_base: resq 1
ui_start: resq 1
ui_rate: resq 1
ui_prompt: resd 1
ui_tokens: resd 1
ui_num: resb 32
ui_char: resb 2
ui_rows: resd 1
ui_active: resb 1
ui_live: resb 1
ui_buf: resd 116*68
section .text
