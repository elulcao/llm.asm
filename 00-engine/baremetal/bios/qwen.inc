%define BARE_METAL 1
%include "constants.inc"
%include "build/qwen/shared.inc"
%include "bios/qwen_gpu.inc"
%ifdef QWEN_TUNED
%include "bios/qwen_numa.inc"
%endif
%ifdef QWEN_MIRROR
%include "crc32.inc"
%endif

; The position is advanced by the number of consumed prompt tokens.
qwen_prefill_step:
    mov rsi,r12
    inc r12
%ifdef BIOS_Q4_PAIR
    cmp r12,r13
    jae .one
    cmp byte [q8_pair_enabled],0
    je .one
    inc r12
    inc dword [ui_prompt]
    mov edx,2
    xor ecx,ecx
    cmp r12,r13
    sete cl
    jmp transformer_forward_batch
%endif
.one:
    mov edi,[rdi]
    xor edx,edx
    cmp r12,r13
    sete dl
    jmp transformer_forward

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
    mov rax,[qwen_heap]
    mov [qwen_high_bytes],rax
    mov byte [qwen_alloc_high],1
    call kv_reserve
    mov byte [qwen_alloc_high],0
    test rax,rax
    js qwen_alloc_error
    mov rax,[g_ctx+CTX_KV_V_OFF]
    add rax,rax
    mov [qwen_kv_bytes],rax
    ; KV bytes placed above 4 GiB are outside the low heap and count as RAM in use.
    mov rcx,[qwen_heap]
    sub rcx,[qwen_high_bytes]
    sub rax,rcx
    jns .kv_extra
    xor eax,eax
.kv_extra:
    mov [qwen_high_bytes],rax
%ifdef QWEN_TUNED
    call q8_prepare_numa
    call q8_start_backend
%ifdef BIOS_Q4_PAIR
    call q8_check_pair
%endif
%else
    say qwen_copy
    call q8_init
%endif
    call ui_chat
%ifndef QWEN_TUNED
%ifdef QWEN_CACHE
    cmp byte [q8_why],2
    jne .check_cache
    call q8_report_transfer
    say q8_fallback
    jmp .prompt_start
.check_cache:
    cmp byte [q8_why],3
    jne .prompt_start
    call q8_report_mismatch
    say q8_staged
%endif
%endif
.prompt_start:
%ifndef QWEN_TUNED
    mov byte [ui_quiet],1
    say qwen_uploaded
    mov byte [ui_quiet],0
    ; The first prompt exercises the full decoder without a keyboard.
    lea rdi,[qwen_smoke]
    call qwen_generate
%endif
    call qwen_reset
%ifdef QWEN_TUNED
    cmp dword [q8_tag_addr],0
    jne .report
    cmp byte [q8_why],0
    je .net
.report:
    call q8_report_status
.net:
%endif
%ifdef BIOS_NET
    call bios_net_start
    lea rdi,[bios_http_generate]
    call http_register_engine
    lea rdi,[bios_http_fit]
    call http_register_fit
%endif
    mov dword [ui_color],LILAC
    say qwen_ready
.next_turn:
    mov al,10
    UI_CALL ui_emit
.prompt:
    UI_CALL ui_ready
    mov dword [ui_color],CYAN
    say qwen_prompt
    mov dword [ui_color],USER_TEXT
    call qwen_read
    cmp byte [qwen_line],0
    je .prompt
    cmp byte [qwen_line],'/'
    jne .generate
    mov dword [ui_color],GOLD
    call qwen_command
    jc .prompt
.generate:
    lea rdi,[qwen_line]
    call qwen_generate
    jmp .next_turn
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

; Only completed turns are retained in the KV prefix.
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
%ifdef BIOS_NET
    mov r13,rdi
.rebuild:
    xor r9d,r9d
    cmp byte [agent_tools_on],0
    je .plain
    cmp dword [qwen_history],0
    jne .plain
    call bios_status
    lea r9,[bios_facts]
.plain:
    mov rdi,r13
%endif
    mov rsi,[rbx+CTX_BUF_PROMPT]
    mov r12d,[qwen_history]
    mov edx,QWEN_CONTEXT
    test r12d,r12d
    jz .build
    ; The previous assistant turn is closed before the next user template.
    mov dword [rsi],TOK_IM_END
    mov dword [rsi+4],TOK_NL
    add rsi,8
    sub edx,2
.build:
    xor ecx,ecx
    xor r8d,r8d
%ifdef BIOS_NET
    call tok_build_chat_prompt_sys
%else
    call tok_build_chat_prompt
%endif
    test rax,rax
    jle .long
    test r12d,r12d
    jz .budget
    add eax,2
.budget:
%ifdef BIOS_NET
    ; The system turn is restored when the previous conversation exceeds the budget.
    cmp byte [agent_tools_on],0
    je .fit
    test r12d,r12d
    jz .fit
    lea rcx,[rax+r12]
    cmp rcx,QWEN_PROMPT_LIMIT
    jbe .fit
    mov dword [qwen_history],0
    say qwen_fresh
    jmp .rebuild
.fit:
%endif
    call qwen_budget
    jc .long
    test r14d,r14d
    je .begin
    ; The previous turn separators are skipped when prefill restarts at position zero.
    mov [qwen_history],r12d
    mov dword [ui_color],GOLD
    say qwen_fresh
.begin:
%ifdef BIOS_NET
    ; HTTP dispatch is deferred while the local turn owns the shared model buffers.
    mov byte [net_in_infer],1
%endif
    add r14,[rbx+CTX_BUF_PROMPT]
    UI_CALL ui_begin
    UI_CALL ui_reading
.prefill:
    mov ecx,r12d
    sub ecx,[qwen_history]
    lea rdi,[r14+rcx*4]
    call qwen_prefill_step
%ifdef BIOS_NET
    call bios_net_tick
%endif
    UI_CALL ui_prefill
    mov al,'.'
    call emit_serial_only
    cmp r12,r13
    jb .prefill
    mov al,13
    call emit_serial_only
    mov al,10
    call emit_serial_only
    UI_CALL ui_replying
    mov dword [ui_color],PINK
    say qwen_role
    mov dword [ui_color],ICE
%ifdef QWEN_DEMO
    mov r14d,4
%else
    mov r14d,QWEN_CONTEXT
    sub r14d,r13d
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
    ; The final answer token is cached even when the decode limit is reached.
    mov edi,r13d
    mov rsi,r12
    xor edx,edx
    dec r14d
    setnz dl
    call transformer_forward
%ifdef BIOS_NET
    call bios_net_tick
%endif
    inc r12
    test r14d,r14d
    jnz .sample
%ifndef QWEN_DEMO
    mov dword [ui_color],GOLD
    say qwen_limit
%endif
.end:
%ifdef BIOS_NET
    mov byte [net_in_infer],0
%endif
    mov [qwen_history],r12d
    jmp .newline
.failed:
    say qwen_token_fail
    jmp halt
.long:
    say qwen_long
.newline:
    call nl
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

sys_mmap_anon:
    add rdi,63
    jc .oom
    and rdi,-64
    cmp byte [qwen_alloc_high],0
    je .low
    mov rsi,rdi
    call high_alloc_local
    test rax,rax
    jz .low_restore
    mov rdx,rax
    mov rdi,rax
    mov rcx,rsi
    shr rcx,3
    xor eax,eax
    rep stosq
    mov rax,rdx
    ret
.low_restore:
    mov rdi,rsi
.low:
    mov rax,[qwen_heap]
    mov rcx,rdi
    add rdi,rax
    jc .oom
    mov edx,QWEN_LIMIT
    cmp rdi,rdx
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
    mov eax,[ui_pos]
    mov [ui_input_start],eax
    lea rdi,[qwen_line]
    xor ecx,ecx
.cursor:
    UI_CALL ui_cursor
.wait:
%ifdef BIOS_NET
    call bios_net_tick
%endif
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
    mov ah,al
    in al,0x60
    test ah,0xe0
    jnz .wait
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
    ; A UTF-8 input character occupies one display cell.
.erase:
    dec ecx
    jz .erased
    mov al,[rdi+rcx]
    and al,0xc0
    cmp al,0x80
    je .erase
.erased:
    UI_CALL ui_cursor_clear
    UI_CALL ui_retype
    mov al,8
    call emit_serial_only
    mov al,32
    call emit_serial_only
    mov al,8
    call emit_serial_only
    jmp .cursor
.done:
    test ecx,ecx
    jz .wait
    UI_CALL ui_cursor_clear
    mov byte [rdi+rcx],0
    jmp nl

%include "bios/qwen_commands.inc"
%ifdef BIOS_NET
%include "bios/qwen_http.inc"
%endif

qwen_keys: db 0,0,'1234567890-=',8,0,'qwertyuiop[]',13,0,'asdfghjkl;',39,96,0,92,'zxcvbnm,./',0,0,0,32
qwen_caps: db 0,0,'!@#$%^&*()_+',8,0,'QWERTYUIOP{}',13,0,'ASDFGHJKL:',34,'~',0,'|ZXCVBNM<>?',0,0,0,32
qwen_header: incbin "build/qwen/header.bin"
qwen_shift: db 0
qwen_heap: dq (QWEN_BASE+QWEN_BYTES+63) & -64
qwen_ram_base: dq QWEN_BASE
qwen_ram_model: dq QWEN_BYTES
qwen_kv_bytes: dq 0
qwen_high_bytes: dq 0
qwen_alloc_high: db 0
qwen_rng: dq 0x61061061
qwen_temp: dd 0.7
qwen_top_p: dd 0.9
qwen_role: db 'Qwen3> ',0
qwen_prompt: db '  You> ',0
%ifndef QWEN_TUNED
qwen_smoke: db 'Say hello.',0
%endif
%ifdef QWEN_MIRROR
qwen_crc_fail: db 'Model CRC32 mismatch',0
qwen_crc_pass: db `Model CRC32 PASS\r\n`,0
%endif
%ifdef QWEN_DEMO
qwen_banner: db `SM61 SYNTHETIC Q8 TEST 2 layers, expected AAAA\r\n`,0
%else
qwen_banner: db 'SM61 ',QWEN_TITLE,`\r\n`,0
%endif
%ifdef QWEN_TUNED
qwen_copy: db `Timing SM61 and available CPU paths...\r\n`,0
%elifdef QWEN_AUTO
qwen_copy: db `Model validated, timing SM61 and SSE2...\r\n`,0
%else
qwen_copy: db `Model validated, caching layers in VRAM...\r\n`,0
%endif
%ifndef QWEN_TUNED
qwen_uploaded: db `Prompt: Say hello.\r\n`,0
%endif
qwen_ready: db `Type /help for commands.\r\n`,0
qwen_bad: db 'Invalid model: ',0
qwen_oom: db 'KV cache or GPU launch allocation failed',0
qwen_token_fail: db 'Token check failed',0
qwen_long: db 'Prompt too long',0
qwen_fresh: db `Context full. Starting fresh without history.\r\n`,0
%ifndef QWEN_DEMO
qwen_limit: db `\r\nReply stopped at the context limit.`,0
%endif
section .bss
qwen_line: resb 384
section .text
