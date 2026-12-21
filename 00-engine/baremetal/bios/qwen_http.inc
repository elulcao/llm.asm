; BIOS NET engine for net/http_openai.inc: every request is stateless and runs on the BSP.
%define BIOS_HTTP_TAIL 7                ; <|im_start|> assistant NL, then the empty think block
%define BIOS_HTTP_TOPK 40

; bios_http_fit(rdi = req) -> eax 0 = the chat prompt is tokenised into CTX_BUF_PROMPT, 1 = it exceeds the context
bios_http_fit:
    push rbx
    push r12
    push r13
    push r14
    sub rsp,40
    lea rax,[g_ctx]
    mov r14,[rax+CTX_BUF_PROMPT]
    mov r12,[rdi+HREQ_MSGS_PTR]
    mov rbx,[rdi+HREQ_MSG_COUNT]
    xor r13d,r13d                       ; tokens so far
    test rbx,rbx
    jz .tail
    cmp byte [http_req_tools],0
    jne .msg
    xor edi,edi
    mov rcx,rbx
.check_role:
    imul rax,rcx,HTTP_MSG_ENTRY_SZ
    cmp qword [r12+rax-HTTP_MSG_ENTRY_SZ],0
    je .msg
    loop .check_role
    call http_tools_allowed
    test eax,eax
    jz .msg
    ; A temporary system message is encoded without modifying the parsed request.
    call bios_status
    lea rax,[bios_facts]
    sub rdi,rax
    mov qword [rsp],0
    mov [rsp+8],rax
    mov [rsp+16],rdi
    mov [rsp+24],r12
    mov r12,rsp
.msg:
    test rbx,rbx
    jz .tail
    mov dword [r14+r13*4],TOK_IM_START
    mov eax,TOK_USER
    mov rcx,[r12]
    mov edx,TOK_SYSTEM
    test rcx,rcx
    cmovz eax,edx
    mov edx,TOK_ASSISTANT
    cmp rcx,2
    cmove eax,edx
    mov [r14+r13*4+4],eax
    mov dword [r14+r13*4+8],TOK_NL
    add r13,3
    mov rcx,QWEN_PROMPT_LIMIT-2-BIOS_HTTP_TAIL
    sub rcx,r13
    jle .long
    xor eax,eax
    mov rsi,[r12+16]
    test rsi,rsi
    jz .text_done
    mov rdi,[r12+8]
    lea rdx,[r14+r13*4]
    call tok_encode_bpe
    test rax,rax
    js .long
.text_done:
    add r13,rax
    mov dword [r14+r13*4],TOK_IM_END
    mov dword [r14+r13*4+4],TOK_NL
    add r13,2
    cmp r12,rsp
    jne .next
    mov r12,[rsp+24]
    jmp .msg
.next:
    add r12,HTTP_MSG_ENTRY_SZ
    dec rbx
    jmp .msg
.tail:
    lea rax,[r13+BIOS_HTTP_TAIL]
    cmp rax,QWEN_PROMPT_LIMIT
    ja .long
    mov dword [r14+r13*4],TOK_IM_START
    mov dword [r14+r13*4+4],TOK_ASSISTANT
    mov dword [r14+r13*4+8],TOK_NL
    mov dword [r14+r13*4+12],TOK_THINK_START
    mov dword [r14+r13*4+16],TOK_NL2
    mov dword [r14+r13*4+20],TOK_THINK_END
    mov dword [r14+r13*4+24],TOK_NL2
    add r13,BIOS_HTTP_TAIL
    mov [bios_http_ntok],r13d
    xor eax,eax
    jmp .out
.long:
    mov eax,1
.out:
    add rsp,40
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

; bios_http_pump(rbx = req) -> eax 0 = the client connection is gone; the NIC is polled and ACKs and pings keep flowing
bios_http_pump:
    sub rsp,8
    call net_poll
    mov rdi,[rbx+HREQ_CB_CTX]
    call http_sse_keepalive
    add rsp,8
    mov rax,[rbx+HREQ_CB_CTX]
    xor ecx,ecx
    cmp byte [rax+TCB_STATE],TCP_CLOSED
    setne cl
    mov eax,ecx
    ret

; bios_http_generate(rdi = req, rsi = stats): the bm_http_generate contract of net/http_openai.inc
; Prefill restarts at position zero, so the local chat KV prefix is dropped and the next local turn starts fresh.
bios_http_generate:
    push rbp
    push rbx
    push r12
    push r13
    push r14
    push r15
    mov rbp,rsp
    and rsp,-16
    sub rsp,48                          ; [rsp] temp, [rsp+4] top_p, [rsp+8] top_k, [rsp+16] rng, [rsp+24] ui_color
    mov rbx,rdi
    mov r15,rsi
    xor eax,eax
    mov [r15+HSTAT_COMP_TOKS],rax
    mov [r15+HSTAT_TPS10],rax
    mov [r15+HSTAT_FINISH],rax
    mov r13d,[bios_http_ntok]
    mov [r15+HSTAT_PROMPT_TOKS],r13
    mov eax,[ui_color]
    mov [rsp+24],eax
    ; Sampling stays greedy unless the request gives a positive temperature.
    mov dword [rsp+8],BIOS_HTTP_TOPK
    mov eax,[rbx+HREQ_TOP_K]
    test eax,eax
    cmovnz ecx,eax
    jz .k_default
    mov [rsp+8],ecx
.k_default:
    movss xmm1,[qwen_top_p]
    mov eax,[rbx+HREQ_TOP_P_MILLI]
    test eax,eax
    js .p_default
    cvtsi2ss xmm1,eax
    divss xmm1,[bios_http_k1000]
.p_default:
    movss [rsp+4],xmm1
    xor eax,eax
    mov ecx,[rbx+HREQ_TEMP_MILLI]
    test ecx,ecx
    jle .temp_set
    cvtsi2ss xmm0,ecx
    divss xmm0,[bios_http_k1000]
    movss [rsp],xmm0
    mov eax,1
.temp_set:
    mov [rsp+12],eax                    ; 1 = sample
    mov rax,[qwen_rng]
    cmp dword [rbx+HREQ_SEED_SET],0
    je .rng_set
    mov rax,[rbx+HREQ_SEED]
    or rax,1
.rng_set:
    mov [rsp+16],rax
    mov dword [qwen_history],0
    UI_CALL ui_begin
    UI_CALL ui_reading
    lea rax,[g_ctx]
    mov r14,[rax+CTX_BUF_PROMPT]
    xor r12d,r12d
.prefill:
    lea rdi,[r14+r12*4]
    call qwen_prefill_step
    UI_CALL ui_prefill
    call bios_http_pump
    test eax,eax
    jz .abort
    cmp r12,r13
    jb .prefill
    UI_CALL ui_replying
    ; The reply is limited by max_tokens and by the room the context leaves after the prompt.
    mov r14,[rbx+HREQ_MAX_TOKENS]
    mov eax,QWEN_CONTEXT
    sub eax,r13d
    cmp r14,rax
    cmova r14,rax
.sample:
    lea rcx,[g_ctx]
    mov rdi,[rcx+CTX_BUF_LOGITS]
    mov rsi,[rcx+CTX_VOCAB_SIZE]
    cmp dword [rsp+12],0
    jne .random
    call argmax_f32
    jmp .token
.random:
    mov rdx,rsi
    mov rsi,[rcx+CTX_BUF_PROBS]
    lea rcx,[rsp+16]
    mov r9d,[rsp+8]
    movss xmm0,[rsp]
    movss xmm1,[rsp+4]
    call sample_top_p
.token:
    lea rcx,[g_ctx]
    cmp rax,[rcx+CTX_EOS_1]
    je .stop
    cmp rax,[rcx+CTX_EOS_2]
    je .stop
    cmp rax,[rcx+CTX_VOCAB_SIZE]
    jae .stop
    mov r13d,eax
    mov rdx,[rcx+CTX_TOK_OFFS_PTR]
    mov esi,[rdx+rax*4+4]
    mov edx,[rdx+rax*4]
    sub esi,edx
    mov rdi,[rcx+CTX_TOK_BYTES_PTR]
    add rdi,rdx
    mov rdx,[rbx+HREQ_CB_CTX]
    call [rbx+HREQ_STREAM_CB]
    cmp eax,1
    je .counted
    cmp eax,-1                          ; stop sequence hit: count the token, then stop
    jne .abort
    inc qword [r15+HSTAT_COMP_TOKS]
    UI_CALL ui_token
    jmp .stop
.counted:
    inc qword [r15+HSTAT_COMP_TOKS]
    UI_CALL ui_token
    dec r14
    jz .length
    mov edi,r13d
    mov rsi,r12
    inc r12
    mov edx,1
    call transformer_forward
    call bios_http_pump
    test eax,eax
    jnz .sample
.abort:
    mov qword [r15+HSTAT_FINISH],2
    jmp .finish
.length:
    mov qword [r15+HSTAT_FINISH],1
    jmp .finish
.stop:
    mov qword [r15+HSTAT_FINISH],0
.finish:
    mov rax,[ui_rate]
    mov [r15+HSTAT_TPS10],rax
    mov dword [qwen_history],0
    mov eax,[rsp+24]
    mov [ui_color],eax
    UI_CALL ui_ready
    mov rsp,rbp
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

bios_http_k1000: dd 1000.0
bios_http_ntok: dd 0
