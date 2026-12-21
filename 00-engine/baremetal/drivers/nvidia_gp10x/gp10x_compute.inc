%include "../kernels/sm61/sass_sm61.inc"

; A single coherent allocation is shared by the CPU and the GR channel.
%define ADD_CODE    0
%define ADD_QMD     0x400
%define ADD_CBUF    (ADD_QMD + 0x100)
%define ADD_PUSH    (ADD_CBUF + GP10X_UNV_CBUF0_BYTES)
%define ADD_RESULT  (ADD_PUSH + 0x100)
%define ADD_DONE    (ADD_RESULT + 0x40)
%define VEC_THREADS (1 << S61_BLOCK_SHIFT)
%define VEC_BLOCKS  4
%define VEC_COUNT   (VEC_THREADS * VEC_BLOCKS)
%define VEC_BYTES   (VEC_COUNT * 4)
%define VEC_A       (ADD_DONE + 0x40)
%define VEC_B       (VEC_A + VEC_BYTES)
%define VEC_OUT     (VEC_B + VEC_BYTES)
%define MAT_DIM     16
%if VEC_COUNT != MAT_DIM * MAT_DIM
    %error "Matrix and vector buffers must each hold 256 words"
%endif
%define ADD_DWORDS  ((gp10x_add_end - gp10x_add_push) / 4)
%define GP10X_COMPUTE_HDR(method,count) ((2<<28) | ((count)<<16) | (1<<13) | ((method)>>2))

gp10x_add_passed:
    xor eax,eax
    cmp qword [rbx+ADD_DONE],1
    jne .out
    cmp dword [rbx+ADD_RESULT],42
    sete al
.out:
    ret

gp10x_add_prepare:
    mov edi,ADD_DONE+8
    lea rsi,[gp10x_add_code]
    mov edx,gp10x_add_push-gp10x_add_code
    call gp10x_prepare_launch
    test rax,rax
    jz .out
    lea rcx,[rax+ADD_RESULT]
    mov [rax+ADD_CBUF+0x140],rcx
    mov dword [rax+ADD_CBUF+0x148],19
    mov dword [rax+ADD_CBUF+0x14c],23
    mov dword [rcx],-1
.out:
    ret

gp10x_vector_prepare:
    mov edi,VEC_OUT+VEC_BYTES
    lea rsi,[gp10x_vector_code]
    mov edx,gp10x_vector_end-gp10x_vector_code
    call gp10x_prepare_launch
    test rax,rax
    jz .out
    mov dword [rax+ADD_QMD+12*4],VEC_BLOCKS
    mov word [rax+ADD_QMD+18*4+2],VEC_THREADS
    call gp10x_bind_arrays
    xor ecx,ecx
.init:
    mov edx,ecx
    imul edx,ecx
    add edx,19
    mov [rax+VEC_A+rcx*4],edx
    lea edx,[rcx+rcx*2+23]
    mov [rax+VEC_B+rcx*4],edx
    mov dword [rax+VEC_OUT+rcx*4],-1
    inc ecx
    cmp ecx,VEC_COUNT
    jb .init
.out:
    ret

; The first mismatching index and expected sum are returned in ECX and EDX.
gp10x_vector_check:
    xor ecx,ecx
.loop:
    mov edx,[rbx+VEC_A+rcx*4]
    add edx,[rbx+VEC_B+rcx*4]
    cmp [rbx+VEC_OUT+rcx*4],edx
    jne .out
    inc ecx
    cmp ecx,VEC_COUNT
    jb .loop
.out:
    ret

gp10x_bind_arrays:
    lea rcx,[rax+VEC_A]
    mov [rax+ADD_CBUF+0x140],rcx
    lea rcx,[rax+VEC_B]
    mov [rax+ADD_CBUF+0x148],rcx
    lea rcx,[rax+VEC_OUT]
    mov [rax+ADD_CBUF+0x150],rcx
    ret

%macro GP10X_FP32_PREPARE 3
gp10x_%{1}_prepare:
    mov edi,VEC_OUT+VEC_BYTES
    lea rsi,[gp10x_%{1}_code]
    mov edx,gp10x_%{1}_end-gp10x_%{1}_code
    call gp10x_prepare_launch
    test rax,rax
    jz .out
    mov dword [rax+ADD_QMD+12*4],%2
    mov word [rax+ADD_QMD+18*4+2],%3
    mov byte [rax+ADD_QMD+123],16
    %ifidni %1,tiled
        mov dword [rax+ADD_QMD+17*4],2*S61_TILE_BYTES
    %endif
    jmp gp10x_fp32_init
.out:
    ret
%endmacro

GP10X_FP32_PREPARE matrix,MAT_DIM,MAT_DIM
GP10X_FP32_PREPARE tiled,4,64
GP10X_FP32_PREPARE residual,VEC_BLOCKS,VEC_THREADS
GP10X_FP32_PREPARE gate,VEC_BLOCKS,VEC_THREADS

gp10x_fp32_init:
    call gp10x_bind_arrays
    ; Both input arrays are filled with signed eighths from a fixed seed.
    mov edx,2
    xor ecx,ecx
.fill:
    imul edx,edx,1664525
    add edx,1013904223
    mov esi,edx
    sar esi,24
    cvtsi2ss xmm0,esi
    mulss xmm0,[gp10x_eighth]
    movss [rax+VEC_A+rcx*4],xmm0
    inc ecx
    cmp ecx,2*VEC_COUNT
    jb .fill
    lea rdi,[rax+VEC_OUT]
    mov rdx,rax
    mov eax,-1
    mov ecx,VEC_COUNT
    rep stosd
    mov rax,rdx
    ret

; All products and partial sums are exact multiples of 1/64 within FP32 precision.
gp10x_matrix_check:
    xor ecx,ecx
.element:
    mov esi,ecx
    and esi,-MAT_DIM
    lea rsi,[rbx+VEC_A+rsi*4]
    mov edi,ecx
    and edi,MAT_DIM-1
    lea rdi,[rbx+VEC_B+rdi*4]
    xorps xmm0,xmm0
    mov r8d,MAT_DIM
.dot:
    movss xmm1,[rsi]
    mulss xmm1,[rdi]
    addss xmm0,xmm1
    add rsi,4
    add rdi,MAT_DIM*4
    dec r8d
    jnz .dot
    movd edx,xmm0
    cmp [rbx+VEC_OUT+rcx*4],edx
    jne .out
    inc ecx
    cmp ecx,VEC_COUNT
    jb .element
.out:
    ret

%macro GP10X_FP32_CHECK 2
gp10x_%{1}_check:
    xor ecx,ecx
.loop:
    movss xmm0,[rbx+VEC_A+rcx*4]
    %2 xmm0,[rbx+VEC_B+rcx*4]
    movd edx,xmm0
    cmp [rbx+VEC_OUT+rcx*4],edx
    jne .out
    inc ecx
    cmp ecx,VEC_COUNT
    jb .loop
.out:
    ret
%endmacro

GP10X_FP32_CHECK residual,addss
GP10X_FP32_CHECK gate,mulss

gp10x_submit_launch:
    lea rdi,[rbx+ADD_PUSH]
    mov esi,ADD_DWORDS
    call driver_submit_compute
    lea rdi,[rbx+ADD_DONE]
    mov esi,1
    jmp driver_wait_u64

; Allocation size, kernel address and byte count are supplied in RDI, RSI and EDX.
gp10x_prepare_launch:
    push rbx
    push rsi
    push rdx
    mov esi,2
    call driver_alloc
    pop rdx
    pop rsi
    test rax,rax
    jz .out
    mov rbx,rax
    mov rdi,rax
    xor eax,eax
    mov ecx,(ADD_DONE+8)/8
    rep stosq
    lea rdi,[rbx+ADD_CODE]
    mov ecx,edx
    shr ecx,3
    rep movsq
    lea rdi,[rbx+ADD_PUSH]
    lea rsi,[gp10x_add_push]
    mov ecx,ADD_DWORDS
    rep movsd
    lea rax,[rbx+ADD_QMD]
    shr rax,8
    mov [rbx+ADD_PUSH+gp10x_add_pcas-gp10x_add_push],eax

    lea rcx,[rbx+ADD_CBUF]
    mov r10,rcx
    lea rdi,[rbx+ADD_QMD]
    lea rsi,[rbx+ADD_CODE]
    mov r8d,8
    xor r9d,r9d
    call driver_fill_launch

    ; A single word is released after a system memory barrier in QMD v2.1.
    lea rdi,[rbx+ADD_QMD]
    GP10X_QMD 134,134,1
    GP10X_QMD 138,138,1
    GP10X_QMD 189,191,7
    GP10X_QMD 366,366,1
    lea rax,[rbx+ADD_DONE]
    mov [rdi+23*4],eax
    shr rax,32
    mov [rdi+24*4],eax
    GP10X_QMD 799,799,1
    mov dword [rdi+25*4],1
    mov rax,rbx
.out:
    pop rbx
    ret

align 8,db 0
gp10x_add_code:
    S61_ADD_U32
gp10x_add_push:
    ; The BIOS arena is below 4 GiB and the program offset is relative to zero.
    dd GP10X_COMPUTE_HDR(0,1),0xc1c0
    dd GP10X_COMPUTE_HDR(0x1608,2),0,0
    dd GP10X_COMPUTE_HDR(0x0214,1),GP10X_UNV_SHARED_WIN
    dd GP10X_COMPUTE_HDR(0x077c,1),GP10X_UNV_LOCAL_WIN
    dd GP10X_COMPUTE_HDR(0x02b4,1)
gp10x_add_pcas:
    dd 0
    dd GP10X_COMPUTE_HDR(0x02bc,1),3
gp10x_add_end:
align 8,db 0
gp10x_vector_code:
    S61_VADD_U32
gp10x_vector_end:
gp10x_matrix_code:
    S61_MATMUL_F32
gp10x_matrix_end:
gp10x_tiled_code:
    S61_MATMUL_TILED_F32
gp10x_tiled_end:
times -((gp10x_tiled_end-gp10x_tiled_code) > ADD_QMD) db 0
gp10x_residual_code:
    S61_RESIDUAL_F32
gp10x_residual_end:
gp10x_gate_code:
    S61_GATE_F32
gp10x_gate_end:
gp10x_eighth: dd 0.125
