; Stage 1 MBR: loads stage 2 with INT 13h extended reads and jumps to it with DL intact.
%include "bios/bios.inc"
%ifndef BIOS_IMG_SECTORS
%error "BIOS_IMG_SECTORS must be defined"
%endif
bits 16
org 0x7c00
start:
    jmp 0:.go
.go:
    cli
    xor ax,ax
    mov ds,ax
    mov es,ax
    mov ss,ax
    mov sp,0x7c00
    sti
    mov [drive],dl
    mov si,msg_banner
    call print16
    mov ah,0x41
    mov bx,0x55aa
    int 0x13
    jc fail
    cmp bx,0xaa55
    jne fail
    mov si,dap
    mov ah,0x42
    mov dl,[drive]
    int 0x13
    jc fail
    mov dl,[drive]
    jmp 0:BIOS_S2_ADDR
fail:
    mov si,msg_fail
    call print16
    jmp hang16
%include "bios/print16.inc"
dap:
    db 16,0
    dw BIOS_S2_SECTORS,BIOS_S2_ADDR,0
    dq 1
drive: db 0
msg_banner: db `llm.asm BIOS\r\n`,0
msg_fail: db `stage1 read error\r\n`,0
times 0x1be-($-$$) db 0
; One active type 0x83 partition spanning LBA 1 to the image end.
    db 0x80,0,2,0,0x83,0xfe,0xff,0xff
    dd 1,BIOS_IMG_SECTORS-1
    times 48 db 0
    dw 0xaa55
