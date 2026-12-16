; Pascal GP106 kernels are aligned to 256 bytes.

bits 64

%include "sass_sm61.inc"

section .rodata align=256

global sass_kernels_start
global sass_kernels_end
global k_exit

align 256
sass_kernels_start:
k_exit:
    S61_GROUP S61_OP_EXIT, S61_OP_NOP, S61_OP_NOP
align 256
global k_add_u32
k_add_u32:
    S61_ADD_U32
align 256
global k_vadd_u32
k_vadd_u32:
    S61_VADD_U32
align 256
global k_matmul_f32
k_matmul_f32:
    S61_MATMUL_F32
align 256
global k_matmul_tiled_f32
k_matmul_tiled_f32:
    S61_MATMUL_TILED_F32
align 256
global k_residual_f32
k_residual_f32:
    S61_RESIDUAL_F32
align 256
global k_gate_f32
k_gate_f32:
    S61_GATE_F32
align 256
sass_kernels_end:
