; The chat occupies columns 1 through 54 and rows 2 through 22.
%ifndef VGA_SURFACE
%define VGA_SURFACE 0xb8000
%endif
%macro VGA_LABEL 4
    jmp %%paint
%%text: db %4,0
%%paint:
    lea rsi,[%%text]
    mov edi,VGA_SURFACE+(%1*80+%2)*2
    mov ah,%3
    call vga_label
%endmacro

vga_label:
    lodsb
    test al,al
    jz .end
    stosw
    jmp vga_label
.end:
    ret

vga_dashboard:
    mov dword [ui_cols],54
    mov dword [ui_rows],21
    mov dword [ui_cells],54*21
    mov edi,VGA_SURFACE
    mov eax,0x07200720
    mov ecx,1000
    rep stosd
    mov edi,VGA_SURFACE
    mov ax,0x1920
    mov ecx,80
    rep stosw
    mov edi,VGA_SURFACE+24*160
    mov ecx,80
    rep stosw
    mov edi,VGA_SURFACE+160+56*2
    mov ax,0x0db3
    mov ecx,23
.line:
    mov [rdi],ax
    add edi,160
    loop .line
    VGA_LABEL 0,1,0x1d,'llm.asm'
%ifdef QWEN_DEMO
    VGA_LABEL 0,12,0x1f,'Synthetic Q8  /  2 layers'
%else
    VGA_LABEL 0,12,0x1f,'Qwen3 0.6B  /  Q8_0  /  28 layers'
%endif
    VGA_LABEL 0,58,0x1b,'PASCAL  /  SM61'
    VGA_LABEL 1,1,0x0d,'CHAT'
    VGA_LABEL 2,58,0x0b,'GPU  /  GTX 1060'
    VGA_LABEL 4,58,7,'Backend'
    VGA_LABEL 5,58,7,'Launches'
    VGA_LABEL 7,58,0x0b,'MEMORY  /  MiB'
    VGA_LABEL 9,58,7,'Cache'
    VGA_LABEL 10,58,7,'VRAM'
    VGA_LABEL 12,58,0x0b,'INFERENCE'
    VGA_LABEL 14,58,7,'tok/s'
    VGA_LABEL 15,58,7,'Prompt'
    VGA_LABEL 16,58,7,'Generated'
    VGA_LABEL 18,58,0x0b,'CONTEXT  /  512'
    VGA_LABEL 22,58,0x09,'VGA  /  BIOS'
    VGA_LABEL 24,1,0x1f,'ENTER Send    ~ Sample    /context    /display    /help'
    mov rsi,[gp10x_vram_size]
    shr rsi,20
    mov edi,VGA_SURFACE+10*160+69*2
    call vga_number
    xor esi,esi
    cmp qword [q8_end],0
    je .size
    mov rsi,[m2_vram_cur]
    sub rsi,[m2_vram_base]
    shr rsi,20
.size:
    mov edi,VGA_SURFACE+9*160+69*2
    call vga_number
    jmp vga_stats

vga_number:
    push rdi
    lea rdi,[ui_num]
    mov edx,10
    mov cl,' '
    call tui_fmt_u64
    pop rdi
    lea rsi,[ui_num]
    mov ah,0x0f
    jmp vga_label

vga_stats:
    cmp byte [q8_cpu],0
    jne .cpu
    VGA_LABEL 4,70,0x0a,' SM61 GPU'
    jmp .counts
.cpu:
    VGA_LABEL 4,70,0x0e,' SSE2 CPU'
.counts:
    mov rsi,[gp10x_gpfifo_put]
    sub rsi,[ui_base]
    mov edi,VGA_SURFACE+5*160+69*2
    call vga_number
    mov esi,[ui_prompt]
    mov edi,VGA_SURFACE+15*160+69*2
    call vga_number
    mov esi,[ui_tokens]
    mov edi,VGA_SURFACE+16*160+69*2
    call vga_number
    mov esi,[ui_tokens]
    add esi,[ui_prompt]
    imul ecx,esi,20
    shr ecx,9
    cmp ecx,20
    jbe .bounded
    mov ecx,20
.bounded:
    mov edi,VGA_SURFACE+19*160+58*2
    mov edx,20
    sub edx,ecx
    mov ax,0x0bdb
    rep stosw
    mov ecx,edx
    mov ax,0x09b0
    rep stosw
    mov rsi,[ui_rate]
    lea rdi,[ui_num]
    call tui_fmt_fixed1
    lea rsi,[ui_num]
    mov edi,VGA_SURFACE+14*160+69*2
    mov ecx,10
    mov ah,0x0a
.rate:
    mov al,[rsi]
    test al,al
    jz .pad
    inc rsi
    stosw
    loop .rate
    ret
.pad:
    mov al,32
    rep stosw
    ret

vga_cell:
    imul eax,80
    add eax,edx
    lea edi,[rax*2+VGA_SURFACE+2*160+2]
    mov al,[ui_char]
    mov ah,0x0f
    cmp ecx,ICE
    je .write
    mov ah,0x0b
    cmp ecx,CYAN
    je .write
    mov ah,0x0d
    cmp ecx,PINK
    je .write
    mov ah,7
.write:
    mov [rdi],ax
    ret
