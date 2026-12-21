; Read-only Pascal probe for the BIOS boot path: PCI scan, command register and BAR0 identity registers.
%include "bios/entry.inc"
%include "bios/platform.inc"

main:
    call serial_init
    call vga_clear
    say k_banner
    call scan_pci
    lea r12,[pci_list]
    mov r13d,[pci_count]
.next:
    test r13d,r13d
    jz .end
    cmp word [r12+4],0x10de
    jne .skip
    cmp byte [r12+59],3
    jne .skip
    call probe_gpu
.skip:
    add r12,64
    dec r13d
    jmp .next
.end:
    say k_done
    jmp halt

; R12 = pci_list record of an NVIDIA display function.
probe_gpu:
    field k_bdf,[r12]
    mov eax,[r12+4]
    field k_id,rax
    mov edi,[r12]
    mov esi,4
    call pci_read32
    movzx ebx,ax
    field k_cmd,rbx
    mov rbp,[r12+8]
    field k_bar0,rbp
    call nl
    test bl,2
    jz .off
    test rbp,rbp
    jz .off
    mov eax,[rbp]
    mov r14d,eax
    field k_boot0,rax
    shr eax,20
    and eax,0x1ff
    field k_chip,rax
    movzx eax,r14b
    field k_step,rax
    mov eax,r14d
    shr eax,24
    and eax,0x1f
    cmp eax,0x13
    sete al
    movzx eax,al
    field k_pascal,rax
    call nl
    mov eax,[rbp+0x100]
    field k_intr,rax
    mov eax,[rbp+0x200]
    field k_enable,rax
    mov eax,[rbp+0x9400]
    field k_time0,rax
    mov eax,[rbp+0x9410]
    field k_time1,rax
    call nl
    mov eax,[rbp+0x100ce0]
    field k_vid,rax
    mov eax,[rbp+0x100cd4]
    field k_wpr,rax
    call nl
    ret
.off:
    say k_off
    ret

k_banner: db `nvprobe BIOS (read-only)\r\n`,0
k_done: db `done\r\n`,0
k_bdf: db `bdf=`,0
k_id: db ` id=`,0
k_cmd: db ` cmd=`,0
k_bar0: db ` BAR0=`,0
k_boot0: db `BOOT_0=`,0
k_chip: db ` chip=`,0
k_step: db ` step=`,0
k_pascal: db ` pascal=`,0
k_intr: db `INTR_0=`,0
k_enable: db ` ENABLE=`,0
k_time0: db ` TIME_0=`,0
k_time1: db ` TIME_1=`,0
k_vid: db `VIDMEM=`,0
k_wpr: db ` WPR=`,0
k_off: db `BAR0 decode off or unassigned, registers not read\r\n`,0

section .bss
draw_enabled: resb 1
section .text
bios_image_end
