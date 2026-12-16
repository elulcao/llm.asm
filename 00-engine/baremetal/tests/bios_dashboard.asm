; A padded framebuffer is exercised without BIOS calls or GPU hardware.
bits 64
default rel
global _start
%define BIOS_VIDEO video
%define VGA_SURFACE pixels
%define PITCH 1344
section .text
%include "bios/dashboard.inc"

%macro say 1
    lea rdi,[%1]
    call puts
%endmacro
%include "bios/qwen_commands.inc"

puts:
    mov rsi,rdi
    xor edx,edx
.len:
    cmp byte [rsi+rdx],0
    je .write
    inc edx
    jmp .len
.write:
    mov eax,1
    mov edi,1
    syscall
    ret
nl:
    lea rdi,[newline]
    jmp puts
newline: db 10,0

gp10x_tsc:
    add qword [ticks],250000000
    mov rax,[ticks]
    ret

_start:
    call ui_init
    cmp qword [fb],0
    jne fail
    mov dword [pixels+4000],0xdeadbeef
    call ui_chat
    call ui_begin
    call ui_prefill
    call ui_token
    call ui_token
    cmp word [pixels+2],0x1d6c
    jne fail
    cmp byte [pixels+16*160+78*2],'2'
    jne fail
    mov ecx,54*22
    mov al,'Z'
.text:
    UI_CALL ui_emit
    loop .text
    UI_CALL ui_cursor
    UI_CALL ui_cursor_clear
    mov al,8
    UI_CALL ui_emit
    cmp byte [pixels+2*160+58*2],'G'
    jne fail
    cmp byte [pixels+24*160+2],'E'
    jne fail
    cmp dword [pixels+4000],0xdeadbeef
    jne fail
    call qwen_command
    jnc fail
    cmp dword [ui_tokens],2
    jne fail
    mov byte [qwen_line+8],'x'
    call qwen_command
    jc fail
    mov rax,'/display'
    mov [qwen_line],rax
    mov byte [qwen_line+8],0
    call qwen_command
    jnc fail
    mov byte [video+10],30
    call qwen_command
    jnc fail
    mov byte [ui_live],0
    mov dword [video],pixels
    call exercise
    mov word [video+4],800
    mov word [video+6],600
    mov byte [ui_live],0
    call exercise
    xor edi,edi
    jmp exit
fail:
    mov edi,1
exit:
    mov eax,60
    syscall

exercise:
    lea rdi,[pixels]
    mov eax,0xdeadbeef
    mov ecx,PITCH*801
    rep stosd
    call ui_init
    cmp dword [pixels],BG
    jne fail
    mov al,'X'
    UI_CALL ui_emit
    call ui_chat
    call ui_begin
    call ui_prefill
    call ui_token
    call ui_token
    cmp qword [ui_rate],100
    jne fail
    cmp dword [ui_tokens],2
    jne fail
    mov ecx,[ui_cells]
    mov al,'X'
.fill:
    UI_CALL ui_emit
    loop .fill
    mov eax,[ui_cells]
    sub eax,[ui_cols]
    cmp [ui_pos],eax
    jne fail
    mov al,8
    UI_CALL ui_emit
    mov eax,[ui_pos]
    lea rdi,[ui_buf]
    cmp dword [rdi+rax*4],0
    jne fail
    lea rdi,[pixels]
    mov esi,[height]
.check:
    mov eax,[width]
    lea rdi,[rdi+rax*4]
    mov ecx,PITCH
    sub ecx,eax
    mov eax,0xdeadbeef
    repe scasd
    jne fail
    dec esi
    jnz .check
    mov ecx,PITCH
    repe scasd
    jne fail
    ret

section .data
video: dd 0
    dw 1280,800,PITCH
    db 0
qwen_line: db "/context",0,0
gp10x_gpfifo_put: dq 100
m2_vram_cur: dq 224 << 20
m2_vram_base: dq 64 << 20
gp10x_vram_size: dq 6144 << 20
q8_end: dq 1
q8_checked: dd 14
q8_cpu: db 0
ticks: dq 0
tsc_per_us: dq 2500
section .bss
pixels: resd PITCH*801
