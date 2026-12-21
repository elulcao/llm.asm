%ifndef SASS_SM61_INC
%define SASS_SM61_INC
; The SM61 addition sequence is verified on GP106 with the default control word.
; Code is groups of one 64-bit control word plus three 64-bit instructions.
; Control word = c0 | c1<<21 | c2<<42, each c = stall | yield<<4 | wbar<<5 | rbar<<8 | wait<<11 | reuse<<17 (UNVERIFIED packing).

%define S61_OP_EXIT 0xe30000000007000f
%define S61_OP_NOP  0x50b0000000070f00

%macro S61_CTRL 6
    dq (%1)|((%2)<<4)|((%3)<<5)|((%4)<<8)|((%5)<<11)|((%6)<<17)
%endmacro

%define S61_C_DEFAULT 0x0000000f|(1<<4)|(7<<5)|(7<<8)
%define S61_C3(a,b,c) ((a)|((b)<<21)|((c)<<42))

%macro S61_GROUP 3
    dq S61_C3(S61_C_DEFAULT,S61_C_DEFAULT,S61_C_DEFAULT)
    dq %1
    dq %2
    dq %3
%endmacro
; The output pointer is passed in c[0][0x140], followed by two unsigned words.
%macro S61_ADD_U32 0
    ; MOV R2, c[0][0x140] / MOV R3, c[0][0x144] / MOV R0, c[0][0x148]
    S61_GROUP 0x4c98078005070002, 0x4c98078005170003, 0x4c98078005270000
    ; IADD R0, R0, c[0][0x14c] / STG.E [R2], R0 / EXIT
    S61_GROUP 0x4c10000005370000, 0xeedc200000070200, S61_OP_EXIT
%endmacro

; Two independent destinations are tracked by write barriers 0 and 1.
%define S61_WRITE(n) ((S61_C_DEFAULT) & ~(7<<5) | ((n)<<5))
%define S61_WAIT_BOTH ((S61_C_DEFAULT) | (3<<11))
%define S61_BLOCK_SHIFT 6

%macro S61_COPY_U32 0
    ; One word is assigned to each thread of a 64 thread block.
    dq S61_C3(S61_WRITE(0),S61_WRITE(1),S61_WAIT_BOTH)
    dq 0xf0c8000002570000, 0xf0c8000002170001, 0x5c18000000170000 | (S61_BLOCK_SHIFT<<39)
    ; Source and destination are passed at c[0][0x160] and c[0][0x168] without a low word carry.
    S61_GROUP 0x4c18010005870002, 0x4c98078005970003, 0x4c18010005a70004
    dq S61_C3(S61_WRITE(0),S61_C_DEFAULT,((S61_C_DEFAULT)|(1<<11)))
    dq 0xeed4200000070200, 0x4c98078005b70005, 0xeedc200000070400
    S61_GROUP S61_OP_EXIT, S61_OP_NOP, S61_OP_NOP
%endmacro

; The three arrays are contained below 4 GiB in the BIOS arena.
%macro S61_BINARY 1
    ; R0 is formed from CTAID.X shifted by six bits and TID.X in R1.
    dq S61_C3(S61_WRITE(0),S61_WRITE(1),S61_WAIT_BOTH)
    dq 0xf0c8000002570000, 0xf0c8000002170001, 0x5c18000000170000 | (S61_BLOCK_SHIFT<<39)
    ; The scaled index is added to the low words of A, B and output by ISCADD.
    S61_GROUP 0x4c18010005070002, 0x4c18010005270004, 0x4c18010005470006
    ; Each address pair is completed with the high word from constant memory.
    S61_GROUP 0x4c98078005170003, 0x4c98078005370005, 0x4c98078005570007
    ; LDG.E R0, [R2] / LDG.E R1, [R4] / binary operation on R0 and R1
    dq S61_C3(S61_WRITE(0),S61_WRITE(1),S61_WAIT_BOTH)
    dq 0xeed4200000070200, 0xeed4200000070401, %1
    ; STG.E [R6], R0 / EXIT / NOP
    S61_GROUP 0xeedc200000070600, S61_OP_EXIT, S61_OP_NOP
%endmacro

%macro S61_VADD_U32 0
    S61_BINARY 0x5c10000000170000
%endmacro

%macro S61_RESIDUAL_F32 0
    S61_BINARY 0x5c58000000170000
%endmacro

%macro S61_GATE_F32 0
    S61_BINARY 0x5c68000000170000
%endmacro

; One row is assigned to each CTA and one column to each thread.
%macro S61_MATMUL_F32 0
    ; R0 = row, R1 = column, R8 = 16 * row + column.
    dq S61_C3(S61_WRITE(0),S61_WRITE(1),S61_WAIT_BOTH)
    dq 0xf0c8000002570000, 0xf0c8000002170001, 0x5c18020000170008
    ; R2, R4 and R6 address A[row,0], B[0,column] and C[row,column].
    S61_GROUP 0x4c18030005070002, 0x4c18010005270104, 0x4c18010005470806
    S61_GROUP 0x4c98078005170003, 0x4c98078005370005, 0x4c98078005570007
    ; Each FFMA is gated by both loads, with RZ used for the initial addend.
    %assign %%k 0
    %assign %%acc 255
    %rep 16
        dq S61_C3(S61_WRITE(0),S61_WRITE(1),S61_WAIT_BOTH)
        dq 0xeed4200000070200 | ((%%k * 4) << 20)
        dq 0xeed4200000070401 | ((%%k * 64) << 20)
        dq 0x5980000000170008 | (%%acc << 39)
        %assign %%acc 8
        %assign %%k %%k+1
    %endrep
    S61_GROUP 0xeedc200000070608, S61_OP_EXIT, S61_OP_NOP
%endmacro

%define S61_ISCADD(d,a,b,n) (0x5c18000000070000 | (d) | ((a)<<8) | ((b)<<20) | ((n)<<39))
%define S61_READ(n) (((S61_C_DEFAULT) & ~(7<<8)) | ((n)<<8))
%define S61_BAR_SYNC 0xf0a81b8000070000
%define S61_TILE_BYTES (8*8*4)

; Four CTAs of 64 threads are mapped to the four 8 by 8 output tiles.
%macro S61_MATMUL_TILED_F32 0
    ; Local row and column are extracted from TID.X and tile coordinates from CTAID.X.
    dq S61_C3(S61_WRITE(0),S61_WRITE(1),S61_WAIT_BOTH)
    dq 0xf0c8000002170000, 0xf0c8000002570001, 0x3828000000370009
    S61_GROUP 0x384700000077000a, 0x382800000017010b, 0x384700000017010c
    ; Global row R13 and column R14 are combined with local coordinates for A and B.
    S61_GROUP S61_ISCADD(13,11,9,3), S61_ISCADD(14,12,10,3), S61_ISCADD(2,13,10,4)
    S61_GROUP S61_ISCADD(4,9,14,4), S61_ISCADD(6,13,14,4), S61_ISCADD(11,0,255,2)
    S61_GROUP 0x4c18010005070202, 0x4c18010005270404, 0x4c18010005470606
    S61_GROUP 0x4c98078005170003, 0x4c98078005370005, 0x4c98078005570007
    ; Shared byte offsets are held in R11 for stores, R9 for A and R10 for B.
    S61_GROUP S61_ISCADD(9,9,255,5), S61_ISCADD(10,10,255,2), S61_OP_NOP
    %assign %%acc 255
    %assign %%base 0
    %rep 2
        ; Shared storage is reused only after both warps have consumed the first tile.
        %if %%base
            S61_GROUP S61_BAR_SYNC, S61_OP_NOP, S61_OP_NOP
        %endif
        dq S61_C3(S61_WRITE(0),S61_WRITE(1),S61_WAIT_BOTH)
        dq 0xeed4200000070200 | ((%%base*4)<<20)
        dq 0xeed4200000070401 | ((%%base*64)<<20)
        dq S61_OP_NOP
        ; Both STS source reads are retired before BAR.SYNC 0.
        dq S61_C3(S61_READ(0),S61_READ(1),S61_WAIT_BOTH)
        dq 0xef5c000000070b00, 0xef5c000000070b01 | (S61_TILE_BYTES<<20), S61_BAR_SYNC
        %assign %%k 0
        %rep 8
            dq S61_C3(S61_WRITE(0),S61_WRITE(1),S61_WAIT_BOTH)
            dq 0xef4c000000070900 | ((%%k*4)<<20)
            dq 0xef4c000000070a01 | ((S61_TILE_BYTES+%%k*32)<<20)
            dq 0x5980000000170008 | (%%acc<<39)
            %assign %%acc 8
            %assign %%k %%k+1
        %endrep
        %assign %%base %%base+8
    %endrep
    S61_GROUP 0xeedc200000070608, S61_OP_EXIT, S61_OP_NOP
%endmacro
%endif
