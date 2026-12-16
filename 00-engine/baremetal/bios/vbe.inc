; Scratch space above stage 2 is available until the long mode handoff.
%define VBE_CTRL 0xa000
%define VBE_MODE 0xa200
vbe_select:
    xor ax,ax
    mov es,ax
    mov dword [BIOS_VIDEO],0
    mov byte [BIOS_VIDEO+10],0
    test byte [0x417],3
    jnz .out
    ; The framebuffer offset is relative to the GP106 BAR1 base when present.
    mov ax,0xb102
    mov cx,0x1c03
    mov dx,0x10de
    xor si,si
    stc
    int 0x1a
    jnc .bar
    cmp ah,0x86
    jne .controller
    mov byte [.other_display],1
    jmp .controller
.bar:
    mov ax,0xb10a
    mov di,0x14
    int 0x1a
    jc .controller
    and ecx,0xfffffff0
    mov [.bar1],ecx
.controller:
    mov byte [BIOS_VIDEO+10],1
    xor ax,ax
    mov es,ax
    mov di,VBE_CTRL
    mov dword [di],'VBE2'
    mov ax,0x4f00
    int 0x10
    cmp ax,0x004f
    jne .out
    cmp dword [VBE_CTRL],'VESA'
    jne .out
    mov byte [BIOS_VIDEO+10],2
    mov si,[VBE_CTRL+14]
    mov bp,512
.next:
    mov fs,[VBE_CTRL+16]
    mov cx,[fs:si]
    add si,2
    cmp cx,0xffff
    je .set
    push si
    push bp
    ; Optional linear fields are zeroed for firmware returning shorter records.
    cld
    xor ax,ax
    mov es,ax
    mov di,VBE_MODE
    push cx
    mov cx,128
    rep stosw
    pop cx
    push cx
    mov di,VBE_MODE
    mov ax,0x4f01
    int 0x10
    pop cx
    pop bp
    pop si
    cmp ax,0x004f
    jne .skip
    mov di,VBE_MODE
    mov ax,[di]
    and ax,0x99
    cmp ax,0x99
    jne .skip
    cmp byte [di+25],32
    jne .skip
    cmp byte [di+27],6
    jne .skip
    or byte [BIOS_VIDEO+10],4
    mov ax,[di+18]
    cmp ax,800
    jb .skip
    cmp ax,1280
    ja .skip
    mov dx,[di+20]
    cmp dx,600
    jb .skip
    cmp dx,800
    ja .skip
    or byte [BIOS_VIDEO+10],8
    mov bx,31
    cmp word [VBE_CTRL+4],0x300
    jb .layout
    cmp word [di+50],0
    je .layout
    mov bx,54
.layout:
    cmp dword [bx+di],0x08081008
    jne .skip
    cmp word [bx+di+4],8
    jne .skip
    cmp bx,54
    mov bx,[di+16]
    jne .pitch
    mov bx,[di+50]
.pitch:
    test bx,3
    jnz .skip
    shr bx,2
    cmp bx,ax
    jb .skip
    cmp bx,4096
    ja .skip
    or byte [BIOS_VIDEO+10],16
    cmp dword [di+40],0x40000000
    jb .skip
    cmp dword [di+40],0xff000000
    ja .skip
    ; The scanout must fit below the Pascal control pages in the BAR1 aperture.
    cmp byte [.other_display],0
    jne .score
    mov edx,[di+40]
    cmp dword [.bar1],0
    je .legacy
    sub edx,[.bar1]
    jmp .check
.legacy:
    ; A 256 MiB aperture is assumed only without PCI BIOS configuration access.
    and edx,0x0fffffff
.check:
    cmp edx,0x01000000
    ja .skip
.score:
    movzx edx,word [di+20]
    movzx eax,ax
    imul edx,eax
    cmp edx,[.area]
    jbe .skip
    mov [.area],edx
    mov [.mode],cx
    mov [BIOS_VIDEO+4],ax
    mov ax,[di+20]
    mov [BIOS_VIDEO+6],ax
    mov [BIOS_VIDEO+8],bx
    mov eax,[di+40]
    mov [BIOS_VIDEO],eax
.skip:
    dec bp
    jnz .next
.set:
    mov bx,[.mode]
    test bx,bx
    jz .out
    mov byte [BIOS_VIDEO+10],32
    or bx,0x4000
    mov ax,0x4f02
    int 0x10
    cmp ax,0x004f
    je .out
    mov dword [BIOS_VIDEO],0
    mov ax,3
    int 0x10
.out:
    cmp dword [BIOS_VIDEO],0
    jne .done
    ; The text dashboard draws its own cursor inside the chat pane.
    mov ax,0x0100
    mov cx,0x2000
    int 0x10
.done:
    cld
    ret
.mode: dw 0
.area: dd 0
.bar1: dd 0
.other_display: db 0
