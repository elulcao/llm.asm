; One coherent launch allocation is reused only after the system release has completed.
%define Q8_INPUT (ADD_DONE+64)
%define Q8_OUTPUT (Q8_INPUT+3072*4)
%define Q8_ROWS 6144
%define Q8_STAGE_BYTES (128*3264)
%define Q8_CACHE_LAYERS 10

%macro Q8_UPLOAD_CODE 2
    mov edi,q8_%{1}_end-q8_%1
    mov esi,2
    call driver_alloc
    test rax,rax
    jz qwen_alloc_error
    mov [q8_programs+%2*8],rax
    mov rdi,rax
    lea rsi,[q8_%1]
    mov ecx,(q8_%{1}_end-q8_%1)/8
    rep movsq
%endmacro

q8_init:
    Q8_UPLOAD_CODE 1024,0
    Q8_UPLOAD_CODE 2048,1
    Q8_UPLOAD_CODE 3072,2
    mov edi,Q8_OUTPUT+4*Q8_ROWS
    lea rsi,[gp10x_add_code]
    xor edx,edx
    call gp10x_prepare_launch
    test rax,rax
    jz qwen_alloc_error
    mov [q8_launch],rax
    mov word [rax+ADD_QMD+18*4+2],32
    mov byte [rax+ADD_QMD+123],16
    lea rsi,[rax+ADD_QMD]
    lea rdi,[q8_template]
    mov ecx,32
    rep movsq
    lea rsi,[rax+Q8_INPUT]
    mov [rax+ADD_CBUF+0x148],rsi
    lea rsi,[rax+Q8_OUTPUT]
    mov [rax+ADD_CBUF+0x150],rsi
    mov edi,Q8_STAGE_BYTES
    mov esi,2
    call driver_alloc
    test rax,rax
    jz qwen_alloc_error
    mov [q8_stage],rax
    ; Only complete layers are cached below the tested VRAM high water mark.
    mov r12,[qwen_header+HDR_OFF_LAYERS]
    mov edi,[qwen_header+HDR_N_LAYERS]
    mov eax,Q8_CACHE_LAYERS
    cmp edi,eax
    cmova edi,eax
    imul rdi,[qwen_header+HDR_LAYER_STRIDE]
    lea rax,[r12+rdi]
    mov [q8_end],rax
    xor esi,esi
    call driver_alloc
    test rax,rax
    jz .no_vram
    sub rax,r12
    mov [q8_weights],rax
.upload:
    mov rdi,[q8_weights]
    add rdi,r12
    lea rsi,[r12+QWEN_BASE]
    mov r13d,[q8_end]
    sub r13d,r12d
    mov edx,0x1000000
    cmp r13d,edx
    cmova r13d,edx
    mov edx,r13d
    call driver_dma_copy
    test eax,eax
    jz .copy_failed
    ; Both ends of each chunk are checked through the physical PRAMIN window.
    mov r14,r12
    call .check_word
    jne .read_failed
    add r12,r13
    lea r14,[r12-4]
    call .check_word
    jne .read_failed
    mov al,'.'
    call emit
    cmp r12,[q8_end]
    jb .upload
    call nl
    say q8_resident
    ret
.no_vram:
    say q8_no_vram
    jmp .stage_only
.copy_failed:
    say q8_copy_failed
    mov eax,r12d
    call hex32
    call nl
    jmp .stage_only
.check_word:
    mov rdi,[q8_weights]
    mov rax,GP10X_VRAM_VA
    sub rdi,rax
    add rdi,r14
    call gp10x_vr32
    cmp eax,[r14+QWEN_BASE]
    ret
.read_failed:
    mov r15d,eax
    push rdi
    say q8_read_failed
    pop rax
    call hex32
    say k_expected
    mov eax,[r14+QWEN_BASE]
    call hex32
    say k_actual
    mov eax,r15d
    call hex32
    call nl
.stage_only:
    mov qword [q8_end],0
    say q8_staged
    ret

; Shared transformer ABI is W, x, output, rows, columns in RDI, RSI, RDX, RCX, R8.
tp_matmul_q8_0:
    push rbx
    push rbp
    push r12
    push r13
    push r14
    push r15
    mov rbx,[q8_launch]
    mov r12,rdi
    sub r12,QWEN_BASE
    mov r13,rdx
    mov r14,rcx
    mov r15,r8
    mov rbp,r8
    shr rbp,4
    add rbp,r8
    test r8d,1023
    jnz .invalid
    sub r8,1024
    cmp r8,2048
    ja .invalid
    cmp r14,151936
    ja .invalid
    test r14,r14
    jz .invalid
    cmp r12,QWEN_BYTES
    jae .invalid
    imul rcx,rbp
    add rcx,r12
    cmp rcx,QWEN_BYTES
    ja .invalid
    mov [q8_x],rsi
    cmp byte [q8_cpu],0
    jne .cpu
    lea rdi,[rbx+Q8_INPUT]
    mov ecx,r15d
    rep movsd
.chunk:
    lea rsi,[q8_template]
    lea rdi,[rbx+ADD_QMD]
    mov ecx,32
    rep movsq
    mov eax,r15d
    shr eax,10
    lea rsi,[q8_programs]
    mov eax,[rsi+rax*8-8]
    mov [rbx+ADD_QMD+8*4],eax
    cmp r12,[qwen_header+HDR_OFF_LAYERS]
    jb .stage
    mov rax,r14
    imul rax,rbp
    add rax,r12
    cmp rax,[q8_end]
    ja .stage
    mov rdx,[q8_weights]
    add rdx,r12
    mov eax,Q8_ROWS
    cmp r14,rax
    cmovb eax,r14d
    jmp .launch
.stage:
    ; Whole rows are staged in the coherent arena until the system release.
    mov eax,Q8_STAGE_BYTES
    xor edx,edx
    div ebp
    cmp r14,rax
    cmovb eax,r14d
    mov ecx,eax
    imul ecx,ebp
    shr ecx,3
    lea rsi,[r12+QWEN_BASE]
    mov rdi,[q8_stage]
    mov rdx,rdi
    rep movsq
.launch:
    mov [q8_count],eax
    mov [rbx+ADD_QMD+12*4],eax
    mov [rbx+ADD_CBUF+0x140],rdx
    mov qword [rbx+ADD_DONE],0
    mov ecx,eax
    lea rdi,[rbx+Q8_OUTPUT]
    mov eax,0x7fc00000
    rep stosd
    call gp10x_submit_launch
    test eax,eax
    jz .timeout
    cmp qword [rbx+ADD_DONE],1
    jne .timeout
    ; The first and last rows of every chunk are checked against the host model.
    xor r10d,r10d
    call .check_row
    mov r10d,[q8_count]
    dec r10d
    call .check_row
    mov eax,r15d
    shr eax,10
    bts dword [q8_checked],eax
    jc .checked
    say q8_width
    mov eax,r15d
    call hex32
    say q8_pass
.checked:
    mov ecx,[q8_count]
    lea rsi,[rbx+Q8_OUTPUT]
    mov rdi,r13
.copy:
    lodsd
    mov edx,eax
    and edx,0x7fffffff
    cmp edx,0x7f800000
    jae .invalid
    stosd
    dec ecx
    jnz .copy
    mov r13,rdi
    mov eax,[q8_count]
    sub r14,rax
    imul rax,rbp
    add r12,rax
    test r14,r14
    jnz .chunk
.return:
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbp
    pop rbx
    ret
; An outstanding GPU launch owns its buffers for the rest of the boot.
.cpu:
    xor r10d,r10d
.cpu_row:
    call .reference
    movss [r13+r10*4],xmm0
    inc r10
    cmp r10,r14
    jb .cpu_row
    jmp .return
.reference:
    push r10
    mov rdi,r10
    imul rdi,rbp
    add rdi,r12
    add rdi,QWEN_BASE
    lea rsi,[q8_reference]
    mov rdx,r15
    call dequant_row_q8_0
    lea rdi,[q8_reference]
    mov rsi,[q8_x]
    mov rdx,r15
    call dot_f32_avx2
    pop r10
    movd eax,xmm0
    and eax,0x7fffffff
    cmp eax,0x7f800000
    jae .invalid
    ret
.check_row:
    call .reference
    movd xmm1,eax
    addss xmm1,[q8_one]
    mulss xmm1,[q8_tolerance]
    movaps xmm2,xmm0
    subss xmm2,[rbx+Q8_OUTPUT+r10*4]
    movd eax,xmm2
    and eax,0x7fffffff
    movd edx,xmm1
    cmp eax,edx
    ja .mismatch
    ret
.mismatch:
    say q8_row
    mov eax,r10d
    call hex32
    say k_expected
    movd eax,xmm0
    call hex32
    say k_actual
    mov eax,[rbx+Q8_OUTPUT+r10*4]
    call hex32
    call nl
    jmp .invalid
.timeout:
    say q8_timeout
    call .diag
%ifdef QWEN_DEMO
    jmp halt
%else
    mov byte [q8_cpu],1
    say q8_fallback
    jmp .cpu
%endif
.invalid:
    say q8_invalid
    call .diag
    jmp halt
.diag:
    mov eax,r15d
    call hex32
    say q8_remaining
    mov eax,r14d
    call hex32
    say q8_offset
    mov eax,r12d
    call hex32
    jmp sm61_launch_status

q8_no_vram: db `VRAM model allocation failed\r\n`,0
q8_copy_failed: db `\r\nVRAM copy failed offset=`,0
q8_read_failed: db `\r\nVRAM readback failed address=`,0
q8_resident: db `VRAM layer cache ready. Remaining weights staged.\r\n`,0
q8_staged: db `All weights staged through system RAM.\r\n`,0
q8_fallback: db `GPU disabled. SSE2 projections for this boot.\r\n`,0
q8_offset: db ' offset=',0
q8_one: dd 1.0
q8_tolerance: dd 0.0002
q8_row: db 'Q8 FAIL row=',0
q8_width: db 'Q8 K=0x',0
q8_pass: db ` PASS\r\n`,0
q8_timeout: db 'Q8 TIMEOUT K=',0
q8_invalid: db 'Q8 INVALID K=',0
q8_remaining: db ' rows left=',0
%include "build/qwen/projections.inc"
section .bss
q8_programs: resq 3
q8_weights: resq 1
q8_end: resq 1
q8_stage: resq 1
q8_x: resq 1
q8_launch: resq 1
q8_count: resd 1
q8_template: resb 256
q8_checked: resd 1
q8_reference: resd 3072
q8_cpu: resb 1
section .text
