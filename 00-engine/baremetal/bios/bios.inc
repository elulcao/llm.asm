; Layout shared by the BIOS stages and the long-mode payloads.
%define BIOS_SECTOR         512
%define BIOS_S2_ADDR        0x7e00
%define BIOS_S2_SECTORS     16
%define BIOS_PAYLOAD_LBA    (1+BIOS_S2_SECTORS)
%define BIOS_PAYLOAD_ADDR   0x100000
%define BIOS_BOUNCE_SEG     0x1000
%define BIOS_BOUNCE_SECTORS 64
%define BIOS_E820_COUNT     0x500
%define BIOS_E820_ENTRIES   0x510
%define BIOS_E820_MAX       64
%define BIOS_PML4           0x1000
%define BIOS_PDPT           0x2000
%define BIOS_PD             0x3000
%define BIOS_VIDEO          0xa300
