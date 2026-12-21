; Broadcom BCM5761 (14e4:1681), polled Gigabit Ethernet on PCIe BAR0 (64 KiB), legacy BIOS image only.
; Register offsets, ring layouts and the reset order follow Linux drivers/net/ethernet/broadcom/tg3.c and tg3.h
; (GPL-2.0 reference for facts only, no code copied). Requires udelay (EDI = microseconds) and pci_read32/pci_write32.
%define BCM_PCI_MISC_HOST   0x68
%define BCM_PCI_STATE       0x70
%define BCM_MISC_HOST_VAL   0x9a            ; MASK_PCI_INT | WORD_SWAP | INDIR_ACCESS | PCISTATE_RW
%define BCM_PCISTATE_VAL    0x60            ; ROM_ENABLE | ROM_RETRY
%define BCM_MEM_WIN_BASE    0x7c
%define BCM_MEM_WIN_DATA    0x84
%define BCM_MAC_MODE        0x400
%define BCM_MAC_STATUS      0x404
%define BCM_MAC_ADDR_0      0x410
%define BCM_MAC_BACKOFF     0x438
%define BCM_MAC_MTU         0x43c
%define BCM_MAC_MI_COM      0x44c
%define BCM_MAC_MI_MODE     0x454
%define BCM_MAC_TX_MODE     0x45c
%define BCM_MAC_TX_LENGTHS  0x464
%define BCM_MAC_RX_MODE     0x468
%define BCM_MAC_HASH_0      0x470
%define BCM_MAC_RULE_CFG    0x500
%define BCM_MBX_INT0        0x204           ; low word of the 64-bit mailbox
%define BCM_MBX_STD_PROD    0x26c
%define BCM_MBX_RET_CONS    0x284
%define BCM_MBX_TX_PROD     0x304
%define BCM_SNDDATAI_MODE   0xc00
%define BCM_SNDBDS_MODE     0x1400
%define BCM_SNDBDI_MODE     0x1800
%define BCM_SNDDATAC_MODE   0x1000
%define BCM_SNDBDC_MODE     0x1c00
%define BCM_RCVLPC_MODE     0x2000
%define BCM_RCVLPC_CONFIG   0x2010
%define BCM_RCVLPC_STATSCTL 0x2014
%define BCM_RCVDBDI_MODE    0x2400
%define BCM_RCVDBDI_STD_BD  0x2450
%define BCM_RCVDCC_MODE     0x2800
%define BCM_RCVBDI_MODE     0x2c00
%define BCM_RCVBDI_STD_THR  0x2c18
%define BCM_RCVCC_MODE      0x3000
%define BCM_HOSTCC_MODE     0x3c00
%define BCM_HOSTCC_RXTICKS  0x3c08
%define BCM_HOSTCC_TXTICKS  0x3c0c
%define BCM_HOSTCC_RXMAXF   0x3c10
%define BCM_HOSTCC_TXMAXF   0x3c14
%define BCM_HOSTCC_STATUS   0x3c38
%define BCM_MEMARB_MODE     0x4000
%define BCM_BUFMGR_MODE     0x4400
%define BCM_BUFMGR_RDMA_LOW 0x4410
%define BCM_BUFMGR_RX_LOW   0x4414
%define BCM_BUFMGR_HIGH     0x4418
%define BCM_BUFMGR_DMA_LOW  0x4434
%define BCM_BUFMGR_DMA_HIGH 0x4438
%define BCM_RDMAC_MODE      0x4800
%define BCM_RDMA_RSRVCTRL   0x4900
%define BCM_WDMAC_MODE      0x4c00
%define BCM_FTQ_RESET       0x5c00
%define BCM_GRC_MODE        0x6800
%define BCM_GRC_MISC_CFG    0x6804
%define BCM_GRC_LOCAL_CTRL  0x6808
%define BCM_LCLCTRL_GPIO    0x0001f800      ; GPIO OE0-2 and OUTPUT0-2, owned by boot code on a LOM
%define BCM_LCLCTRL_BASE    0x01000018      ; AUTO_SEEPROM | INT_ON_ATTN | GPIO_UART_SEL (5761 debug UART off)
%define BCM_NVRAM_CMD       0x7000
%define BCM_NVRAM_ADDR      0x700c
%define BCM_NVRAM_RDDATA    0x7010
%define BCM_NVRAM_SWARB     0x7020
%define BCM_NVRAM_ACCESS    0x7024
%define BCM_PCIE_MISC_7C00  0x7c00

%define BCM_SRAM_SEND_RCB   0x100
%define BCM_SRAM_RET_RCB    0x200
%define BCM_SRAM_FW_MBOX    0xb50
%define BCM_SRAM_MAC_HIGH   0xc14
%define BCM_SRAM_RX_BD      0x6000
%define BCM_FW_MAGIC        0x4B657654

%define BCM_MI_WRITE        0x04000000
%define BCM_MI_READ         0x08000000
%define BCM_MI_FAILED       0x10000000
%define BCM_MI_BUSY         0x20000000
%define BCM_PHY_ADDR        (1 << 21)
%define BCM_MODE_HALF       0x2
%define BCM_MODE_MII        0x4
%define BCM_MODE_GMII       0x8
%define BCM_MODE_STATS      0x00e0d800      ; TXSTAT/RXSTAT enable+clear, TDE, RDE, FHDE
%define BCM_MODE_STATS_RUN  0x00e04800      ; same enables without the one-shot clear bits

%define BCM_RING_ENT        512
%define BCM_RING_MASK       (BCM_RING_ENT - 1)
%define BCM_RX_BUF_LEN      1536
%define BCM_RXD_END         0x0004
%define BCM_RXD_ERROR       0x0400
%define BCM_OPAQUE_STD      0x00010000
%define BCM_TXD_END         0x0004
%define BCM_STATUS_RET_PROD 0x10            ; idx[0].rx_producer
%define BCM_STATUS_TX_CONS  0x12            ; idx[0].tx_consumer
%define BCM_FCS_SIZE        4

section .bss
reserve_align 4096
bcm_std_ring:   resb BCM_RING_ENT * 32     ; 16 KiB, 32-byte RX descriptors
bcm_ret_ring:   resb BCM_RING_ENT * 32     ; 16 KiB
bcm_send_ring:  resb BCM_RING_ENT * 16     ; 8 KiB, 16-byte TX descriptors
reserve_align 64
bcm_status:     resb 0x50
reserve_align 8
bcm_std_prod:   resd 1
bcm_ret_cons:   resd 1
bcm_tx_prod:    resd 1
bcm_mac_mode:   resd 1
section .text

; EDI = SRAM offset -> EAX = word through the memory window (window left at zero).
bcm5761_sram_rd:
    mov rax,[net_mmio]
    mov [rax+BCM_MEM_WIN_BASE],edi
    mov eax,[rax+BCM_MEM_WIN_DATA]
    mov r11,[net_mmio]
    mov dword [r11+BCM_MEM_WIN_BASE],0
    ret

; EDI = SRAM offset, ESI = value.
bcm5761_sram_wr:
    mov r11,[net_mmio]
    mov [r11+BCM_MEM_WIN_BASE],edi
    mov [r11+BCM_MEM_WIN_DATA],esi
    mov dword [r11+BCM_MEM_WIN_BASE],0
    ret

; EDI = PHY register -> EAX = value, or -1 on failure. Clobbers ECX, R11.
bcm5761_mdio_rd:
    mov r11,[net_mmio]
    mov eax,edi
    shl eax,16
    or eax,BCM_PHY_ADDR | BCM_MI_READ | BCM_MI_BUSY
    mov [r11+BCM_MAC_MI_COM],eax
    mov ecx,20000
.wait:
    pause
    mov eax,[r11+BCM_MAC_MI_COM]
    test eax,BCM_MI_BUSY
    jz .done
    dec ecx
    jnz .wait
    mov eax,-1
    ret
.done:
    test eax,BCM_MI_FAILED
    jnz .fail
    movzx eax,ax
    ret
.fail:
    mov eax,-1
    ret

; EDI = PHY register, ESI = value -> EAX = 0 done, -1 timeout. Clobbers ECX, R11.
bcm5761_mdio_wr:
    mov r11,[net_mmio]
    mov eax,edi
    shl eax,16
    movzx ecx,si
    or eax,ecx
    or eax,BCM_PHY_ADDR | BCM_MI_WRITE | BCM_MI_BUSY
    mov [r11+BCM_MAC_MI_COM],eax
    mov ecx,20000
.wait:
    pause
    test dword [r11+BCM_MAC_MI_COM],BCM_MI_BUSY
    jz .done
    dec ecx
    jnz .wait
    mov eax,-1
    ret
.done:
    xor eax,eax
    ret

; EDI = NVRAM byte offset -> EAX = register word, or 0 on any timeout; arbitration is released on exit.
bcm5761_nvram_rd:
    mov r11,[net_mmio]
    mov dword [r11+BCM_NVRAM_SWARB],2
    mov ecx,200000
.gnt:
    test dword [r11+BCM_NVRAM_SWARB],0x200
    jnz .got
    pause
    dec ecx
    jnz .gnt
    xor eax,eax
    ret
.got:
    or dword [r11+BCM_NVRAM_ACCESS],1
    mov [r11+BCM_NVRAM_ADDR],edi
    mov dword [r11+BCM_NVRAM_CMD],0x10 | 0x80 | 0x100 | 0x8   ; GO | FIRST | LAST | DONE, read
    mov ecx,200000
.cmd:
    test dword [r11+BCM_NVRAM_CMD],0x8
    jnz .done
    pause
    dec ecx
    jnz .cmd
    xor eax,eax
    jmp .rel
.done:
    mov eax,[r11+BCM_NVRAM_RDDATA]
.rel:
    and dword [r11+BCM_NVRAM_ACCESS],~1
    mov dword [r11+BCM_NVRAM_SWARB],0x20
    ret

; Station address in tg3 order: SRAM mailbox (signature 0x484b), NVRAM word 0x7c/0x80, MAC_ADDR_0. EAX = 1 when stored.
bcm5761_read_mac:
    push rbx
    mov rbx,[net_mmio]
    mov edi,BCM_SRAM_MAC_HIGH
    call bcm5761_sram_rd
    mov ecx,eax
    shr ecx,16
    cmp ecx,0x484b
    jne .nvram
    mov edi,BCM_SRAM_MAC_HIGH + 4
    call bcm5761_sram_rd
    mov edx,eax
    mov edi,BCM_SRAM_MAC_HIGH
    call bcm5761_sram_rd
    call .store
    test eax,eax
    jnz .out
.nvram:
    mov edi,0x7c
    call bcm5761_nvram_rd
    mov r8d,eax
    mov edi,0x80
    call bcm5761_nvram_rd
    mov edx,eax
    mov eax,r8d
    call .store
    test eax,eax
    jnz .out
    mov rbx,[net_mmio]
    mov edx,[rbx+BCM_MAC_ADDR_0+4]
    mov eax,[rbx+BCM_MAC_ADDR_0]
    call .store
.out:
    pop rbx
    ret
; EAX = high word (m0:m1 in bits 15..0), EDX = low dword (m2..m5 big-endian).
.store:
    mov [net_mac+1],al
    mov [net_mac],ah
    bswap edx
    mov [net_mac+2],edx
    xor eax,eax
    test byte [net_mac],1               ; multicast bit is never a station address
    jnz .store_end
    test edx,edx                        ; an OUI with a zero NIC half is a partial read
    jz .store_end
    mov eax,1
.store_end:
    ret

; EDI = destination, ECX = byte count: zero fill.
bcm5761_zero:
    xor eax,eax
    rep stosb
    ret

bcm5761_init:
    push rbx
    push r12
    push r13
    push r14
    mov rbx,[net_mmio]
    mov r12,[net_pci_record]
    mov r12d,[r12]                      ; bdf

    mov edi,r12d
    mov esi,BCM_PCI_MISC_HOST
    mov r8d,BCM_MISC_HOST_VAL
    call pci_write32
    call bcm5761_read_mac
    mov r14d,eax                        ; 1 = address already known

    ; Reset, then restore the PCI command word.
    mov edi,r12d
    mov esi,4
    call pci_read32
    movzx r13d,ax
    mov edi,BCM_SRAM_FW_MBOX
    mov esi,BCM_FW_MAGIC
    call bcm5761_sram_wr
    mov dword [rbx+BCM_NVRAM_SWARB],2    ; REQ_SET1, best effort grant wait
    mov r8d,2000
.nv:
    test dword [rbx+BCM_NVRAM_SWARB],0x200
    jnz .nv_ok
    mov edi,20
    call udelay
    dec r8d
    jnz .nv
.nv_ok:
    mov dword [rbx+BCM_GRC_MISC_CFG],1 << 29
    mov dword [rbx+BCM_GRC_MISC_CFG],1 | (1 << 29)   ; CORECLK_RESET, PCIe
    mov edi,1000
    call udelay
    mov r8d,10000
.ready:
    mov edi,r12d
    xor esi,esi
    call pci_read32
    cmp eax,-1
    jne .back
    mov edi,100
    call udelay
    dec r8d
    jnz .ready
    jmp .reset_fail
.back:
    mov edi,r12d
    mov esi,BCM_PCI_MISC_HOST
    mov r8d,BCM_MISC_HOST_VAL
    call pci_write32
    mov edi,r12d
    mov esi,BCM_PCI_STATE
    mov r8d,BCM_PCISTATE_VAL
    call pci_write32
    mov edi,r12d
    mov esi,4
    mov r8d,r13d
    or r8d,4                            ; bus master on, core reset dropped the firmware rings
    call pci_write32
    or dword [rbx+BCM_MEMARB_MODE],2
    mov r8d,100000                      ; bootcode answers with ~magic; absence is not fatal
.fw:
    mov edi,BCM_SRAM_FW_MBOX
    call bcm5761_sram_rd
    cmp eax,~BCM_FW_MAGIC & 0xffffffff
    je .fw_ok
    mov edi,10
    call udelay
    dec r8d
    jnz .fw
.fw_ok:
    mov dword [rbx+BCM_GRC_MODE],0x04000000 | 0x00100000 | 0x00020000 | 0x00010000 | 0x34   ; WSWAP/BSWAP data and WSWAP nonframe as tg3 on little endian
    mov dword [rbx+BCM_MAC_MODE],0
    mov edi,40
    call udelay
    ; LOM invariant (tg3 !IS_NIC): GPIO state set by boot code is preserved, no aux power frob without ASF, APE or WOL.
    mov eax,[rbx+BCM_GRC_LOCAL_CTRL]
    and eax,BCM_LCLCTRL_GPIO
    or eax,BCM_LCLCTRL_BASE
    mov [rbx+BCM_GRC_LOCAL_CTRL],eax
    mov edi,100
    call udelay
    or dword [rbx+BCM_PCIE_MISC_7C00],1 << 25
    mov dword [rbx+BCM_MAC_MI_MODE],0x8000   ; CPMU variant: 500 kHz clock, autopoll off
    mov edi,80
    call udelay
    test r14d,r14d
    jnz .mac_known
    call bcm5761_read_mac
    test eax,eax
    jz .mac_fail
.mac_known:

    ; Core clock prescaler and buffer manager.
    mov eax,[rbx+BCM_GRC_MISC_CFG]
    and eax,~0xfe
    or eax,65 << 1
    mov [rbx+BCM_GRC_MISC_CFG],eax
    mov dword [rbx+BCM_BUFMGR_RDMA_LOW],0
    mov dword [rbx+BCM_BUFMGR_RX_LOW],0x10
    mov dword [rbx+BCM_BUFMGR_HIGH],0x60
    mov dword [rbx+BCM_BUFMGR_DMA_LOW],5
    mov dword [rbx+BCM_BUFMGR_DMA_HIGH],0xa
    mov dword [rbx+BCM_BUFMGR_MODE],6
    mov r8d,2000
.bufmgr:
    test dword [rbx+BCM_BUFMGR_MODE],2
    jnz .bufmgr_ok
    mov edi,10
    call udelay
    dec r8d
    jnz .bufmgr
    jmp .reset_fail
.bufmgr_ok:
    mov dword [rbx+BCM_FTQ_RESET],-1
    mov dword [rbx+BCM_FTQ_RESET],0

    ; Rings: 128 standard buffers posted of 512 descriptors.
    lea rdi,[bcm_std_ring]
    mov ecx,BCM_RING_ENT * 32 * 2 + BCM_RING_ENT * 16 + 0x50
    call bcm5761_zero
    lea rdi,[bcm_std_ring]
    lea rsi,[net_rx_bufs]
    xor ecx,ecx
.post:
    mov [rdi+4],esi
    mov dword [rdi+8],BCM_RX_BUF_LEN
    mov dword [rdi+12],BCM_RXD_END
    lea eax,[rcx+BCM_OPAQUE_STD]
    mov [rdi+28],eax
    add rdi,32
    add esi,NET_PKT_BUF_STRIDE
    inc ecx
    cmp ecx,NET_RX_DESC_CNT
    jb .post
    mov dword [bcm_std_prod],NET_RX_DESC_CNT
    mov dword [bcm_ret_cons],0
    mov dword [bcm_tx_prod],0
    mov dword [net_rx_cur],0
    mov dword [net_tx_cur],0
    sfence

    mov dword [rbx+BCM_RCVBDI_STD_THR],NET_RX_DESC_CNT / 8
    lea eax,[bcm_std_ring]
    mov dword [rbx+BCM_RCVDBDI_STD_BD],0
    mov [rbx+BCM_RCVDBDI_STD_BD+4],eax
    mov dword [rbx+BCM_RCVDBDI_STD_BD+8],BCM_RING_ENT << 16
    mov dword [rbx+BCM_RCVDBDI_STD_BD+12],BCM_SRAM_RX_BD

    ; Producer and consumer mailboxes, status block, send and return control blocks.
    mov dword [rbx+BCM_MBX_INT0],1
    mov dword [rbx+BCM_MBX_TX_PROD],0
    mov dword [rbx+BCM_MBX_RET_CONS],0
    mov dword [rbx+BCM_HOSTCC_MODE],0
    mov edi,100
    call udelay                         ; coalescing engine stops before its addresses change
    lea eax,[bcm_status]
    mov dword [rbx+BCM_HOSTCC_STATUS],0
    mov [rbx+BCM_HOSTCC_STATUS+4],eax
    lea esi,[bcm_send_ring]
    mov edi,BCM_SRAM_SEND_RCB
    mov ecx,esi
    xor esi,esi
    call bcm5761_sram_wr
    mov esi,ecx
    mov edi,BCM_SRAM_SEND_RCB + 4
    call bcm5761_sram_wr
    mov esi,BCM_RING_ENT << 16
    mov edi,BCM_SRAM_SEND_RCB + 8
    call bcm5761_sram_wr
    mov edi,BCM_SRAM_RET_RCB
    xor esi,esi
    call bcm5761_sram_wr
    lea esi,[bcm_ret_ring]
    mov edi,BCM_SRAM_RET_RCB + 4
    call bcm5761_sram_wr
    mov esi,BCM_RING_ENT << 16
    mov edi,BCM_SRAM_RET_RCB + 8
    call bcm5761_sram_wr
    mov dword [rbx+BCM_MBX_STD_PROD],NET_RX_DESC_CNT

    ; Station address in all four slots, backoff seed, frame limits, receive rules.
    movzx eax,word [net_mac]
    xchg al,ah
    mov r8d,[net_mac+2]
    bswap r8d
    xor ecx,ecx
.macslot:
    mov [rbx+BCM_MAC_ADDR_0+rcx*8],eax
    mov [rbx+BCM_MAC_ADDR_0+4+rcx*8],r8d
    inc ecx
    cmp ecx,4
    jb .macslot
    movzx eax,byte [net_mac]
    movzx ecx,byte [net_mac+1]
    add eax,ecx
    movzx ecx,byte [net_mac+2]
    add eax,ecx
    movzx ecx,byte [net_mac+3]
    add eax,ecx
    movzx ecx,byte [net_mac+4]
    add eax,ecx
    movzx ecx,byte [net_mac+5]
    add eax,ecx
    and eax,0x3ff
    mov [rbx+BCM_MAC_BACKOFF],eax
    mov dword [rbx+BCM_MAC_MTU],1522
    mov dword [rbx+BCM_MAC_TX_LENGTHS],(2 << 12) | (6 << 8) | 32
    mov dword [rbx+BCM_MAC_RULE_CFG],8
    xor ecx,ecx
.hash:
    mov dword [rbx+BCM_MAC_HASH_0+rcx*4],0
    inc ecx
    cmp ecx,4
    jb .hash

    ; Host coalescing: status block refreshed after every frame or 20 ticks.
    mov dword [rbx+BCM_HOSTCC_RXTICKS],20
    mov dword [rbx+BCM_HOSTCC_TXTICKS],20
    mov dword [rbx+BCM_HOSTCC_RXMAXF],1
    mov dword [rbx+BCM_HOSTCC_TXMAXF],1
    mov dword [rbx+BCM_HOSTCC_MODE],2
    mov dword [rbx+BCM_RCVCC_MODE],6
    mov dword [rbx+BCM_RCVLPC_CONFIG],0x181
    mov dword [rbx+BCM_RCVLPC_STATSCTL],1
    mov dword [rbx+BCM_RCVLPC_MODE],2
    mov dword [bcm_mac_mode],BCM_MODE_STATS_RUN | BCM_MODE_GMII
    mov dword [rbx+BCM_MAC_MODE],BCM_MODE_STATS | BCM_MODE_GMII
    mov edi,40
    call udelay
    mov dword [rbx+BCM_WDMAC_MODE],0x3fe
    mov edi,40
    call udelay
    or dword [rbx+BCM_RDMA_RSRVCTRL],4   ; FIFO_OFLW_FIX
    mov dword [rbx+BCM_RDMAC_MODE],0x3fe | 0x30000
    mov edi,40
    call udelay
    mov dword [rbx+BCM_RCVDCC_MODE],6
    mov dword [rbx+BCM_SNDDATAC_MODE],0x12
    mov dword [rbx+BCM_SNDBDC_MODE],6
    mov dword [rbx+BCM_RCVBDI_MODE],6
    mov dword [rbx+BCM_RCVDBDI_MODE],0x12
    mov dword [rbx+BCM_SNDDATAI_MODE],2
    mov dword [rbx+BCM_SNDBDI_MODE],6
    mov dword [rbx+BCM_SNDBDS_MODE],6
    mov dword [rbx+BCM_MAC_TX_MODE],2
    mov edi,100
    call udelay
    mov dword [rbx+BCM_MAC_RX_MODE],2 | 0x400 | 0x01000000
    mov edi,10
    call udelay

    ; Copper PHY at MDIO address 1: reset, advertise 10/100/1000, restart autonegotiation.
    xor edi,edi
    mov esi,0x8000
    call bcm5761_mdio_wr
    mov r8d,1000
.phy_reset:
    mov edi,1000
    call udelay
    xor edi,edi
    call bcm5761_mdio_rd
    cmp eax,-1
    je .phy_fail
    test eax,0x8000
    jz .phy_ready
    dec r8d
    jnz .phy_reset
    jmp .phy_fail
.phy_ready:
    mov edi,4
    mov esi,0x01e1
    call bcm5761_mdio_wr
    mov edi,9
    mov esi,0x0300
    call bcm5761_mdio_wr
    xor edi,edi
    mov esi,0x1200
    call bcm5761_mdio_wr
    test eax,eax
    jnz .phy_fail
    mov r8d,3000                        ; link wait is best effort, link_status reports later
.link:
    call bcm5761_link_status
    test eax,eax
    jnz .linked
    cmp r8d,1500
    jne .link_wait
    xor edi,edi
    mov esi,0x1200
    call bcm5761_mdio_wr                ; one autoneg restart at the midpoint of the unchanged 3 s wait
.link_wait:
    mov edi,1000
    call udelay
    dec r8d
    jnz .link
.linked:
    mov eax,1
.out:
    pop r14
    pop r13
    pop r12
    pop rbx
    ret
.reset_fail:
    lea rdi,[k_bcm_reset]
    jmp .fail
.mac_fail:
    lea rdi,[k_bcm_mac]
    jmp .fail
.phy_fail:
    lea rdi,[k_bcm_phy]
.fail:
    call puts
    xor eax,eax
    jmp .out

; EAX = number of bytes copied into the destination, or 0 when no frame is pending.
bcm5761_rx_poll:                        ; rdi=dst, esi=capacity
    push rbx
    mov rbx,[net_mmio]
    mov dword [rbx+BCM_HOSTCC_MODE],2 | 8   ; ENABLE | NOW: refresh the status block
    mov r10d,BCM_RING_ENT
.next:
    movzx eax,word [bcm_status+BCM_STATUS_RET_PROD]
    mov r9d,[bcm_ret_cons]
    cmp eax,r9d
    je .empty
    lfence
    mov edx,r9d
    shl edx,5
    lea r8,[bcm_ret_ring]
    add r8,rdx
    mov eax,[r8+28]                     ; opaque: ring tag | standard slot
    movzx edx,ax
    and edx,BCM_RING_MASK
    shl edx,5
    lea r11,[bcm_std_ring]
    add r11,rdx
    mov r11d,[r11+4]                    ; buffer of the consumed descriptor
    mov edx,[r8+8]
    movzx edx,dx                        ; frame length including the FCS
    xor eax,eax
    test dword [r8+12],BCM_RXD_ERROR
    jnz .recycle
    sub edx,BCM_FCS_SIZE
    cmp edx,14
    jb .recycle
    cmp edx,1518
    ja .recycle
    cmp edx,esi
    ja .recycle                         ; never hand a truncated frame to IPv4
    mov eax,edx
    mov ecx,edx
    mov rsi,r11
    rep movsb
.recycle:
    mov ecx,[bcm_std_prod]
    mov edx,ecx
    and edx,BCM_RING_MASK
    shl edx,5
    lea r8,[bcm_std_ring]
    add r8,rdx
    mov [r8+4],r11d
    mov dword [r8+8],BCM_RX_BUF_LEN
    mov dword [r8+12],BCM_RXD_END
    and ecx,BCM_RING_MASK
    or ecx,BCM_OPAQUE_STD
    mov [r8+28],ecx
    mov ecx,[bcm_std_prod]
    inc ecx
    and ecx,BCM_RING_MASK
    mov [bcm_std_prod],ecx
    inc r9d
    and r9d,BCM_RING_MASK
    mov [bcm_ret_cons],r9d
    sfence
    mov [rbx+BCM_MBX_STD_PROD],ecx
    mov [rbx+BCM_MBX_RET_CONS],r9d
    test eax,eax
    jnz .received
    dec r10d
    jnz .next
.empty:
    mov ecx,[bcm_std_prod]
    mov [rbx+BCM_MBX_STD_PROD],ecx      ; idle re-kick recovers a missed buffer descriptor fetch
    xor eax,eax
    pop rbx
    ret
.received:
    inc qword [net_rx_pkts]
    pop rbx
    ret

bcm5761_tx_send:                        ; rdi=src, esi=length -> eax=1 queued or 0
    cmp esi,14
    jb .fail
    cmp esi,1514
    ja .fail
    mov r11,[net_mmio]
    mov dword [r11+BCM_HOSTCC_MODE],2 | 8
    movzx eax,word [bcm_status+BCM_STATUS_TX_CONS]
    mov ecx,[bcm_tx_prod]
    mov edx,ecx
    sub edx,eax
    and edx,BCM_RING_MASK
    cmp edx,NET_TX_DESC_CNT - 1
    jae .fail                           ; send buffers still owned by the controller
    mov r9d,esi
    mov edx,ecx
    and edx,NET_TX_DESC_MASK
    shl edx,NET_PKT_BUF_SHIFT
    lea r8,[net_tx_bufs]
    add r8,rdx
    mov r10,r8                          ; buffer address
    mov rdx,rdi
    mov rdi,r8
    mov rsi,rdx
    mov ecx,r9d
    rep movsb
    cmp r9d,60
    jae .padded
    mov ecx,60
    sub ecx,r9d
    xor eax,eax
    rep stosb
    mov r9d,60                          ; the controller does not pad short frames
.padded:
    mov ecx,[bcm_tx_prod]
    mov edx,ecx
    and edx,BCM_RING_MASK
    shl edx,4
    lea r8,[bcm_send_ring]
    add r8,rdx
    mov dword [r8],0
    mov [r8+4],r10d
    shl r9d,16
    or r9d,BCM_TXD_END
    mov [r8+8],r9d
    mov dword [r8+12],0
    inc ecx
    and ecx,BCM_RING_MASK
    mov [bcm_tx_prod],ecx
    sfence
    mov [r11+BCM_MBX_TX_PROD],ecx
    inc qword [net_tx_pkts]
    mov eax,1
    ret
.fail:
    xor eax,eax
    ret

; EAX = 1 when the copper PHY reports link; the MAC port mode follows the negotiated speed and duplex.
bcm5761_link_status:
    mov edi,1
    call bcm5761_mdio_rd                ; BMSR link bit is latched low, read twice
    mov edi,1
    call bcm5761_mdio_rd
    mov r11,[net_mmio]
    mov edx,[r11+BCM_MAC_STATUS]
    mov [net_link_raw+4],eax            ; raw BMSR (-1 = MDIO failure) and MAC_STATUS for the status line
    mov [net_link_raw+8],edx
    mov dword [net_link_raw],1
    mov dword [r11+BCM_MAC_STATUS],0x400000 | 0x1000 | 0x10 | 0x8   ; ack changed bits as tg3 does
    cmp eax,-1
    je .down
    test eax,4
    jz .down
    mov edi,0x19
    call bcm5761_mdio_rd
    cmp eax,-1
    je .down
    and eax,0x0700
    jz .down
    mov edx,BCM_MODE_MII
    cmp eax,0x600
    jb .port
    mov edx,BCM_MODE_GMII
.port:
    cmp eax,0x100
    je .half
    cmp eax,0x300
    je .half
    cmp eax,0x400
    je .half
    cmp eax,0x600
    jne .mode
.half:
    or edx,BCM_MODE_HALF
.mode:
    mov eax,[bcm_mac_mode]
    and eax,~0xe
    or eax,edx
    cmp eax,[bcm_mac_mode]
    je .up
    mov [bcm_mac_mode],eax
    mov r11,[net_mmio]
    mov [r11+BCM_MAC_MODE],eax
.up:
    mov eax,1
    ret
.down:
    xor eax,eax
    ret

; RDI = destination -> EAX = byte count written (52); diagnostic register snapshot for the headless beacon.
bcm5761_dump:
    push rbx
    push r12
    mov r12,rdi
    mov rbx,[net_mmio]
    mov eax,[rbx+0x400]                 ; MAC_MODE
    mov [r12+0],eax
    mov eax,[rbx+0x404]                 ; MAC_STATUS
    mov [r12+4],eax
    mov eax,[rbx+0x6800]                ; GRC_MODE
    mov [r12+8],eax
    mov eax,[rbx+0x4804]                ; RDMAC_STATUS
    mov [r12+12],eax
    mov eax,[rbx+0x4c04]                ; WDMAC_STATUS
    mov [r12+16],eax
    mov eax,[rbx+0x3c04]                ; HOSTCC_STATUS
    mov [r12+20],eax
    mov eax,[rbx+0x3c48]                ; FLOW_ATTN
    mov [r12+24],eax
    mov eax,[rbx+0x4400]                ; BUFMGR_MODE
    mov [r12+28],eax
    mov eax,[rbx+0x800]                 ; MAC TX octets
    mov [r12+32],eax
    mov eax,[rbx+0x880]                 ; MAC RX octets
    mov [r12+36],eax
    mov rax,[net_pci_record]
    mov edi,[rax]
    mov esi,4
    call pci_read32                     ; PCI command and status dword
    mov [r12+40],eax
    mov eax,[net_link_raw+4]            ; BMSR as last sampled by bcm5761_link_status
    mov [r12+44],eax
    mov edi,0x19
    call bcm5761_mdio_rd                ; PHY auxiliary status
    mov [r12+48],eax
    mov eax,52
    pop r12
    pop rbx
    ret

align 4, db 0
bcm5761_ops:
    dd bcm5761_init - bcm5761_ops, bcm5761_rx_poll - bcm5761_ops
    dd bcm5761_tx_send - bcm5761_ops, bcm5761_link_status - bcm5761_ops

k_nic_bcm5761: db `BCM5761`,0
k_bcm_reset: db `NET: BCM5761 reset or buffer manager timed out\r\n`,0
k_bcm_mac:   db `NET: BCM5761 has no valid station MAC\r\n`,0
k_bcm_phy:   db `NET: BCM5761 PHY MDIO access failed\r\n`,0
