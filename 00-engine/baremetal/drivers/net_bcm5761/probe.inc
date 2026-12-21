; Only firmware-enabled BCM5761 memory resources are inspected.
%define BCM5761_ID 0x168114e4
%define BCM5761_MAC_STATUS 0x404
%define BCM5761_LED_CTRL 0x40c

; RBX points to the saved BIOS PCI record and no PCI command bits are changed.
bcm5761_probe:
    mov edi,[rbx]
    xor esi,esi
    call pci_read32
    cmp eax,BCM5761_ID
    jne .invalid
    mov esi,4
    call pci_read32
    cmp eax,-1
    je .invalid
    test al,2
    jz .disabled
    mov esi,0x10
    call pci_read32
    test al,3
    jnz .invalid
    mov ecx,eax
    and eax,-16
    cmp rax,[rbx+8]
    jne .invalid
    test cl,4
    jz .map
    mov esi,0x14
    call pci_read32
    test eax,eax
    jnz .invalid
.map:
    mov rdi,[rbx+8]
    call bcm5761_map
    test rax,rax
    jz .invalid
    mov edx,[rax+BCM5761_MAC_STATUS]
    mov ecx,[rax+BCM5761_LED_CTRL]
    cmp edx,-1
    je .invalid
    cmp ecx,-1
    je .invalid
    push rcx
    push rdx
    say .status
    pop rax
    call hex32
    say .led
    mov eax,[rsp]
    call hex32
    pop rax
    call bcm5761_led_label
    call puts
    jmp nl
.disabled:
    say .off
    ret
.invalid:
    say .bad
    ret
.status: db 'MAC status ',0
.led: db '  LED ',0
.off: db `PCI memory decoding disabled.\r\n`,0
.bad: db `BAR0 unavailable or invalid.\r\n`,0

; LED indicators are advisory and overrides cannot establish carrier.
bcm5761_led_label:
    lea rdi,[.unknown]
    test al,1
    jnz .done
    and eax,0x380
    cmp eax,0x80
    je .gigabit
    cmp eax,0x100
    je .fast
    cmp eax,0x200
    jne .done
    lea rdi,[.speed10]
    ret
.gigabit:
    lea rdi,[.speed1000]
    ret
.fast:
    lea rdi,[.speed100]
.done:
    ret
.speed10: db '  10 Mb/s',0
.speed100: db '  100 Mb/s',0
.speed1000: db '  1000 Mb/s',0
.unknown: db '  Unknown',0
