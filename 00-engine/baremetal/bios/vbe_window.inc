; EDX is the physical start and EAX is the padded byte length. Carry indicates rejection.
vbe_window:
    mov ecx,[abs BIOS_VBE_BAR1]
    test ecx,ecx
    jnz .primary
    ; A 256 MiB alignment is assumed only without a reported BAR1.
    mov ecx,edx
    and ecx,0x0fffffff
    add ecx,eax
    jc .reject
    cmp ecx,GP10X_VR_CTRL_BASE
    ja .reject
    xor eax,eax
    ret
.primary:
    mov ecx,edx
    sub ecx,[abs BIOS_VBE_BAR1]
    jc .secondary
    add ecx,eax
    jc .secondary
    cmp ecx,GP10X_VR_CTRL_BASE
    ja .secondary
    mov al,1
    clc
    ret
.secondary:
    cmp dword [abs BIOS_VBE_BAR3],0
    je .reject
    sub edx,[abs BIOS_VBE_BAR3]
    jc .reject
    add edx,eax
    jc .reject
    cmp edx,GP10X_VR_CTRL_BASE
    ja .reject
    call vbe_size_bar3
    cmp edx,[abs BIOS_VBE_BAR3_SIZE]
    ja .reject
    mov al,3
    clc
    ret
.reject:
    stc
    ret
