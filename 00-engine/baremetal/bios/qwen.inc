%define QWEN_BASE 0x4000000
%define QWEN_LIMIT 0x40000000
%define QWEN_CONTEXT 512
%define BARE_METAL 1
%include "constants.inc"
%include "build/qwen/shared.inc"
%include "bios/qwen_gpu.inc"
%ifdef QWEN_MIRROR
%include "crc32.inc"
%endif

qwen_start:
    and rsp,-16
    say qwen_banner
%ifdef QWEN_MIRROR
    mov esi,QWEN_BASE
    mov ecx,QWEN_BYTES
    call crc32
    cmp eax,QWEN_CRC
    je .verified
    say qwen_crc_fail
    jmp halt
.verified:
    say qwen_crc_pass
%endif
    lea rsi,[qwen_header]
    mov edi,QWEN_BASE
    mov ecx,16
    repe cmpsq
    jne .bad_model
    mov edi,QWEN_BASE
    mov esi,QWEN_BYTES
    mov edx,QWEN_CONTEXT
    call model_init
    test rax,rax
    js .bad_model
    mov edi,QWEN_CONTEXT
    call kv_reserve
    test rax,rax
    js qwen_alloc_error
    say qwen_copy
    call q8_init
    UI_CALL ui_chat
    say qwen_uploaded
    ; The first prompt exercises the full decoder without a keyboard.
    lea rdi,[qwen_smoke]
    call qwen_generate
    mov dword [ui_color],LILAC
    say qwen_ready
.prompt:
    mov dword [ui_color],CYAN
    cmp qword [fb],0
    je .plain
    say qwen_you
.plain:
    say qwen_prompt
    call qwen_read
    cmp byte [qwen_line],0
    je .prompt
    lea rdi,[qwen_line]
    call qwen_generate
    jmp .prompt
.bad_model:
    say qwen_bad
    mov rdi,[g_model_err]
    test rdi,rdi
    jz halt
    call puts
    jmp halt

qwen_alloc_error:
    say qwen_oom
    jmp halt

; Each request starts at position zero and overwrites its own KV prefix.
qwen_generate:
    push rbx
    push r12
    push r13
    push r14
    push r15
    lea rbx,[g_ctx]
    xor r15d,r15d
    cmp byte [rdi],'~'
    jne .encode
    inc rdi
    inc r15d
.encode:
    mov rsi,[rbx+CTX_BUF_PROMPT]
    mov edx,QWEN_CONTEXT-64
    xor ecx,ecx
    xor r8d,r8d
    call tok_build_chat_prompt
    test rax,rax
    jle .long
    UI_CALL ui_begin
    mov r13,rax
    xor r12d,r12d
.prefill:
    mov rax,[rbx+CTX_BUF_PROMPT]
    mov edi,[rax+r12*4]
    mov rsi,r12
    inc r12
    xor edx,edx
    cmp r12,r13
    sete dl
    call transformer_forward
    UI_CALL ui_prefill
    mov al,'.'
    call emit
    cmp r12,r13
    jb .prefill
    call nl
    cmp qword [fb],0
    je .decode
    mov dword [ui_color],PINK
    say qwen_role
    mov dword [ui_color],ICE
.decode:
    mov r14d,64
%ifdef QWEN_DEMO
    mov r14d,4
%endif
.sample:
    mov rdi,[rbx+CTX_BUF_LOGITS]
    mov rsi,[rbx+CTX_VOCAB_SIZE]
    test r15d,r15d
    jnz .random
    call argmax_f32
%ifdef QWEN_DEMO
    cmp eax,65
    jne .failed
%endif
    jmp .token
.random:
    mov rdx,rsi
    mov rsi,[rbx+CTX_BUF_PROBS]
    lea rcx,[qwen_rng]
    mov r9d,40
    movss xmm0,[qwen_temp]
    movss xmm1,[qwen_top_p]
    call sample_top_p
.token:
    cmp rax,[rbx+CTX_EOS_1]
    je .end
    cmp rax,[rbx+CTX_EOS_2]
    je .end
    cmp rax,[rbx+CTX_VOCAB_SIZE]
    jae .failed
    mov r13d,eax
    mov edi,eax
    call tok_write_stdout
    UI_CALL ui_token
    dec r14d
    jz .end
    mov edi,r13d
    mov rsi,r12
    mov edx,1
    call transformer_forward
    inc r12
    jmp .sample
.failed:
    say qwen_token_fail
    jmp halt
.long:
    say qwen_long
.end:
    call nl
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

tp_gqa_attn:
    mov r8,rcx
    xor ecx,ecx
    jmp gqa_attn_range

sys_mmap_anon:
    mov rax,[qwen_heap]
    add rdi,63
    jc .oom
    and rdi,-64
    mov rcx,rdi
    add rdi,rax
    jc .oom
    cmp rdi,QWEN_LIMIT
    ja .oom
    mov [qwen_heap],rdi
    mov rdi,rax
    mov rdx,rax
    shr rcx,3
    xor eax,eax
    rep stosq
    mov rax,rdx
    ret
.oom:
    mov rax,-1
    ret

sys_munmap:
    xor eax,eax
    ret

str_len:
    xor eax,eax
.loop:
    cmp byte [rdi+rax],0
    je .out
    inc rax
    jmp .loop
.out:
    ret

sys_write_all:
    test rdx,rdx
    jz .done
.loop:
    lodsb
    cmp al,10
    jne .print
    mov al,13
    call emit
    mov al,10
.print:
    call emit
    dec rdx
    jnz .loop
.done:
    xor eax,eax
    ret

; COM1 and translated PS/2 scan set 1 are polled with interrupts disabled.
qwen_read:
    lea rdi,[qwen_line]
    xor ecx,ecx
.cursor:
    UI_CALL ui_cursor
.wait:
    pause
    cmp byte [serial_present],0
    je .key
    mov dx,0x3fd
    in al,dx
    test al,1
    jz .key
    mov dx,0x3f8
    in al,dx
    jmp .ascii
.key:
    in al,0x64
    test al,1
    jz .wait
    in al,0x60
    cmp al,42
    je .shift
    cmp al,54
    je .shift
    cmp al,170
    je .release
    cmp al,182
    je .release
    cmp al,58
    jae .wait
    movzx eax,al
    lea rsi,[qwen_keys]
    cmp byte [qwen_shift],0
    je .lookup
    lea rsi,[qwen_caps]
.lookup:
    mov al,[rsi+rax]
.ascii:
    cmp al,13
    je .done
    cmp al,10
    je .done
    cmp al,8
    je .back
    cmp al,127
    je .back
    cmp al,32
    jb .wait
    cmp ecx,383
    jae .wait
    mov [rdi+rcx],al
    inc ecx
    call emit
    jmp .cursor
.shift:
    mov byte [qwen_shift],1
    jmp .wait
.release:
    mov byte [qwen_shift],0
    jmp .wait
.back:
    test ecx,ecx
    jz .wait
    dec ecx
    cmp qword [fb],0
    je .vga
    UI_CALL ui_cursor_clear
    mov al,8
    UI_CALL ui_emit
    jmp .erase
.vga:
    cmp word [vga_pos],0
    je .erase
    dec word [vga_pos]
    movzx eax,word [vga_pos]
    mov word [0xb8000+rax*2],0x0720
.erase:
    mov al,8
    call emit_serial_only
    mov al,32
    call emit_serial_only
    mov al,8
    call emit_serial_only
    jmp .cursor
.done:
    UI_CALL ui_cursor_clear
    mov byte [rdi+rcx],0
    jmp nl

qwen_keys: db 0,0,'1234567890-=',8,0,'qwertyuiop[]',13,0,'asdfghjkl;',39,96,0,92,'zxcvbnm,./',0,0,0,32
qwen_caps: db 0,0,'!@#$%^&*()_+',8,0,'QWERTYUIOP{}',13,0,'ASDFGHJKL:',34,'~',0,'|ZXCVBNM<>?',0,0,0,32
qwen_header: incbin "build/qwen/header.bin"
qwen_shift: db 0
qwen_heap: dq (QWEN_BASE+QWEN_BYTES+63) & -64
qwen_rng: dq 0x61061061
qwen_temp: dd 0.7
qwen_top_p: dd 0.9
qwen_you: db 'You',0
qwen_role: db 'Qwen3> ',0
qwen_prompt: db '> ',0
qwen_smoke: db 'Say hello.',0
%ifdef QWEN_MIRROR
qwen_crc_fail: db 'Model CRC32 mismatch',0
qwen_crc_pass: db `Model CRC32 PASS\r\n`,0
%endif
%ifdef QWEN_DEMO
qwen_banner: db `SM61 SYNTHETIC Q8 TEST 2 layers, expected AAAA\r\n`,0
%else
qwen_banner: db `SM61 Qwen3 0.6B Q8 28 layers\r\n`,0
%endif
qwen_copy: db `Model validated, caching layers in VRAM...\r\n`,0
qwen_uploaded: db `Prompt: Say hello.\r\n`,0
qwen_ready: db `Ready. Prefix ~ for sampling.\r\n`,0
qwen_bad: db 'Invalid model: ',0
qwen_oom: db 'KV cache or GPU launch allocation failed',0
qwen_token_fail: db 'Token check failed',0
qwen_long: db 'Prompt too long',0
section .bss
qwen_line: resb 384
section .text
