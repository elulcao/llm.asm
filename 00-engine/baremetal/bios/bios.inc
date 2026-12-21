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
%define BIOS_TRAMP         0x7000 ; real-mode AP entry page, above the 0x1000-0x6fff page tables and below stage 1
%define BIOS_TRAMP_VECTOR  (BIOS_TRAMP>>12)
%define BIOS_MAX_CPUS      32
%define BIOS_AP_STACK      16384
%define BIOS_VIDEO          0xa300
%define BIOS_VBE_CANDIDATE  (BIOS_VIDEO+12)
%define BIOS_VBE_BAR1       (BIOS_VIDEO+16)
%define BIOS_VBE_BAR3       (BIOS_VIDEO+20)
%define BIOS_VBE_BAR3_SIZE  (BIOS_VIDEO+24)
%define BIOS_VBE_WINDOW     (BIOS_VIDEO+28)

%ifndef QWEN_CONTEXT
%define QWEN_CONTEXT        8192 ; f32 KV is about 1.75 GiB, placed above 4 GiB when E820 provides it
%endif
%define QWEN_MIN_REPLY      64
%define QWEN_PROMPT_LIMIT   (QWEN_CONTEXT-QWEN_MIN_REPLY)
%define QWEN_CONTEXT_WARN   (QWEN_CONTEXT*3/4) ; context bar turns yellow at this total
%defstr QWEN_CONTEXT_DIGITS QWEN_CONTEXT
%strcat QWEN_CONTEXT_LIMIT ' / ',QWEN_CONTEXT_DIGITS
%strcat QWEN_CONTEXT_TITLE 'Context',QWEN_CONTEXT_LIMIT
