%macro GPU_SKU 5
    dd ((%2 << 16) | %1)
    dd %3
    dd (%4 - gpu_pci_id_table)
    dd (k_arch_sm61 - gpu_pci_id_table)
    dd (%5 - gpu_pci_id_table)
    dd 0
%endmacro

align 8, db 0
gpu_pci_id_table:
    GPU_SKU 0x10de, 0x1c03, 0, k_sku_1060_6g, k_tdp_120w
    dd 0, 0, 0, 0, 0, 0

k_sku_1060_6g: db ` GPU 0 :: GTX 1060 6GB GP106 `,0
k_arch_sm61:   db `ARCH : Pascal SM61 | ACR SEC2`,0
k_tdp_120w:    db `(120W)`,0
