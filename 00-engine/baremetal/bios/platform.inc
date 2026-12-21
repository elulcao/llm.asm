; BIOS platform layer: VGA text plus COM1 console and PCI configuration mechanism 1.
%include "serial.inc"

%macro say 1
    lea rdi,[rel %1]
    call puts
%endmacro
%macro field 2
    say %1
    mov rax,%2
    call hex
%endmacro

; Emit preserves all integer registers; CR and LF move the VGA cursor, other controls are dropped.
emit:
    call emit_serial_only
%ifdef QWEN_BYTES
    cmp byte [ui_active],0
    je .vga
    cmp byte [ui_quiet],0
    jne .done_ui
    UI_CALL ui_emit
.done_ui:
    ret
.vga:
%endif
    push rax
    push rcx
    push rdx
    movzx ecx,word [vga_pos]
    cmp al,10
    je .lf
    cmp al,13
    je .cr
    cmp al,32
    jb .done
    mov ah,7
    mov [0xb8000+rcx*2],ax
    inc ecx
    jmp .scroll
.cr:
    mov eax,ecx
    xor edx,edx
    mov ecx,80
    div ecx
    imul ecx,eax,80
    jmp .store
.lf:
    add ecx,80
.scroll:
    cmp ecx,2000
    jb .store
    sub ecx,80
    push rcx
    push rsi
    push rdi
    mov edi,0xb8000
    mov esi,0xb8000+160
    mov ecx,24*160/8
    rep movsq
    mov ecx,160/8
    mov rax,0x0720072007200720
    rep stosq
    pop rdi
    pop rsi
    pop rcx
.store:
    mov [vga_pos],cx
.done:
    pop rdx
    pop rcx
    pop rax
    ret

vga_clear:
%ifdef QWEN_BYTES
    call ui_init
    cmp qword [fb],0
    jne .ready
%endif
    mov edi,0xb8000
    mov ecx,2000*2/8
    mov rax,0x0720072007200720
    rep stosq
    mov word [vga_pos],0
.ready:
    ret

puts:
    push rdi
.loop:
    mov al,[rdi]
    inc rdi
    test al,al
    jz .done
    call emit
    jmp .loop
.done:
    pop rdi
    ret

nl:
    mov al,13
    call emit
    mov al,10
    jmp emit

hex16:
    push rcx
    shl rax,48
    mov ecx,4
    jmp hex_digits
hex32:
    push rcx
    shl rax,32
    mov ecx,8
    jmp hex_digits
hex:
    push rcx
    mov ecx,16
hex_digits:
    push rbx
    mov rbx,rax
.digit:
    rol rbx,4
    mov eax,ebx
    and eax,15
    add al,'0'
    cmp al,'9'
    jbe .emit
    add al,7
.emit:
    call emit
    loop .digit
    pop rbx
    pop rcx
    ret

fail:
    push rax
    say k_fail
    pop rax
    call hex
    call nl
halt:
    cli
    hlt
    jmp halt

; Selects the config dword at EDI = bus<<8|dev<<3|fn, ESI = offset; clobbers EAX and EDX.
pci_cfg_select:
    mov eax,edi
    shl eax,8
    mov edx,esi
    and edx,0xfc
    or eax,edx
    or eax,0x80000000
    mov dx,0xcf8
    out dx,eax
    mov dx,0xcfc
    ret
pci_read32:
    call pci_cfg_select
    in eax,dx
    ret

; Fills pci_list with 64 byte records: +0 bdf, +4 id, +8 six BAR bases, +56 class dword, +60 header type.
scan_pci:
    push rbx
    push rbp
    push r12
    push r13
    push r14
    push r15
    xor r12d,r12d
    lea r13,[pci_list]
    mov dword [pci_count],0
.dev:
    xor r14d,r14d
.fn:
    lea edi,[r12+r14]
    xor esi,esi
    call pci_read32
    cmp ax,-1
    je .absent
    mov ebx,eax
    mov esi,8
    call pci_read32
    mov ebp,eax
    mov esi,12
    call pci_read32
    shr eax,16
    movzx r15d,al
    cmp dword [pci_count],512
    jae .after
    mov [r13],edi
    mov [r13+4],ebx
    mov [r13+56],ebp
    mov [r13+60],r15d
    mov r9d,6
    and eax,0x7f
    jz .bars
    xor r9d,r9d
    cmp eax,1
    jne .bars
    mov r9d,2
.bars:
    xor ecx,ecx
.bar:
    cmp ecx,r9d
    jae .recorded
    lea esi,[0x10+rcx*4]
    call pci_read32
    test al,1
    jnz .io
    mov r8d,eax
    and r8d,0xfffffff0
    and eax,6
    cmp eax,4
    jne .store
    lea esi,[0x14+rcx*4]
    call pci_read32
    shl rax,32
    or r8,rax
    mov [r13+8+rcx*8],r8
    add ecx,2
    jmp .bar
.io:
    and eax,0xfffffffc
    mov r8d,eax
.store:
    mov [r13+8+rcx*8],r8
    inc ecx
    jmp .bar
.recorded:
    add r13,64
    inc dword [pci_count]
.after:
    test r14d,r14d
    jnz .next_fn
    test r15b,0x80
    jz .next_dev
    jmp .next_fn
.absent:
    test r14d,r14d
    jz .next_dev
.next_fn:
    inc r14d
    cmp r14d,8
    jb .fn
.next_dev:
    add r12d,8
    cmp r12d,0x10000
    jb .dev
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbp
    pop rbx
    ret

k_fail: db `BIOS ERROR `,0

section .bss
pci_count: resd 1
vga_pos: resw 1
serial_present: resb 1
resb (16 - ($-$$) % 16) % 16
pci_list: resb 512*64
section .text
