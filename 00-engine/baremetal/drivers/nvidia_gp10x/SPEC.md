# nvidia_gp10x bring-up specification (GP106, `10de:1c03`)

Sources: nouveau (`drivers/gpu/drm/nouveau/nvkm`, torvalds/linux master), NVIDIA open-gpu-doc and open-gpu-kernel-modules class headers, Mesa NAK/NVK, linux-firmware WHENCE.
Items marked UNVERIFIED are hardware-confirmable only.

## Classes
- Compute: PASCAL_COMPUTE_B `0xC1C0`. Channel: PASCAL_CHANNEL_GPFIFO_A `0xC06F`. Copy: `0xC1B5`.
- QMD: V02_01 (`clc0c0qmd.h`), 256 bytes. `QMD_VERSION` MW(579:576), `QMD_MAJOR_VERSION` MW(583:580). Major 2, minor 1 (NAK `Qmd2_1`, `[u32; 64]`).
- QMD fields (V02_01): PROGRAM_OFFSET 287:256, CTA_RASTER_WIDTH 415:384, CTA_THREAD_DIMENSION0/1/2 607:592 / 623:608 / 639:624, SHARED_MEMORY_SIZE 561:544, BARRIER_COUNT 959:955, SHADER_LOCAL_MEMORY_LOW_SIZE 951:928, REGISTER_COUNT 991:984, SASS_VERSION 1023:1016, SHADER_LOCAL_MEMORY_CRS_SIZE 1015:992, CONSTANT_BUFFER_VALID(i) bit 640+i, CONSTANT_BUFFER_ADDR_LOWER(i) (1055+i*64):(1024+i*64), ADDR_UPPER(i) (1072+i*64):(1056+i*64), SIZE_SHIFTED4(i) (1087+i*64):(1075+i*64), RELEASE0_ADDRESS_LOWER 767:736, RELEASE0_ADDRESS_UPPER 775:768, RELEASE0_STRUCTURE_SIZE bit 799, RELEASE0_PAYLOAD 831:800. CTA_RASTER_HEIGHT/DEPTH, LOCAL_MEMORY_HIGH_SIZE, L1_CONFIGURATION: UNVERIFIED for V02_01.
- Compute methods (`clc0c0.h`): SET_SHADER_SHARED_MEMORY_WINDOW 0x0214, SET_SHADER_LOCAL_MEMORY_WINDOW 0x077c, SET_SHADER_LOCAL_MEMORY_NON_THROTTLED_A/B/C 0x02e4/0x02e8/0x02ec, THROTTLED_A/B/C 0x02f0/0x02f4/0x02f8, SEND_PCAS_A 0x02b4 (`qmd_addr >> 8`), SEND_SIGNALING_PCAS_B 0x02bc, SET_REPORT_SEMAPHORE_A/B/C/D 0x1b00/0x1b04/0x1b08/0x1b0c (D: OPERATION 1:0, STRUCTURE_SIZE bit 28).
- Push headers: incrementing, non-incrementing, one-increment and immediate (13-bit data) forms; subchannel field in every form (Mesa `nv_push.h`).
- Host methods (`clc06f.h`): SEMAPHOREA..D 0x10..0x1c (D: RELEASE 0x2, RELEASE_WFI bit 20, RELEASE_SIZE bit 24), WFI 0x78.
- GP entry: ENTRY0 FETCH bit 0, GET 31:2. ENTRY1 GET_HI 7:0, PRIV bit 8, LEVEL bit 9, LENGTH 30:10, SYNC bit 31.
- USERD (`NvC06FControl`): Put 0x40, Get 0x44, PutHi 0x4c, TopLevelGet 0x58, GetHi 0x60, GPGet 0x88, GPPut 0x8c. Doorbell: introduced with Volta (`gv100_chan_doorbell_handle`); Pascal requirement UNVERIFIED (nouveau pre-Volta path writes GPPut only).

## Firmware (linux-firmware, LICENCE.nvidia, unmodified, licence text shipped)
- `nvidia/gp102/acr/{bl,ucode_load,unload_bl,ucode_unload}.bin`
- `nvidia/gp102/sec2/{desc,image,sig}.bin`
- `nvidia/gp102/nvdec/scrubber.bin`
- `nvidia/gp106/gr/{fecs,gpccs}_{data,sig}.bin` (real files); `{fecs,gpccs}_bl.bin` from `nvidia/gm200/gr/`; `{fecs,gpccs}_inst.bin` and `sw_{ctx,nonctx,bundle_init,method_init}.bin` from `nvidia/gp102/gr/`.
- Known sizes: scrubber 3840 B, sec2 image 99072 B, ucode_load 17152 B.

## Boot order
1. PCI: BAR0 (registers), BAR1 (VRAM aperture), BAR3. `PMC_BOOT_0` 0x0, `PMC_BOOT_42` 0xa00.
2. Devinit: skipped when the card is already POSTed. Condition UNVERIFIED (nouveau `gm200_devinit_post` uploads the VBIOS devinit app to PMU: code 0x10a180/0x10a184, data 0x10a1c0/0x10a1c4, 0x10a104 entry, 0x10a100=2, 0x10a040=0x5000, wait 0x2000).
3. VRAM size (`gp102_fb_vidmem_size`): 0x100ce0, `lmag=(v&0x3f0)>>4`, `lsca=v&0xf`, `size=lmag<<(lsca+20)`, `*15/16` if bit 30. WPR bounds: 0x100cd4.
4. Engine bases: parse the device info table at `0x022700 + 4*i` (type = data&3: 1 DATA addr 0x00fff000 inst 29:26, 2 ENUM, 3 ENGINE_TYPE). SEC2 engine type 0x0d. GP106 numeric bases UNVERIFIED (nvprobe records them).
5. FB/MMU init: 0x100c80 page-size bits 0x1801, 0x100cc8/0x100ccc buffers addr>>8, 0x100c14 bit 18 cleared.
6. BAR: PRAMIN window 0x1700 = addr>>16, data at 0x700000. BAR1 0x1704 = 0x80000000|(pd>>12), BAR2 0x1714 likewise. Wait on 0x1710 bits 1:0 and 3:2.
7. ACR (SEC2 owner, `gp102_acr`): build WPR (wpr_header_v1 array, 256-aligned lsb_header_v1, 4096-aligned images, 256-aligned bl data); LS ids FECS=2, GPCCS=3, SEC2=7, PMU=0. LSF flags LOAD_CODE_AT_0 0x1, DMACTL_REQ_CTX 0x4, FORCE_PRIV_LOAD 0x8. HS blob: patch signature, load bootloader via IMEM PIO (ctrl 0x180 bit24 write, bit28 secure, tag 0x188, data 0x184), DMEM desc `flcn_bl_dmem_desc_v1` (64-bit code/data DMA bases) via 0x1c0/0x1c4, bind instance (0x604, 0x054, 0x090, 0x0a4), 0x10c cleared, mailbox 0x040, BOOTVEC 0x104, start 0x100=2, poll bit 4. `flcn_acr_desc`: WPR region 0 start/end >>8, read 0xf, write 0xc, client 0x2.
8. SEC2 cmdq (head/tail 0xa00/0xa04, msgq 0xa30/0xa34): BOOTSTRAP_FALCON (unit ACR 0x08, cmd 0x00, flags, falcon_id) for FECS and GPCCS; wait for reply.
9. GR (`gf100_gr_init`): 0x400500=0, GPC MMU init, apply `sw_nonctx` as raw (addr,value) pairs, wait idle (0x400700, 0x200 bit 12, 0x40060c bit 0), program the VSC stream master, ZCULL bank map, active LTC and FBP counts and PES mask before enabling GR, exception enables, then start: 0x409800=0, 0x41a10c=0, 0x40910c=0, start GPCCS then FECS, poll 0x409800 bit 0. Watchdog method 0x21 = 0x7fffffff. Image sizes via FECS methods (0x409500 arg, 0x409504 method, 0x409800 status): 0x10 context, 0x16 zcull, 0x25 pm, 0x30 reglist. Golden context via method 0x03 (bind pointer) and 0x09 (wfi golden save). Global buffers for gp104 (GP106): pagepool 0x20000, bundle 0x3000, attrib_nr 0x320 (nr_max 0x4b0), alpha_nr 0x800 (nr_max 0xc00), gfxp_nr 0xba8, ppc_nr 3. Extra writes: 0x409c24 = 0x000e0002.
   The GP106 firmware table supplies placeholder ZCULL values. For ten TPCs, the divisor at each GPC offset `0x918` and broadcast register `0x41bfd4` must be `ceil(0x800000 / 10) = 0xccccd`. The bank map is derived from the tile order. Stage 7 reports the first failed wait before attempting the golden save. Codes `0x77` and `0x78` cover idle after context replay and topology programming, `0x79` and `0x7a` cover bundle idle and command completion, and `0x7b` covers idle after method replay. Code `0x75` identifies the save itself.
10. Channel: RAMFC (gk104 layout): +0x08/+0x0c USERD, +0x10 = 0xface, +0x30 = 0xfffff902, +0x48 GPFIFO base lo, +0x4c base hi | log2(len/8)<<16, +0x84 = 0x20400000, +0x94 = 0x30000000|devm, +0xe4 priv, +0xe8 chid. Instance +0x200/0x204 PD pointer (VER2 bit 10, 64K bit 11), +0x208 limit, +0x210/0x214 GR context pointer (|4). Bind 0x800000+chid*8 = 0x80000000|(inst>>12); 0x800004 enable bit 10. The GR runlist is taken from TOP ENUM bits 24:21 when bit 4 is set. Only copy engines sharing this runlist are enabled alongside GR. Missing GR routing or failed PMC readback is reported as substage 0x7e. The GP106 runlist contains two 8 byte entries. Hardware group zero is encoded as (0x0600e000, 0) for one channel per gk110_runl_insert_cgrp. The channel follows as (chid, inst>>12) on queue zero per gp100_runl_insert_chan. Both entries are counted on submission. submit 0x2270 = (target<<28)|(addr>>12), 0x2274 = (runl<<20)|count. FIFO init: 0x204 PBDMA mask, 0x2a04 OR 0xbfffffff, per queue setup via gk208_runq_init, 0x2254 = 0x10000000|(userd_bar1>>12), 0x2100 = ~0, 0x2140 = 0x7fffffff.
11. GMMU v1: levels shift 47, 38, 29, 21, 16, 12; PDE 16 bytes (dual) at PD0, PTE 8 bytes (VALID bit 0, aperture bits 2:1, VOL bit 3, RO bit 6, address>>4 at bit 8). Invalidate: write PDB (aperture | pd>>12<<4) to 0x100cb8/0x100cec, 0x100cbc = 0x80000000|type, wait 0x100c80.

## Stage 5 diagnostics

In GP102 `acr/ucode_load.bin` (SHA256 `5d2ce92a781c6c42a781a50badfbfc7db9267945996ee46aaa15429facdf2920`),
the region bounds at DMEM offsets `0x220` and `0x224` are converted from 256 byte units at
Falcon PC `0xf0a`. The inclusive range is checked at `0x13d4`. A start below 384 MiB in
the first VRAM segment is rejected at `0x141e`. Crossing the boundary calculated from
registers `0x17e278` and `0x12006c` is also rejected. Both paths return `0x25` at `0x1444`.
For 6 GiB of VRAM, the shadow starts at `0x17fd80000` and the protected region at
`0x17fdc0000`. The exclusive end is `0x17fe00000`.

The SEC2 descriptor starts at byte zero of `sec2/desc.bin`. Its application version at
`0x0c` must be preserved as metadata. The resident code and data fields in the signed
image header are populated separately from the padded image lengths, as specified by
Nouveau in `nvkm/subdev/acr/lsfw.c` and `nvkm/subdev/acr/gm200.c`.

Mailbox `0x0b` is returned at Falcon PC `0xeb4` when the 16 byte comparison at
`0x25dc` fails for code or data. The failing Falcon cannot be identified from
the mailbox alone. During validation, gaps are cleared by `0x3ed` before the
next signature header is read. Each LSB must therefore precede its own image
and follow the previous loader data, as in Nouveau's `gp102_acr_wpr_layout`.
For the GP106 firmware set, the FECS, GPCCS and SEC2 headers are placed at
`0x300`, `0x6d00` and `0xae00`. The range from `0x400` through `0xfff` is
cleared during FECS processing.

After ACR succeeds, the halt interrupt is acknowledged with `0x10` at SEC2 offset
`0x004`. Interrupt enables are cleared through `0x014`. The SEC2 image is started
by writing `2` to `0x130` when CPUCTL bit 6 is set, or to `0x100` otherwise.
The same register selection is used for GPCCS and FECS. Subcode `8` indicates
a missing SEC2 message interrupt, `0x0c` an empty queue after that interrupt,
and `0x0a` a malformed initialization message.

The offline test uses a simulated BAR and the installed firmware. No USB device is accessed.

```sh
make -C 00-engine/baremetal gp10x-acr-test FIRMWARE="$HOME/.cache/llm.asm/firmware/linux-firmware"
```

## Open items (hardware or further source confirmation)
- Pascal doorbell requirement; PD address shift in the instance block; compute-only skip of GR buffers; unload firmware requirement; FBIF/DMATRF register details; whether UEFI POSTs the GTX 1060.
- SASS: encoding via CuAssembler `DefaultInsAsmRepos.sm_61.txt`; control word 23 bits per instruction (stall 3:0, yield 4, write barrier 7:5, read barrier 10:8, wait mask 16:11); 3-instruction bundle packing UNVERIFIED.
