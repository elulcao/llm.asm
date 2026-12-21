; A padded framebuffer is exercised without BIOS calls or GPU hardware.
bits 64
default rel
global _start
%include "bios/bios.inc"
%define QWEN_TUNED
%define QWEN_AUTO
%define QWEN_TITLE 'Qwen3 4B  /  Q4_0  /  36 layers'
%define BIOS_VIDEO video
%define VGA_SURFACE pixels
%define PITCH 1344
section .text
%include "drivers/nvidia_gp10x/gp10x_regs.inc"
%include "bios/vbe_window.inc"
vbe_size_bar3:
    ret

%include "bios/dashboard.inc"

%macro say 1
    lea rdi,[%1]
    call puts
%endmacro
%define BIOS_NET
net_print_status:
    inc byte [status_calls]
    ret
%define BIOS_ETHERNET_DIAGNOSTICS
%include "bios/qwen_commands.inc"

pci_read32:
    mov eax,[rbx+4]
    test esi,esi
    jz .done
    mov eax,[rbx+8]
    cmp esi,0x10
    je .done
    mov eax,[mock_command]
.done:
    ret
bcm5761_map:
    inc byte [map_calls]
    lea rax,[mock_regs]
    ret
hex:
    cmp eax,0xdd000000
    jne fail
    inc byte [bar_calls]
    ret
hex16:
    inc byte [nic_calls]
    ret
hex32:
    inc byte [hex_calls]
    ret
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

%macro EMIT_BYTES 1-*
%rep %0
    mov al,%1
    UI_CALL ui_emit
%rotate 1
%endrep
%endmacro

gp10x_tsc:
    add qword [ticks],250000000
    mov rax,[ticks]
    ret

_start:
    call ui_benchmark
    lea rsi,[expected_times]
    lea rdi,[ui_num]
    mov ecx,expected_end-expected_times
    repe cmpsb
    jne fail
    ; Cores read started over total and the heap is what remains after model and KV.
    call ui_cores_text
    cmp dword [ui_num],'4 / '
    jne fail
    cmp byte [ui_num+4],'4'
    jne fail
    call ui_ram_bytes
    cmp r8,20 << 20
    jne fail
    cmp rax,(600+480+20) << 20
    jne fail
    ; The last admissible prefix is retained and the next turn starts without separators.
    mov r12d,QWEN_PROMPT_LIMIT-18
    mov eax,18
    call qwen_budget
    jc fail
    cmp r13d,QWEN_PROMPT_LIMIT
    jne fail
    test r14d,r14d
    jnz fail
    mov r12d,QWEN_PROMPT_LIMIT+27
    mov eax,15
    call qwen_budget
    jc fail
    test r12d,r12d
    jnz fail
    cmp r13d,13
    jne fail
    cmp r14d,8
    jne fail
    mov r12d,QWEN_CONTEXT
    mov eax,QWEN_PROMPT_LIMIT+3
    call qwen_budget
    jnc fail
    cmp r12d,QWEN_CONTEXT
    jne fail
    xor r12d,r12d
    mov eax,35
    call qwen_budget
    jc fail
    mov eax,QWEN_CONTEXT
    sub eax,r13d
    cmp eax,QWEN_CONTEXT-35
    jne fail
    ; A new turn of exactly QWEN_PROMPT_LIMIT+2 bytes fits after a restart, one byte more does not.
    mov r12d,1
    mov eax,QWEN_PROMPT_LIMIT+2
    call qwen_budget
    jc fail
    test r12d,r12d
    jnz fail
    cmp r13d,QWEN_PROMPT_LIMIT
    jne fail
    cmp r14d,8
    jne fail
    xor r12d,r12d
    mov eax,QWEN_PROMPT_LIMIT+1
    call qwen_budget
    jnc fail
    ; The photographed candidate is rejected until a sufficiently large BAR3 is verified.
    mov edx,0xf1000000
    mov eax,PITCH*800*4
    call vbe_window
    jnc fail
    mov dword [video+20],0xf0000000
    mov dword [video+24],0x1000000
    mov edx,0xf1000000
    mov eax,PITCH*800*4
    call vbe_window
    jnc fail
    mov dword [video+24],0x2000000
    mov edx,0xf1000000
    mov eax,PITCH*800*4
    call vbe_window
    jc fail
    cmp al,3
    jne fail
    mov edx,0xf2000000-PITCH*800*4+1
    mov eax,PITCH*800*4
    call vbe_window
    jnc fail
    mov edx,0xe2000000-PITCH*800*4
    mov eax,PITCH*800*4
    call vbe_window
    jc fail
    cmp al,1
    jne fail
    mov dword [video+20],0
    mov dword [video+24],0
    call ui_init
    cmp qword [fb],0
    jne fail
    mov dword [pixels+4000],0xdeadbeef
    call ui_chat
    call ui_ready
    cmp byte [pixels+160+47*2],'R'
    jne fail
    call ui_reading
    cmp byte [pixels+160+46*2],'R'
    jne fail
    call ui_replying
    cmp byte [pixels+160+48*2],'P'
    jne fail
    mov dword [ui_color],ICE
    ; A four-byte glyph split between emissions occupies one cell.
    EMIT_BYTES 0xf0,0x9f,0x98,0x80
    cmp dword [ui_pos],1
    jne fail
    cmp byte [ui_buf+3],'?'
    jne fail
    EMIT_BYTES 0xc3,0xa9,'!'
    cmp dword [ui_pos],3
    jne fail
    cmp byte [ui_buf+11],'!'
    jne fail
    EMIT_BYTES 0xe2,0x80,0x94
    cmp byte [ui_buf+15],45
    jne fail
    EMIT_BYTES 0xe2,0x80,0x99
    cmp byte [ui_buf+19],39
    jne fail
    ; Curly quote, bullet, ellipsis and no-break space map to one ASCII cell, an unmapped glyph to a question mark.
    EMIT_BYTES 0xe2,0x80,0x9c
    cmp byte [ui_buf+23],34
    jne fail
    EMIT_BYTES 0xe2,0x80,0xa2
    cmp byte [ui_buf+27],'*'
    jne fail
    EMIT_BYTES 0xe2,0x80,0xa6
    cmp byte [ui_buf+31],'.'
    jne fail
    EMIT_BYTES 0xc2,0xa0
    cmp byte [ui_buf+35],' '
    jne fail
    EMIT_BYTES 0xe2,0x82,0xac
    cmp byte [ui_buf+39],'?'
    jne fail
    cmp dword [ui_pos],10
    jne fail
    mov dword [ui_pos],51
    EMIT_BYTES ' ','a','b','c'
    cmp dword [ui_pos],57
    jne fail
    cmp dword [ui_buf+52*4],0
    jne fail
    cmp byte [ui_buf+54*4+3],'a'
    jne fail
    cmp byte [pixels+3*160+6],'c'
    jne fail
    ; A wrapped input word is restored to its original row after backspace.
    mov dword [ui_color],USER_TEXT
    mov dword [ui_input_start],105
    mov dword [ui_pos],105
    lea rdi,[typed]
    mov ecx,4
    UI_CALL ui_retype
    cmp dword [ui_pos],111
    jne fail
    cmp byte [ui_buf+108*4+3],'a'
    jne fail
    mov ecx,3
    UI_CALL ui_retype
    cmp dword [ui_pos],108
    jne fail
    cmp byte [ui_buf+107*4+3],'b'
    jne fail
    cmp dword [ui_buf+108*4],0
    jne fail
    mov al,13
    UI_CALL ui_emit
    mov dword [ui_color],CYAN
    call ui_begin
    call ui_prefill
    call ui_token
    call ui_token
    cmp word [pixels+2],0x1d6c
    jne fail
    cmp byte [pixels+16*160+78*2],'2'
    jne fail
    cmp word [pixels+19*160+58*2],0x0bdb
    jne fail
    mov dword [ui_prompt],QWEN_PROMPT_LIMIT-2
    call ui_stats
    cmp word [pixels+19*160+58*2],0x0ddb
    jne fail
    cmp byte [pixels+20*160+58*2],'U'
    jne fail
    mov dword [ui_prompt],1
    call ui_stats
    cmp byte [pixels+20*160+58*2],32
    jne fail
    ; The context bar changes color at QWEN_CONTEXT_WARN and QWEN_PROMPT_LIMIT tokens and the reset hint appears at QWEN_PROMPT_LIMIT.
    mov dword [ui_tokens],0
    mov dword [ui_prompt],QWEN_CONTEXT_WARN-1
    call ui_stats
    cmp word [pixels+19*160+58*2],0x0bdb
    jne fail
    mov dword [ui_prompt],QWEN_CONTEXT_WARN
    call ui_stats
    cmp word [pixels+19*160+58*2],0x0edb
    jne fail
    mov dword [ui_prompt],QWEN_PROMPT_LIMIT-1
    call ui_stats
    cmp word [pixels+19*160+58*2],0x0edb
    jne fail
    cmp byte [pixels+20*160+58*2],32
    jne fail
    mov dword [ui_prompt],QWEN_PROMPT_LIMIT
    call ui_stats
    cmp word [pixels+19*160+58*2],0x0ddb
    jne fail
    cmp byte [pixels+20*160+58*2],'U'
    jne fail
    mov dword [ui_tokens],2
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
    ; UTF-8 typography occupies one ASCII cell each, an unsupported sequence one question mark.
    mov dword [ui_color],LILAC
    mov byte [ui_soft_wrap],0
    mov byte [ui_utf8_left],0
    lea rdi,[ui_buf]
    mov ecx,[ui_cells]
    xor eax,eax
    rep stosd
    mov dword [ui_pos],0
    EMIT_BYTES 0xe2,0x80,0x9c,0xe2,0x80,0x93,0xe2,0x80,0xa2,0xe2,0x9c,0x93,0xc2,0xa0
    cmp dword [ui_pos],5
    jne fail
    lea rdi,[ui_buf]
    cmp byte [rdi+3],'"'
    jne fail
    cmp byte [rdi+7],'-'
    jne fail
    cmp byte [rdi+11],'*'
    jne fail
    cmp byte [rdi+15],'?'
    jne fail
    cmp byte [rdi+19],' '
    jne fail
    ; A full conversation area drops its oldest row and keeps the newest cell on the last-but-one position.
    mov dword [ui_color],LILAC
    lea rdi,[ui_buf]
    mov ecx,[ui_cells]
    xor eax,eax
    rep stosd
    mov eax,[ui_cols]
    mov dword [ui_buf],'O'<<24
    lea rdi,[ui_buf]
    mov dword [rdi+rax*4],'P'<<24
    mov eax,[ui_cells]
    dec eax
    mov [ui_pos],eax
    mov al,'x'
    UI_CALL ui_emit
    mov eax,[ui_cells]
    sub eax,[ui_cols]
    cmp [ui_pos],eax
    jne fail
    cmp dword [ui_buf],'P'<<24
    jne fail
    lea rdi,[ui_buf]
    cmp byte [rdi+rax*4-4+3],'x'
    jne fail
    cmp dword [rdi+rax*4],0
    jne fail
    call qwen_command
    jnc fail
    cmp dword [ui_tokens],2
    jne fail
    mov byte [qwen_line+8],'x'
    call qwen_command
    jnc fail
    mov rax,'/contex'
    mov [qwen_line],rax
    call qwen_command
    jnc fail
    mov rax,'/cotnext'
    mov [qwen_line],rax
    mov byte [qwen_line+8],0
    call qwen_command
    jnc fail
    mov rax,'/cpu'
    mov [qwen_line],rax
    call qwen_command
    jnc fail
    cmp byte [cpu_calls],1
    jne fail
    mov rax,'/gpu'
    mov [qwen_line],rax
    call qwen_command
    jnc fail
    cmp byte [gpu_calls],1
    jne fail
    cmp byte [cpu_calls],1
    jne fail
    mov rax,'/resat'
    mov [qwen_line],rax
    call qwen_command
    jnc fail
    cmp dword [ui_tokens],2
    jne fail
    mov rax,'/other'
    mov [qwen_line],rax
    call qwen_command
    jc fail
    ; A bare Enter and a sampling line are not commands and leave the token counters untouched.
    mov r12d,[ui_tokens]
    mov r13d,[ui_prompt]
    xor eax,eax
    mov [qwen_line],rax
    call qwen_command
    jc fail
    mov rax,'~hello'
    mov [qwen_line],rax
    call qwen_command
    jc fail
    cmp [ui_tokens],r12d
    jne fail
    cmp [ui_prompt],r13d
    jne fail
    ; The help text is listed once per command through the command dispatcher.
    mov rax,'/help'
    mov [qwen_line],rax
    call qwen_command
    jnc fail
    mov rax,'/display'
    mov [qwen_line],rax
    mov byte [qwen_line+8],0
    call qwen_command
    jnc fail
    mov byte [video+10],30
    call qwen_command
    jnc fail
    cmp byte [hex_calls],2
    jne fail
    mov dword [video+20],0xf0000000
    mov dword [video+24],0x2000000
    call qwen_command
    jnc fail
    cmp byte [hex_calls],5
    jne fail
    mov byte [hex_calls],2
    mov dword [qwen_history],23
    call ui_begin
    cmp qword [ui_first_ticks],0
    jne fail
    call ui_prefill
    cmp dword [ui_prompt],24
    jne fail
    mov rax,'/network'
    mov [qwen_line],rax
    call qwen_command
    jnc fail
    cmp byte [bar_calls],1
    jne fail
    cmp byte [nic_calls],4
    jne fail
    cmp byte [map_calls],1
    jne fail
    cmp byte [hex_calls],4
    jne fail
    mov dword [mock_command],0
    call qwen_command
    jnc fail
    cmp byte [map_calls],1
    jne fail
    mov eax,0x80
    call bcm5761_led_label
    cmp dword [rdi+2],'1000'
    jne fail
    mov eax,0x81
    call bcm5761_led_label
    cmp byte [rdi+2],'U'
    jne fail
    cmp dword [qwen_history],23
    jne fail
    mov byte [net_up],1
    call qwen_command
    jnc fail
    cmp byte [status_calls],1
    jne fail
    mov rax,'/httptoo'
    mov [qwen_line],rax
    mov rax,'ls on'
    mov [qwen_line+8],rax
    call qwen_command
    jnc fail
    cmp byte [agent_http_tools],0
    jne fail
    mov rax,'/tools'
    mov [qwen_line],rax
    call qwen_command
    jnc fail
    cmp byte [agent_tools_on],1
    jne fail
    cmp dword [qwen_history],0
    jne fail
    mov rax,'/httptoo'
    mov [qwen_line],rax
    mov rax,'ls on'
    mov [qwen_line+8],rax
    call qwen_command
    jnc fail
    cmp byte [agent_http_tools],1
    jne fail
    mov dword [qwen_history],23
    mov rax,'/reset'
    mov [qwen_line],rax
    call qwen_command
    jnc fail
    cmp byte [agent_http_tools],0
    jne fail
    cmp dword [qwen_history],0
    jne fail
    cmp dword [ui_prompt],0
    jne fail
    mov dword [video],pixels
    call exercise
    mov word [video+4],1024
    mov word [video+6],768
    call exercise
    cmp dword [ui_cols],67
    jne fail
    cmp dword [ui_cells],67*36
    jne fail
    mov word [video+6],720
    call exercise
    mov word [video+4],800
    mov word [video+6],600
    call exercise
    xor edi,edi
    jmp exit
fail:
    mov edi,1
exit:
    mov eax,60
    syscall

exercise:
    mov byte [ui_live],0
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
    cmp qword [ui_first_ticks],250000000
    jne fail
    cmp qword [ui_rate],100
    jne fail
    cmp dword [ui_tokens],2
    jne fail
    cmp dword [height],700
    jb .short
    mov ebx,80
.graph:
    call ui_token
    dec ebx
    jnz .graph
    mov eax,[height]
    sub eax,48
    mov edx,UI_GRAPH_TOP
    cmp dword [height],UI_RT_MIN_H
    jb .size
    mov edx,UI_GRAPH_WITH_ROWS
.size:
    sub eax,edx
    imul eax,5
    shr eax,3
    cmp [ui_samples],ax
    jne fail
    cmp [ui_samples+138],ax
    jne fail
    call ui_begin
    cmp word [ui_samples+138],0
    jne fail
.short:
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
typed: db " abc"
video: dd 0
    dw 1280,800,PITCH
    dw 0
    dd 0xf1000000,0xe0000000,0,0
    db 0
hex_calls: db 0
nic_calls: db 0
bar_calls: db 0
map_calls: db 0
mock_command: dd 2
mock_regs: times BCM5761_LED_CTRL db 0
    dd 0x80
pci_count: dd 3
pci_list:
    dd 0,0x27238086
    times 48 db 0
    dd 0x02800000,0
    dd 0,0x168114e4
    dq 0xdd000000
    times 40 db 0
    dd 0x02000010,0
    dd 0,0x100e8086
    times 48 db 0
    dd 0x02000000,0
status_calls: db 0
net_up: db 0
net_link_up: db 0
qwen_line: db "/context",0
    times 32 db 0
gp10x_gpfifo_put: dq 100
m2_vram_cur: dq 224 << 20
m2_vram_base: dq 64 << 20
gp10x_vram_size: dq 6144 << 20
q8_end: dq 1
q8_checked: dd 14
q8_cpu: db 0
q8_packed: db 0
q8_why: db 0
q8_gpu_ticks: dq 2500000000
q8_cpu_ticks: dq 625000000
expected_times: db 'GPU 1000 CPU 250ms',0
expected_end:
ram_total_mib: dd 49152
smp_cores: dd 4
smp_cpus: dd 4
qwen_heap: dq (64+600+480+20) << 20
qwen_ram_base: dq 64 << 20
qwen_ram_model: dq 600 << 20
qwen_kv_bytes: dq 480 << 20
qwen_high_bytes: dq 0
cpu_calls: db 0
gpu_calls: db 0
section .text
smp_report:
    inc byte [cpu_calls]
    ret
q8_report_status:
    inc byte [gpu_calls]
    ret
section .data
ticks: dq 0
tsc_per_us: dq 2500
section .bss
pixels: resd PITCH*801
