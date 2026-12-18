; Real-mode BIOS teletype output of the NUL-terminated string at DS:SI.
print16:
    mov bx,7
.next:
    lodsb
    test al,al
    jz .done
    mov ah,0x0e
    int 0x10
    jmp .next
.done:
    ret
hang16:
    cli
.halt:
    hlt
    jmp .halt
