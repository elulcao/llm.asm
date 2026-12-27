; The shared drawing primitives accept a pixel stride and a 32 bit BGRX surface.
%define BIOS_FB_ONLY
%include "ui/tui_hud.inc"
%undef BIOS_FB_ONLY
font:
%include "font8x8.inc"
font16:
%include "font8x16.inc"

%define BG 0x080e19
%define PANEL 0x111e30
%define CHAT 0x0c1524
%define TRACK 0x24364d
%define LINE 0x2b425e
%define PINK 0xff93bd
%define CYAN 0x57def2
%define MINT 0x63e6ae
%define GOLD 0xfacc15
%define LILAC 0xa8bdd6
%define ICE 0xf0f5fc
%define USER_TEXT 0xbbeef5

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

%define UI_RT_MIN_H 752
%define UI_GRAPH_TOP 606
%define UI_GRAPH_WITH_ROWS 690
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
    UI_TEXT 150,20,QWEN_TITLE,LILAC
%endif
    UI_TEXT [ui_side],20,'PASCAL   /   SM61   /   RING 0',CYAN
    mov eax,[height]
    sub eax,21
    UI_TEXT 14,eax,'ENTER Send    ~ Sample    /context    /reset    /display    /help',LILAC
    UI_CARD 48,128,'GPU   /   PASCAL'
    UI_TEXT [ui_side],86,'GTX1060',ICE,fb_text2x
    UI_TEXT [ui_side],120,'GPU launches',LILAC
    UI_TEXT [ui_side],146,'Widths checked',LILAC
    UI_CARD 184,112,'MEMORY   /   MiB'
    UI_TEXT [ui_side],222,'Model cache',LILAC
    UI_TEXT [ui_side],244,'Total VRAM',LILAC
    UI_TEXT [ui_side],284,'System RAM',LILAC
    UI_CARD 304,158,'INFERENCE'
    UI_TEXT [ui_side],382,'Input + history',LILAC
    UI_TEXT [ui_side],406,'Generated',LILAC
    UI_TEXT [ui_side],430,QWEN_CONTEXT_TITLE,LILAC
    UI_CARD 470,94,'RUNTIME'
%ifndef QWEN_AUTO
    UI_TEXT [ui_side],508,'BIOS   /   PS/2 + COM1',LILAC
%endif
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
    mov r9d,LINE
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
    mov eax,[ui_side]
    sub eax,48
    xor edx,edx
    mov ecx,10
    div ecx
    mov [ui_cols],eax
    mov eax,[height]
    sub eax,112
    xor edx,edx
    mov ecx,18
    div ecx
    imul eax,[ui_cols]
    mov [ui_cells],eax
    call ui_clear
    UI_TEXT 24,45,' CONVERSATION ',CYAN
%ifdef QWEN_AUTO
    call ui_benchmark
    mov edi,[ui_side]
    mov esi,508
    lea rdx,[ui_num]
    mov ecx,LILAC
    mov r8d,PANEL
    call fb_text1x
%endif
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
    UI_TEXT [ui_side],584,'DECODE   /   0 to 16 tok/s',PINK
    cmp dword [height],UI_RT_MIN_H
    jb .memory
    UI_TEXT [ui_side],604,'Cores started',LILAC
    UI_TEXT [ui_side],621,'RAM in use',LILAC
    UI_TEXT [ui_side],638,'Model',LILAC
    UI_TEXT [ui_side],655,'KV cache',LILAC
    UI_TEXT [ui_side],672,'Heap',LILAC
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
    cmp esi,446
    jne .fill
    cmp edx,210
    jb .fill
    mov r8d,GOLD
    cmp edx,280*QWEN_PROMPT_LIMIT/QWEN_CONTEXT
    jb .fill
    mov r8d,PINK
.fill:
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

; Cores started over total and the RAM split, redrawn with the stats; skipped on windows too short for the rows.
ui_runtime_rows:
    cmp dword [height],UI_RT_MIN_H
    jb .out
    call ui_cores_text
    mov edi,[ui_side]
    add edi,184
    mov esi,604
    lea rdx,[ui_num]
    mov ecx,ICE
    mov r8d,PANEL
    call fb_text1x
    call ui_ram_bytes
    push r8
    push rdx
    push rcx
    mov rsi,rax
    shr rsi,20
    mov r10d,621
    call ui_number
    pop rsi
    shr rsi,20
    mov r10d,638
    call ui_number
    pop rsi
    shr rsi,20
    mov r10d,655
    call ui_number
    pop rsi
    shr rsi,20
    mov r10d,672
    jmp ui_number
.out:
    ret

; RAX = bytes in use from the model base to the heap cursor plus allocations above 4 GiB, RCX = model, RDX = KV cache, R8 = remaining heap.
ui_ram_bytes:
    mov rax,[qwen_heap]
    sub rax,[qwen_ram_base]
    add rax,[qwen_high_bytes]
    mov rcx,[qwen_ram_model]
    mov rdx,[qwen_kv_bytes]
    mov r8,rax
    sub r8,rcx
    sub r8,rdx
    xor r9d,r9d
    test r8,r8
    cmovs r8,r9
    ret

; Writes 'started / total' into ui_num; total never reads below started.
ui_cores_text:
    lea rdi,[ui_num]
    mov esi,[smp_cores]
    call ui_append_u64
    lea rsi,[ui_slash]
    call ui_append_str
    mov esi,[smp_cpus]
    cmp esi,[smp_cores]
    jae .total
    mov esi,[smp_cores]
.total:
    call ui_append_u64
    lea rsi,[ui_blank]
    jmp ui_append_str

; RDI = string end, RSI = value. Returns RDI at the new terminator.
ui_append_u64:
    mov edx,1
    mov cl,' '
    call tui_fmt_u64
    mov rdi,rax
.find:
    cmp byte [rdi],0
    je .done
    inc rdi
    jmp .find
.done:
    ret

; RDI = string end, RSI = text. Returns RDI at the new terminator.
ui_append_str:
    lodsb
    stosb
    test al,al
    jnz ui_append_str
    dec rdi
    ret

ui_slash: db ' / ',0
ui_blank: db '   ',0

%ifdef QWEN_AUTO
; Each boot sample is a complete forward pass including logits, in milliseconds.
ui_benchmark:
    lea rdi,[ui_num]
    lea rsi,[.gpu]
    call ui_append_str
    mov rax,[q8_gpu_ticks]
    call .ms
    lea rsi,[.cpu]
    call ui_append_str
    mov rax,[q8_cpu_ticks]
    call .ms
    lea rsi,[.unit]
    jmp ui_append_str
.ms:
    mov rcx,[tsc_per_us]
    imul rcx,1000
    test rcx,rcx
    jz .missing
    test rax,rax
    jz .missing
    xor edx,edx
    div rcx
    cmp rax,99999
    ja .missing
    mov rsi,rax
    jmp ui_append_u64
.missing:
    lea rsi,[.na]
    jmp ui_append_str
.gpu: db 'GPU ',0
.cpu: db ' CPU ',0
.unit: db 'ms',0
.na: db 'n/a',0
%endif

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
    mov esi,[ram_total_mib]
    mov r10d,284
    call ui_number
    call ui_runtime_rows
    mov esi,[ui_prompt]
    mov r10d,382
    call ui_number
    mov esi,[ui_tokens]
    mov r10d,406
    call ui_number
    mov esi,[ui_prompt]
    add esi,[ui_tokens]
    push rsi
    mov r10d,430
    call ui_number
    mov eax,[rsp]
    mov ecx,QWEN_CONTEXT
    mov esi,446
    call ui_bar
    pop rax
    mov edi,[ui_side]
    add edi,128
    mov esi,430
    lea rdx,[.space]
    cmp eax,QWEN_PROMPT_LIMIT
    jb .hint
    lea rdx,[.reset]
.hint:
    mov ecx,GOLD
    mov r8d,PANEL
    call fb_text1x
    mov edi,[ui_side]
    add edi,184
    mov esi,536
    lea rdx,[.gpu_name]
    mov ecx,MINT
    mov r8d,PANEL
    cmp byte [q8_cpu],0
    je .backend
    lea rdx,[.cpu_name]
%ifdef QWEN_TUNED
    cmp byte [q8_packed],2
    jne .cpu_status
    lea rdx,[.byte_name]
.cpu_status:
%endif
%ifdef QWEN_AUTO
    cmp qword [q8_gpu_ticks],0
    je .fallback
    cmp byte [q8_why],0
    je .timed
.fallback:
    lea rdx,[.fallback_name]
%ifdef QWEN_TUNED
    cmp byte [q8_packed],2
    jne .timed
    lea rdx,[.byte_fallback]
%endif
.timed:
%endif
    mov ecx,GOLD
.backend:
    call fb_text1x
    mov edi,[ui_side]
    mov esi,340
    mov edx,280
    mov ecx,18
    mov r8d,PANEL
    call fb_rect
    cmp dword [ui_tokens],2
    jae .measured
    UI_TEXT [ui_side],340,'Decode speed pending',LILAC
    ret
.measured:
    lea rdi,[ui_num]
    mov rsi,[ui_rate]
    call tui_fmt_fixed1
    mov rdx,rax
    mov edi,[ui_side]
    mov esi,340
    mov ecx,MINT
    mov r8d,PANEL
    call fb_text2x
    add eax,10
    UI_TEXT eax,348,'tok/s',LILAC
    ret
.space: db '      ',0
.reset: db '/reset',0
.gpu_name: db '    SM61 GPU',0
.cpu_name: db '    SSE2 CPU',0
%ifdef QWEN_TUNED
.byte_name: db '   SSSE3 CPU',0
.byte_fallback: db 'SSSE3 backup',0
%endif
%ifdef QWEN_AUTO
.fallback_name: db 'SSE2 failover',0
%endif

ui_ready:
    lea rdx,[ui_ready_text]
    mov ecx,MINT
    mov ah,0x0a
    jmp ui_phase
ui_reading:
    lea rdx,[ui_reading_text]
    mov ecx,GOLD
    mov ah,0x0e
    jmp ui_phase
ui_replying:
    lea rdx,[ui_replying_text]
    mov ecx,CYAN
    mov ah,0x0b
ui_phase:
    cmp qword [fb],0
    jne .graphics
    mov rsi,rdx
    mov edi,VGA_SURFACE+160+45*2
    jmp vga_label
.graphics:
    mov edi,[ui_side]
    sub edi,112
    mov esi,45
    mov r8d,CHAT
    jmp fb_text1x
ui_ready_text: db '  READY   ',0
ui_reading_text: db ' READING  ',0
ui_replying_text: db ' REPLYING ',0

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
    imul esi,eax,18
    add esi,80
    imul edx,10
    lea edi,[rdx+24]
    mov edx,8
    mov ecx,2
    mov r8d,CYAN
    jmp fb_rect

ui_cursor_clear:
    mov r10d,[ui_pos]
    xor eax,eax
    jmp ui_draw

ui_begin:
    call gp10x_tsc
    mov [ui_start],rax
    xor eax,eax
    mov [ui_first_ticks],rax
    mov [ui_tokens],eax
    mov [ui_rate],rax
    mov eax,[qwen_history]
    mov [ui_prompt],eax
    mov dword [ui_color],LILAC
    cmp dword [height],700
    jb .done
    lea rdi,[ui_samples]
    mov ecx,70
    xor eax,eax
    rep stosw
    call ui_clear_graph
.done:
    jmp ui_stats

ui_graph_bounds:
    mov esi,UI_GRAPH_TOP
    cmp dword [height],UI_RT_MIN_H
    jb .size
    mov esi,UI_GRAPH_WITH_ROWS
.size:
    mov ecx,[height]
    sub ecx,48
    sub ecx,esi
    ret

ui_clear_graph:
    call ui_graph_bounds
    mov edi,[ui_side]
    mov edx,280
    mov r8d,CHAT
    jmp fb_rect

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
    ; First token latency includes prefill and emission but is excluded from decode rate.
    mov rdx,rax
    sub rdx,[ui_start]
    jbe .first
    mov [ui_first_ticks],rdx
.first:
    mov [ui_start],rax
    mov [ui_previous],rax
    jmp ui_stats
.elapsed:
    mov r9,rax
    sub rax,[ui_start]
    jbe .done
    mov rsi,rax
    imul rax,rcx,10000000
    mul qword [tsc_per_us]
    cmp rdx,rsi
    jae .done
    div rsi
    mov [ui_rate],rax
    cmp dword [height],700
    jb .done
    ; The latest 70 decode intervals are shown in the 280 pixel track.
    mov rsi,[ui_previous]
    mov rax,r9
    mov [ui_previous],rax
    sub rax,rsi
    jbe .done
    mov rsi,rax
    imul rax,[tsc_per_us],10000000
    xor edx,edx
    div rsi
    cmp rax,160
    jbe .scale
    mov eax,160
.scale:
    call ui_graph_bounds
    imul eax,ecx
    xor edx,edx
    mov ecx,160
    div ecx
    lea rdi,[ui_samples]
    lea rsi,[rdi+2]
    mov ecx,69
    rep movsw
    stosw
    call ui_clear_graph
    xor r10d,r10d
.plot:
    lea rax,[ui_samples]
    movzx ecx,word [rax+r10*2]
    mov edi,[ui_side]
    lea edi,[rdi+r10*4]
    mov esi,[height]
    sub esi,48
    sub esi,ecx
    mov edx,3
    mov r8d,GOLD
    call fb_rect
    inc r10d
    cmp r10d,70
    jb .plot
.done:
    jmp ui_stats

; A partial word is moved only when its continuation arrives across a row boundary.
ui_wrap_word:
    push rbx
    push r12
    push r13
    lea rbx,[ui_buf]
    mov r12d,[ui_pos]
    mov r13d,r12d
    mov ecx,[ui_cols]
.scan:
    dec ecx
    jz .done
    dec r12d
    cmp byte [rbx+r12*4+3],32
    ja .scan
    inc r12d
.move:
    cmp r12d,r13d
    jae .done
    mov eax,[rbx+r12*4]
    mov dword [rbx+r12*4],0
    mov r10d,[ui_pos]
    mov [rbx+r10*4],eax
    call ui_draw
    mov r10d,r12d
    xor eax,eax
    call ui_draw
    inc dword [ui_pos]
    inc r12d
    jmp .move
.done:
    pop r13
    pop r12
    pop rbx
    ret

; The input is reflowed from its byte buffer after deletion across a word boundary.
ui_retype:
    push rbx
    push r12
    mov rbx,rdi
    lea r12,[rdi+rcx]
    mov byte [ui_soft_wrap],0
    mov byte [ui_utf8_left],0
.clear:
    mov r10d,[ui_pos]
    cmp r10d,[ui_input_start]
    jbe .replay
    call ui_erase
    jmp .clear
.replay:
    cmp rbx,r12
    jae .done
    mov al,[rbx]
    inc rbx
    call ui_emit
    jmp .replay
.done:
    pop r12
    pop rbx
    ret

; Each cell contains an ASCII code in the high byte and the foreground RGB below.
ui_emit:
    cmp al,0x80
    jb .ascii
    cmp al,0xc0
    jae .lead
    cmp byte [ui_utf8_left],0
    je .fallback
    shl dword [ui_utf8],8
    mov [ui_utf8],al
    dec byte [ui_utf8_left]
    jnz .out
    ; Common typography is reduced to single ASCII cells on both displays.
    mov edx,[ui_utf8]
    mov al,' '
    cmp edx,0xc2a0
    je .wrap
    sub edx,0xe28090
    cmp edx,0x16
    ja .fallback
    lea rax,[.punct]
    mov al,[rax+rdx]
    jmp .wrap
.punct: db 6 dup(45),2 dup(63),4 dup(39),4 dup(34),'??*???.'
.lead:
    mov byte [ui_utf8_left],0
    cmp al,0xc2
    jb .fallback
    cmp al,0xf4
    ja .fallback
    movzx eax,al
    mov [ui_utf8],eax
    mov byte [ui_utf8_left],1
    cmp al,0xe0
    jb .out
    inc byte [ui_utf8_left]
    cmp al,0xf0
    jb .out
    inc byte [ui_utf8_left]
    ret
.fallback:
    mov al,'?'
    jmp .wrap
.ascii:
    mov byte [ui_utf8_left],0
.wrap:
    cmp byte [ui_soft_wrap],0
    je .input
    mov byte [ui_soft_wrap],0
    cmp al,32
    je .out
    jb .input
    push rax
    call ui_wrap_word
    pop rax
.input:
    cmp al,8
    je ui_erase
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
    cmp dword [ui_color],ICE
    je .check_wrap
    cmp dword [ui_color],USER_TEXT
    jne .limit
.check_wrap:
    mov eax,[ui_pos]
    xor edx,edx
    div dword [ui_cols]
    test edx,edx
    setz byte [ui_soft_wrap]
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
    cmp dword [ui_color],USER_TEXT
    jne .scroll
    sub [ui_input_start],edx
.scroll:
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

ui_erase:
    cmp dword [ui_pos],0
    jne .erase
    ret
.erase:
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
    mov r9d,eax
    mov eax,r10d
    xor edx,edx
    div dword [ui_cols]
    cmp qword [fb],0
    je vga_cell
    cmp byte [ui_live],0
    je .small
    ; Sixteen bitmap rows fill each 10 by 18 chat cell, the glyph is 8 pixels wide.
    imul eax,18
    add eax,66
    mov r8d,[stride]
    imul eax,r8d
    imul edx,10
    lea eax,[rax+rdx+24]
    mov rdi,[fb]
    lea rdi,[rdi+rax*4]
    mov eax,r9d
    sub eax,32
    cmp eax,94
    jbe .glyph
    mov eax,98
.glyph:
    lea rsi,[font16]
    shl eax,4
    add rsi,rax
    mov edx,16
.row:
    lodsb
    mov r9d,8
.pixel:
    mov r11d,CHAT
    shl al,1
    cmovc r11d,ecx
    mov [rdi],r11d
    add rdi,4
    dec r9d
    jnz .pixel
    lea rdi,[rdi+r8*4-32]
    dec edx
    jnz .row
    ret

.small:
    imul esi,eax,10
    add esi,66
    lea edi,[rdx*8+24]
    mov al,r9b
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
ui_input_start: resd 1
ui_utf8: resd 1
ui_color: resd 1
ui_base: resq 1
ui_first_ticks: resq 1
ui_start: resq 1
ui_rate: resq 1
ui_previous: resq 1
qwen_history: resd 1
ui_prompt: resd 1
ui_tokens: resd 1
ui_num: resb 64
ui_active: resb 1
ui_quiet: resb 1
ui_utf8_left: resb 1
ui_live: resb 1
ui_soft_wrap: resb 1
ui_samples: resw 70
ui_buf: resd 116*68
section .text
