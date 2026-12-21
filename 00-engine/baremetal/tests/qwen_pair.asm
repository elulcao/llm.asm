bits 64
default rel
%define BARE_METAL 1
%define BIOS_Q4_PAIR 1
%define QWEN_TUNED 1
%define BIOS_MAX_CPUS 1
%define reserve_align alignb
%include "../../shared/constants.inc"
%include "build/qwen/shared.inc"
%macro say 1
%endmacro
%include "bios/qwen_cpu.inc"
global _start
_start:
    ; Writes beyond the last activation block are detected at all production widths.
%macro check_width 1
    mov dword [q8_pair_xw+%1*2],-1
    mov dword [q8_pair_xs+%1/8],-1
    lea rdi,[layer_data]
    lea rsi,[inputs]
    mov edx,%1*4
    mov ecx,%1
    lea r8,[outputs]
    mov r9d,20
    mov eax,5
    call q8_pair_matmul
    cmp dword [q8_pair_xw+%1*2],-1
    jne halt
    cmp dword [q8_pair_xs+%1/8],-1
    jne halt
%endmacro
    check_width 2560
    check_width 4096
    check_width 9728
    lea rsi,[header]
    lea rdi,[model]
    mov ecx,(embed_data-header)/8
    rep movsq
    lea rdi,[embed]
    mov ecx,(layer_data-embed_data)/8
    rep movsq
    lea rdi,[layers]
    mov ecx,(tensor_end-layer_data)/8
    rep movsq
    lea rdi,[model]
    mov esi,model_end-model
    mov edx,128
    call model_init
    test rax,rax
    js halt
    mov edi,128
    call kv_reserve
    test rax,rax
    js halt
    ; Only the populated rows of the tied head are projected.
    mov qword [g_ctx+CTX_VOCAB_SIZE],256
    call q8_check_pair
    cmp byte [q8_pair_enabled],1
    jne halt
    cmp qword [q8_pair_stride],0
    jne halt
    cmp qword [q8_pair_ticks],1
    jne halt
    mov byte [q8_packed],1
    mov dword [clock],0
    mov dword [samples+12],5
    call q8_check_pair
    cmp qword [q8_pair_ticks],2
    jne halt
    cmp byte [q8_pair_enabled],0
    jne halt
    ; A faster result with a corrupt cache or logit must be rejected.
    mov dword [samples+12],4
    mov byte [corrupt],1
    call .reject
    mov byte [corrupt],2
    call .reject
    xor edi,edi
    jmp done
.reject:
    mov dword [clock],0
    call q8_check_pair
    cmp qword [q8_pair_ticks],0
    jne halt
    cmp byte [q8_pair_enabled],0
    jne halt
    ret
gp10x_tsc:
    mov eax,[clock]
    inc dword [clock]
    cmp eax,3
    jne .time
    cmp byte [corrupt],0
    je .time
    mov rdx,[g_ctx+CTX_BUF_LOGITS]
    cmp byte [corrupt],1
    jne .flip
    mov rdx,[g_ctx+CTX_KV_TABLE]
    mov rdx,[rdx]
.flip:
    xor byte [rdx],1
.time:
    lea rdx,[samples]
    mov eax,[rdx+rax*4]
    ret
str_len:
sys_write_all:
halt:
smp_run:
    mov edi,1
done:
    mov eax,60
    syscall
sys_mmap_anon:
    mov rsi,rdi
    xor edi,edi
    mov edx,3
    mov r10d,34
    mov r8,-1
    xor r9d,r9d
    mov eax,9
    syscall
    ret
sys_munmap:
    ret
tp_matmul_q8_0:
    mov [q8_mp],rdi
    mov [q8_mp+16],r8
    mov [q8_mp+32],rdx
    push rcx
    mov rdi,rsi
    mov rsi,r8
    call quantize_x_q8_0
    cmp byte [q8_packed],2
    jne .ready
    mov rdi,[q8_mp+16]
    call q4_pack_bytes
.ready:
    pop rdx
    lea rdi,[q8_mp]
    xor esi,esi
    xor ecx,ecx
    jmp q8_packed_job
section .data
clock: dd 0
samples: dd 0,2,3,4
smp_cores: dd 1
q8_cpu: db 1
q8_packed: db 2
corrupt: db 0

; Each Q4 row contains packed nibbles followed by half precision scales.
%macro rows 2
%assign i 0
%rep %1
    times %2/8 dd (0x1837e59a ^ (i*65537))
    times %2/32 dw 0x2000
%assign i i+1
%endrep
%endmacro
align 64
header:
    dd 0x4c4d5341,4,128,256,2,2,1,128,151936,128
    dd 1.0e-6,1.0e6,254,255,0x7ffff,31
    dq 128,embed-model,layers-model,(norm_data-layer_data)/2
    dq norm-model,model_end-model,0,127
    dq 64,1088,608896,608896
embed_data:
    rows 256,128
layer_data:
%rep 2
    times 512 dd 1.0
    rows 512,128
    rows 128,256
    rows 512,128
    rows 128,256
%endrep
norm_data:
    times 128 dd 1.0
tensor_end:

section .bss
alignb 64
model: resb 128+608896+16*(1 << 19)
embed: resb 151936*72
layers: resb norm_data-layer_data
norm: resb 128*4
model_end:
inputs: resd 2*9728
outputs: resd 10
