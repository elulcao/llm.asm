; Records are packed by transformer.py as a name, code size, output offset and eight reference floats.
%define SM61_RECORD_BYTES 64
%define SM61_WIDTH 8

; The workspace is retained across launches and each completion is checked before the next submission.
sm61_decode:
    say sm61_prompt
    mov edi,[sm61_model]
    mov esi,2
    call driver_alloc
    test rax,rax
    jz .alloc
    mov r12,rax
    mov rdi,rax
    lea rsi,[sm61_model+12]
    mov ecx,[sm61_model]
    rep movsb
    mov r13,rsi
    mov r14d,[sm61_model+4]
.stage:
    mov rdi,r13
    call puts
    mov edi,ADD_DONE+8
    lea rsi,[r13+SM61_RECORD_BYTES]
    mov edx,[r13+24]
    call gp10x_prepare_launch
    test rax,rax
    jz .alloc
    mov rbx,rax
    mov word [rbx+ADD_QMD+18*4+2],SM61_WIDTH
    mov byte [rbx+ADD_QMD+123],16
    mov [rbx+ADD_CBUF+0x140],r12
    call gp10x_submit_launch
    test eax,eax
    jz .timeout
    cmp qword [rbx+ADD_DONE],1
    jne .completion
    mov r15d,[r13+28]
    add r15,r12
    xor ecx,ecx
.check:
    movss xmm0,[r15+rcx*4]
    subss xmm0,[r13+32+rcx*4]
    movd eax,xmm0
    and eax,0x7fffffff
    ; NaNs and infinities exceed the positive FP32 tolerance in unsigned order.
    cmp eax,__float32__(0.0001)
    ja .mismatch
    inc ecx
    cmp ecx,SM61_WIDTH
    jb .check
    say sm61_stage_pass
    mov eax,[r13+24]
    lea r13,[r13+rax+SM61_RECORD_BYTES]
    dec r14d
    jnz .stage
    ; The earliest maximum is selected from the GPU logits.
    xor edx,edx
    mov ecx,1
.argmax:
    movss xmm0,[r15+rcx*4]
    ucomiss xmm0,[r15+rdx*4]
    cmova edx,ecx
    inc ecx
    cmp ecx,SM61_WIDTH
    jb .argmax
    say sm61_token
    mov eax,edx
    call hex32
    cmp edx,[sm61_model+8]
    jne .token_fail
    say sm61_model_pass
    mov eax,1
    ret
.alloc:
    xor eax,eax
    ret
.timeout:
    say sm61_timeout
    jmp .failed
.completion:
    say sm61_completion
    jmp .failed
.token_fail:
    say k_expected
    mov eax,[sm61_model+8]
    call hex32
    jmp .failed
.mismatch:
    say sm61_mismatch
    mov eax,ecx
    call hex32
    say k_expected
    mov eax,[r13+32+rcx*4]
    call hex32
    say k_actual
    mov eax,[r15+rcx*4]
    call hex32
.failed:
    mov eax,-1
    ret

sm61_prompt: db `SM61 INT8 DECODER tokens=2,5 width=8\r\n`,0
sm61_stage_pass: db ` PASS 8/8\r\n`,0
sm61_timeout: db ' TIMEOUT',0
sm61_completion: db ' FAIL completion',0
sm61_mismatch: db ' FAIL index=',0
sm61_token: db 'SM61 NEXT TOKEN=',0
sm61_model_pass: db `\r\nSM61 DECODER PASS\r\n`,0
align 8,db 0
sm61_model: incbin "build/sm61_decoder.bin"
