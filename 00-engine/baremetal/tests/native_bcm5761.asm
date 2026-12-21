; Exercise the production BCM5761 receive and send paths against RAM-backed MMIO and a hand-built status block.
; Exits 0 on success, else the line number of the failing check.
bits 64
default rel
global _start

%macro reserve_align 1
    alignb %1
%endmacro

%include "hal/net_layout.inc"

section .text
%include "drivers/net_bcm5761/bcm5761.inc"

%macro require 1
    %1 %%ok
    mov edi,__LINE__
    mov eax,60
    syscall
%%ok:
%endmacro

_start:
    cld
    lea rax,[mmio]
    mov [net_mmio],rax

    ; Two frames across the return ring end: slot 511 is good, slot 0 carries an error and is dropped.
    mov dword [bcm_ret_cons],BCM_RING_ENT - 1
    mov dword [bcm_std_prod],BCM_RING_ENT - 1
    mov word [bcm_status+BCM_STATUS_RET_PROD],1
    lea r8,[bcm_ret_ring+(BCM_RING_ENT - 1) * 32]
    mov dword [r8+8],64                          ; length including the FCS
    mov dword [r8+12],BCM_RXD_END
    mov dword [r8+28],BCM_OPAQUE_STD | 7         ; standard slot 7
    lea rax,[rxbuf]
    mov [bcm_std_ring+7*32+4],eax
    mov byte [rxbuf],0xa5
    mov byte [rxbuf+59],0x5a
    lea rdi,[frame]
    mov esi,64
    call bcm5761_rx_poll
    cmp eax,60
    require je
    cmp byte [frame],0xa5
    require je
    cmp byte [frame+59],0x5a
    require je
    cmp dword [bcm_ret_cons],0
    require je
    cmp dword [bcm_std_prod],0
    require je
    cmp dword [mmio+BCM_MBX_RET_CONS],0
    require je
    cmp dword [mmio+BCM_MBX_STD_PROD],0
    require je
    lea rax,[rxbuf]
    cmp [bcm_std_ring+(BCM_RING_ENT - 1)*32+4],eax   ; consumed buffer is reposted at the old producer
    require je
    cmp dword [bcm_std_ring+(BCM_RING_ENT - 1)*32+28],BCM_OPAQUE_STD | (BCM_RING_ENT - 1)
    require je
    cmp qword [net_rx_pkts],1
    require je

    mov word [bcm_status+BCM_STATUS_RET_PROD],1
    mov dword [bcm_ret_ring+8],64
    mov dword [bcm_ret_ring+12],BCM_RXD_END | BCM_RXD_ERROR
    mov dword [bcm_ret_ring+28],BCM_OPAQUE_STD | 9
    lea rax,[rxbuf]
    mov [bcm_std_ring+9*32+4],eax
    lea rdi,[frame]
    mov esi,64
    call bcm5761_rx_poll
    test eax,eax
    require jz
    cmp dword [bcm_ret_cons],1
    require je
    cmp dword [bcm_std_prod],1
    require je
    cmp dword [mmio+BCM_MBX_RET_CONS],1
    require je
    cmp qword [net_rx_pkts],1
    require je

    ; A capacity smaller than the frame is dropped, never truncated.
    mov word [bcm_status+BCM_STATUS_RET_PROD],2
    mov dword [bcm_ret_ring+32+8],64
    mov dword [bcm_ret_ring+32+12],BCM_RXD_END
    mov dword [bcm_ret_ring+32+28],BCM_OPAQUE_STD | 9
    lea rdi,[frame]
    mov esi,32
    call bcm5761_rx_poll
    test eax,eax
    require jz
    cmp dword [bcm_ret_cons],2
    require je

    ; Send: the descriptor index wraps at 512 while the buffer index wraps at the transmit buffer count.
    mov dword [bcm_tx_prod],BCM_RING_ENT - 1
    mov word [bcm_status+BCM_STATUS_TX_CONS],BCM_RING_ENT - 2
    lea rax,[net_tx_bufs+((BCM_RING_ENT - 1) & NET_TX_DESC_MASK) * NET_PKT_BUF_STRIDE]
    mov byte [rax+59],0xff
    mov byte [frame],0x11
    lea rdi,[frame]
    mov esi,42
    call bcm5761_tx_send
    cmp eax,1
    require je
    lea rax,[net_tx_bufs+((BCM_RING_ENT - 1) & NET_TX_DESC_MASK) * NET_PKT_BUF_STRIDE]
    cmp byte [rax],0x11
    require je
    cmp byte [rax+59],0                          ; short frames are zero padded to 60
    require je
    cmp [bcm_send_ring+(BCM_RING_ENT - 1)*16+4],eax
    require je
    cmp dword [bcm_send_ring+(BCM_RING_ENT - 1)*16+8],(60 << 16) | BCM_TXD_END
    require je
    cmp dword [bcm_tx_prod],0
    require je
    cmp dword [mmio+BCM_MBX_TX_PROD],0
    require je
    cmp qword [net_tx_pkts],1
    require je

    lea rdi,[frame]
    mov esi,100
    call bcm5761_tx_send
    cmp eax,1
    require je
    cmp dword [bcm_send_ring+8],(100 << 16) | BCM_TXD_END
    require je
    cmp dword [bcm_tx_prod],1
    require je

    ; Thirty-one frames in flight is the limit: the ring is full for the next send.
    mov word [bcm_status+BCM_STATUS_TX_CONS],BCM_RING_ENT - 31
    lea rdi,[frame]
    mov esi,60
    call bcm5761_tx_send
    test eax,eax
    require jz
    cmp dword [bcm_tx_prod],1
    require je
    lea rdi,[frame]
    mov esi,13
    call bcm5761_tx_send                         ; below the Ethernet header
    test eax,eax
    require jz

    xor edi,edi
    mov eax,60
    syscall

udelay:
    ret
puts:
    ret
pci_read32:
    mov eax,-1
    ret
pci_write32:
    ret

section .bss
net_mmio:       resq 1
net_pci_record: resq 1
net_rx_pkts:    resq 1
net_tx_pkts:    resq 1
net_rx_cur:     resd 1
net_tx_cur:     resd 1
net_link_raw:   resd 3
net_mac:        resb 8
frame:          resb 128
rxbuf:          resb 64
alignb 4096
mmio:           resb 0x10000
net_rx_bufs:    resb NET_RX_DESC_CNT * NET_PKT_BUF_STRIDE
net_tx_bufs:    resb NET_TX_DESC_CNT * NET_PKT_BUF_STRIDE
