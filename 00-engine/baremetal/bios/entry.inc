; Head shared by the BIOS payloads: stage 2 jumps to image+4 in long mode on its identity map.
%include "bios/bios.inc"
bits 64
default rel
org BIOS_PAYLOAD_ADDR
section .text
image:
    dd (data_end-image)/BIOS_SECTOR
bios_entry:
    cld
    lea rsp,[stack_top]
    lea rdi,[bss_start]
    lea rcx,[bss_end]
%ifdef BIOS_NET
; Network buffers must end below the model window at 64 MiB.
    cmp rcx,0x4000000
    jb .bss_fits
    cli
    hlt
    jmp $-2
.bss_fits:
%endif
    sub rcx,rdi
    shr rcx,3
    xor eax,eax
    rep stosq
    jmp main
section .bss align=4096
bss_start:
    resb 65536
stack_top:
section .text

; Closes the image on a sector boundary and marks where zero-filled memory ends.
%macro bios_image_end 0
    align BIOS_SECTOR,db 0
data_end:
section .bss
    resb (4096 - ($-$$) % 4096) % 4096
bss_end:
%endmacro

%imacro reserve_align 1
    resb (%1 - ($-$$) % %1) % %1
%endmacro
