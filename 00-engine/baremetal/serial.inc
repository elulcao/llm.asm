serial_init:
    ; Probe 16550 UART scratch register (0x3ff) so real motherboards without
    ; COM1 do not spin on LSR or flood phantom 0xFF RX bytes.
    mov byte [serial_present],0
    mov dx,0x3ff
    mov al,0xa5
    out dx,al
    in al,dx
    cmp al,0xa5
    jne .no_uart
    mov al,0x5a
    out dx,al
    in al,dx
    cmp al,0x5a
    jne .no_uart
    mov byte [serial_present],1
    mov dx,0x3f9
    xor al,al
    out dx,al
    mov dx,0x3fb
    mov al,0x80
    out dx,al
    mov dx,0x3f8
    mov al,1
    out dx,al
    inc dx
    xor al,al
    out dx,al
    mov dx,0x3fb
    mov al,3
    out dx,al
    mov dx,0x3fa
    mov al,0xc7
    out dx,al
    mov dx,0x3fc
    mov al,0x0b
    out dx,al
.no_uart:
    ret
; Emit preserves all integer registers. The exception path uses UART alone.
emit_serial_only:
    cmp byte [serial_present],0
    je .done
    push rcx
    push rdx
    push rax
    mov ecx,65536
    mov dx,0x3fd
.wait:
    in al,dx
    test al,32
    jnz .send
    dec ecx
    jnz .wait
    jmp .out
.send:
    mov rax,[rsp]
    mov dx,0x3f8
    out dx,al
.out:
    pop rax
    pop rdx
    pop rcx
.done:
    ret
