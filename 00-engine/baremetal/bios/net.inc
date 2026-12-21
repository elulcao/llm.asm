; Polled Ethernet stack for the BIOS payload (BIOS_NET builds only).
%include "net/tcp_layout.inc"
%include "hal/net_ops.inc"
%include "drivers/net_bcm5761/bcm5761.inc"
%include "net/eth_arp.inc"
%include "net/ipv4_icmp.inc"
%include "net/udp_dhcp.inc"
%include "net/tcp.inc"
%include "net/http_openai.inc"

; bios_net_select() picks the first PCI Ethernet function listed in net_pci_id_table.
bios_net_select:
    push rbx
    xor ebx,ebx
    lea rdi,[pci_list]
.next:
    cmp ebx,[pci_count]
    jae .done
    mov eax,[rdi+4]
    call net_match_pci_id
    test rax,rax
    jnz .found
    inc ebx
    add rdi,64
    jmp .next
.found:
    mov [net_pci_record],rdi
.done:
    pop rbx
    ret

; bios_net_start() brings the NIC and stack up once; the main loop then polls through bios_net_tick.
bios_net_start:
    call bios_net_select
    cmp qword [net_pci_record],0
    je .none
    call net_stack_init
    ret
.none:
    say k_net_no_nic
    ret

; bios_net_tick() preserves every register so the console wait loop can call it freely.
bios_net_tick:
    cmp byte [net_up],0
    je .out
    push rax
    push rcx
    push rdx
    push rsi
    push rdi
    push r8
    push r9
    push r10
    push r11
    call net_poll
    pop r11
    pop r10
    pop r9
    pop r8
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rax
.out:
    ret

ui_set_fg:
    ret

; print_dec(rax = unsigned) prints through puts and preserves all registers.
print_dec:
    push rax
    push rcx
    push rdx
    push rdi
    sub rsp,32
    lea rdi,[rsp+31]
    mov byte [rdi],0
    mov ecx,10
.digit:
    xor edx,edx
    div rcx
    add dl,'0'
    dec rdi
    mov [rdi],dl
    test rax,rax
    jnz .digit
    call puts
    add rsp,32
    pop rdi
    pop rdx
    pop rcx
    pop rax
    ret

; print_hex(rax, ecx = nibbles) prints through puts and preserves all registers.
print_hex:
    push rax
    push rcx
    push rdx
    push rdi
    sub rsp,32
    lea rdi,[rsp+31]
    mov byte [rdi],0
.digit:
    mov edx,eax
    and edx,15
    add dl,'0'
    cmp dl,'9'
    jbe .put
    add dl,7
.put:
    dec rdi
    mov [rdi],dl
    shr rax,4
    dec ecx
    jnz .digit
    call puts
    add rsp,32
    pop rdi
    pop rdx
    pop rcx
    pop rax
    ret
