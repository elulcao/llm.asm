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
    mov ax,0x08b3
    mov ecx,23
.line:
    mov [rdi],ax
    add edi,160
    loop .line
    VGA_LABEL 0,1,0x1d,'llm.asm'
%ifdef QWEN_DEMO
    VGA_LABEL 0,12,0x1f,'Synthetic Q8  /  2 layers'
%else
    VGA_LABEL 0,12,0x1f,QWEN_TITLE
%endif
    VGA_LABEL 0,58,0x1b,'GTX1060       SM61'
    VGA_LABEL 1,1,0x0b,'CONVERSATION'
    VGA_LABEL 2,58,0x0b,'GPU'
    VGA_LABEL 2,71,0x08,'PASCAL'
    VGA_LABEL 4,58,7,'Backend'
    VGA_LABEL 5,58,7,'Launches'
    VGA_LABEL 7,58,0x0b,'MEMORY'
    VGA_LABEL 7,76,0x08,'MiB'
    VGA_LABEL 8,58,7,'System RAM'
    VGA_LABEL 9,58,7,'Model cache'
    VGA_LABEL 10,58,7,'Total VRAM'
    VGA_LABEL 12,58,0x0b,'INFERENCE'
    VGA_LABEL 14,58,7,'Tokens/sec'
    VGA_LABEL 15,58,7,'Prompt'
    VGA_LABEL 16,58,7,'Generated'
    VGA_LABEL 18,58,0x0b,'CONTEXT'
    VGA_LABEL 18,73,7,QWEN_CONTEXT_LIMIT
    VGA_LABEL 19,58,7,'Cores'
    VGA_LABEL 20,58,7,'RAM in use'
    VGA_LABEL 21,58,7,'M/KV/Heap'
%ifdef QWEN_AUTO
    call ui_benchmark
    lea rsi,[ui_num]
    mov edi,VGA_SURFACE+22*160+58*2
    mov ah,7
    call vga_label
%else
    VGA_LABEL 22,58,7,'VGA 80x25        BIOS'
%endif
    VGA_LABEL 24,1,0x1b,'ENTER'
    VGA_LABEL 24,7,0x1f,'Send'
    VGA_LABEL 24,14,0x1b,'~'
    VGA_LABEL 24,16,0x1f,'Sample'
    VGA_LABEL 24,25,0x1f,'/context   /reset   /display   /cpu   /help'
    mov rsi,[gp10x_vram_size]
    shr rsi,20
    mov edi,VGA_SURFACE+10*160+69*2
    call vga_number
    mov esi,[ram_total_mib]
    mov edi,VGA_SURFACE+8*160+69*2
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

; Rows 19 to 21 of the side panel: cores started over total, RAM in use, then model, KV and heap in MiB.
vga_runtime:
    call ui_cores_text
    lea rsi,[ui_num]
    mov edi,VGA_SURFACE+19*160+69*2
    mov ah,0x0f
    call vga_label
    call ui_ram_bytes
    push r8
    push rdx
    push rcx
    mov rsi,rax
    shr rsi,20
    mov edi,VGA_SURFACE+20*160+69*2
    call vga_number
    lea rdi,[ui_num]
    pop rsi
    shr rsi,20
    call ui_append_u64
    lea rsi,[vga_sep]
    call ui_append_str
    pop rsi
    shr rsi,20
    call ui_append_u64
    lea rsi,[vga_sep]
    call ui_append_str
    pop rsi
    shr rsi,20
    call ui_append_u64
    lea rsi,[vga_pad]
    call ui_append_str
    lea rsi,[ui_num]
    mov edi,VGA_SURFACE+21*160+67*2
    mov ah,0x0f
    jmp vga_label

vga_sep: db '/',0
vga_pad: db '  ',0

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
    call vga_runtime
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
    push rsi
    lea rdi,[ui_num]
    mov edx,3
    mov cl,' '
    call tui_fmt_u64
    lea rsi,[ui_num]
    mov edi,VGA_SURFACE+18*160+70*2
    mov ah,0x0f
    call vga_label
    pop rsi
    imul ecx,esi,21
    add ecx,256
    shr ecx,9
    test esi,esi
    jz .bounded
    test ecx,ecx
    jnz .cap
    inc ecx
.cap:
    cmp ecx,21
    jbe .bounded
    mov ecx,21
.bounded:
    mov edi,VGA_SURFACE+19*160+58*2
    mov edx,21
    sub edx,ecx
    mov ax,0x0bdb
    cmp esi,QWEN_CONTEXT_WARN
    jb .fill
    mov ax,0x0edb
    cmp esi,QWEN_PROMPT_LIMIT
    jb .fill
    mov ax,0x0ddb
.fill:
    rep stosw
    mov ecx,edx
    mov ax,0x08b0
    rep stosw
    cmp esi,QWEN_PROMPT_LIMIT
    jb .room
    VGA_LABEL 20,58,0x0e,'Use /reset to restart'
    jmp .rate_value
.room:
    VGA_LABEL 20,58,0x07,'                     '
.rate_value:
    cmp dword [ui_tokens],2
    jae .measured
    VGA_LABEL 14,69,0x08,'       N/A'
    ret
.measured:
    mov rsi,[ui_rate]
    lea rdi,[ui_num]
    call tui_fmt_fixed1
    mov edi,VGA_SURFACE+14*160+69*2
    lea rsi,[ui_num]
    xor ecx,ecx
.length:
    cmp byte [rsi+rcx],0
    je .align
    inc ecx
    cmp ecx,10
    jb .length
.align:
    mov byte [rsi+rcx],0
    mov edx,ecx
    mov ecx,10
    sub ecx,edx
    mov ax,0x0a20
    rep stosw
    jmp vga_label

vga_cell:
    imul eax,80
    add eax,edx
    lea edi,[rax*2+VGA_SURFACE+2*160+2]
    mov al,r9b
    mov ah,0x0f
    cmp ecx,ICE
    je .write
    cmp ecx,USER_TEXT
    je .write
    mov ah,0x0b
    cmp ecx,CYAN
    je .write
    mov ah,0x0d
    cmp ecx,PINK
    je .write
    mov ah,0x0e
    cmp ecx,GOLD
    je .write
    mov ah,7
.write:
    mov [rdi],ax
    ret
