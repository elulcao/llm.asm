%include "drivers/nvidia_gp10x/gp10x_regs.inc"
; Scratch space above stage 2 is available until the long mode handoff.
%define VBE_CTRL 0xa000
%define VBE_MODE 0xa200
vbe_select:
    xor ax,ax
    mov es,ax
    mov dword [BIOS_VIDEO],0
    mov byte [BIOS_VIDEO+10],0
    mov dword [BIOS_VBE_CANDIDATE],0
    mov dword [BIOS_VBE_BAR1],0
    mov dword [BIOS_VBE_BAR3],0
    mov dword [BIOS_VBE_BAR3_SIZE],0
    mov byte [BIOS_VBE_WINDOW],0
    test byte [0x417],3
    jnz .out
    ; Both GP106 apertures are mapped by gp10x_bar_init.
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
    mov [.bdf],bx
    mov ax,0xb10a
    mov di,0x14
    int 0x1a
    jc .controller
    and ecx,0xfffffff0
    mov [BIOS_VBE_BAR1],ecx
    mov bx,[.bdf]
    mov ax,0xb10a
    mov di,0x1c
    int 0x1a
    jc .controller
    mov eax,ecx
    and eax,7
    cmp eax,4
    jne .controller
    and ecx,-16
    mov [BIOS_VBE_BAR3],ecx
    mov bx,[.bdf]
    mov ax,0xb10a
    mov di,0x20
    int 0x1a
    jc .no_bar3
    test ecx,ecx
    jz .controller
.no_bar3:
    mov dword [BIOS_VBE_BAR3],0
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
    mov edx,[di+40]
    mov [BIOS_VBE_CANDIDATE],edx
    cmp edx,0x40000000
    jb .skip
    cmp edx,0xff000000
    ja .skip
    mov byte [.window],0
    cmp byte [.other_display],0
    jne .score
    ; The pitch includes row padding and is stored in pixels.
    movzx eax,bx
    shl eax,2
    push ecx
    movzx ecx,word [di+20]
    imul eax,ecx
    call vbe_window
    pop ecx
    jc .skip
    mov [.window],al
.score:
    movzx edx,word [di+20]
    movzx eax,word [di+18]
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
    mov al,[.window]
    mov [BIOS_VBE_WINDOW],al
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
.bdf: dw 0
.window: db 0
.mode: dw 0
.area: dd 0
.other_display: db 0

%include "bios/vbe_window.inc"

; The BAR3 size mask is read with memory decoding disabled and interrupts masked.
vbe_size_bar3:
    cmp byte [.probed],0
    jne .done
    mov byte [.probed],1
    pushfd
    cli
    pushad
    mov dx,0xcf8
    in eax,dx
    push eax
    movzx ebx,word [vbe_select.bdf]
    shl ebx,8
    or ebx,0x80000000
    mov eax,ebx
    out dx,eax
    mov dx,0xcfc
    in eax,dx
    cmp eax,0x1c0310de
    jne .restore
    mov dx,0xcf8
    lea eax,[ebx+0x1c]
    out dx,eax
    mov dx,0xcfc
    in eax,dx
    mov esi,eax
    and eax,-16
    cmp eax,[BIOS_VBE_BAR3]
    jne .restore
    mov dx,0xcf8
    lea eax,[ebx+4]
    out dx,eax
    mov dx,0xcfc
    in ax,dx
    test al,2
    jz .restore
    mov di,ax
    and al,0xfd
    out dx,ax
    in ax,dx
    xor ecx,ecx
    test al,2
    jnz .restore_command
    mov dx,0xcf8
    lea eax,[ebx+0x1c]
    out dx,eax
    mov dx,0xcfc
    mov eax,-1
    out dx,eax
    in eax,dx
    mov ecx,eax
    mov eax,esi
    out dx,eax
.restore_command:
    mov dx,0xcf8
    lea eax,[ebx+4]
    out dx,eax
    mov dx,0xcfc
    mov ax,di
    out dx,ax
    and ecx,-16
    neg ecx
    jz .restore
    lea eax,[ecx-1]
    test eax,ecx
    jnz .restore
    test eax,[BIOS_VBE_BAR3]
    jnz .restore
    mov [BIOS_VBE_BAR3_SIZE],ecx
.restore:
    mov dx,0xcf8
    pop eax
    out dx,eax
    popad
    popfd
.done:
    ret
.probed: db 0
