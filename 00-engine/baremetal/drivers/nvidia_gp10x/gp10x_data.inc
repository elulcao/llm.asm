k_gp10x_fail: db `GP10X FAIL stage=`,0
k_gp10x_sub: db `sub=`,0
k_gp10x_wpr_start: db ` wpr_start=`,0
k_gp10x_tp: db ` tp=`,0
k_gp10x_pre: db ` pre=`,0
k_gp10x_im: db ` fb=`,0
k_gp10x_dm: db ` dm=`,0
%macro GP10X_DG 2
    dd %2
    db %1,0
%endmacro
k_gp10x_ctx: db ` ctx_size=`,0
k_gp10x_tpcs: db ` tpcs=`,0
k_gp10x_get: db ` bar_get=`,0
k_gp10x_put: db ` bar_put=`,0
k_gp10x_vget: db ` vram_get=`,0
k_gp10x_vput: db ` vram_put=`,0
k_gp10x_runl: db ` runl_id=`,0
k_gp10x_runl_status: db ` runlist=`,0
k_gp10x_runl_mask: db ` engine_mask=`,0
k_gp10x_pmc_before: db ` pmc_before=`,0
gp10x_fifo_dg:
    GP10X_DG ` pbdma_mask=`,GP10X_FIFO_PBDMA_MASK
    GP10X_DG ` pbdma_intr=`,0x25a0
    GP10X_DG ` q0_state=`,0x3080
    GP10X_DG ` q0_intr=`,0x40108
    GP10X_DG ` q0_hce=`,0x40148
    GP10X_DG ` q0_get=`,0x40014
    GP10X_DG ` q0_put=`,0x40000
    GP10X_DG ` sched_disable=`,0x2630
gp10x_chan_dg:
    GP10X_DG ` fecs=`,GP10X_GR_FECS_STATUS
    GP10X_DG ` current=`,0x409b00
    GP10X_DG ` fecs_intr=`,0x409c18
    GP10X_DG ` power=`,0x404170
    GP10X_DG ` gr_intr=`,0x400100
    GP10X_DG ` busy=`,0x40060c
    GP10X_DG ` fifo_intr=`,GP10X_FIFO_INTR
    GP10X_DG ` pmc_en=`,GP10X_PMC_ENABLE
    GP10X_DG ` chan=`,GP10X_CHAN_BIND+GP10X_CHID*8+4
    GP10X_DG ` faults=`,0x259c
    GP10X_DG ` gr_fault_lo=`,0x2804
    GP10X_DG ` gr_fault_hi=`,0x2808
    GP10X_DG ` gr_fault_info=`,0x280c
    dd -1
gp10x_dg_tab:
    GP10X_DG ` sec2_10c=`,GP10X_FLCN_SEC2+GP10X_FLCN_DMACTL
    GP10X_DG ` mbox0=`,GP10X_FLCN_SEC2+GP10X_FLCN_MBOX0
    GP10X_DG ` mbox1=`,GP10X_FLCN_SEC2+GP10X_FLCN_MBOX1
    GP10X_DG ` cpuctl=`,GP10X_FLCN_SEC2+GP10X_FLCN_CPUCTL
    GP10X_DG ` sctl=`,GP10X_FLCN_SEC2+GP10X_FLCN_SCTL
    GP10X_DG ` fecs_cpuctl=`,GP10X_FLCN_FECS+GP10X_FLCN_CPUCTL
    GP10X_DG ` gpccs_cpuctl=`,GP10X_FLCN_GPCCS+GP10X_FLCN_CPUCTL
    GP10X_DG ` pmc_en=`,GP10X_PMC_ENABLE
    GP10X_DG ` pmc_boot=`,0
    GP10X_DG ` bootvec=`,GP10X_FLCN_SEC2+GP10X_FLCN_BOOTVEC
    GP10X_DG ` hwcfg=`,GP10X_FLCN_SEC2+GP10X_FLCN_HWCFG
    GP10X_DG ` irq=`,GP10X_FLCN_SEC2+GP10X_FLCN_IRQSTAT
    GP10X_DG ` exci=`,GP10X_FLCN_SEC2+0x148
    GP10X_DG ` bind=`,GP10X_FLCN_SEC2+GP10X_FLCN_BIND_STAT
    GP10X_DG ` itfen=`,GP10X_FLCN_SEC2+GP10X_FLCN_ITFEN
    GP10X_DG ` tcfg=`,GP10X_FLCN_SEC2+GP10X_FLCN_FBIF_TCFG
    GP10X_DG ` mq_head=`,GP10X_FLCN_SEC2+GP10X_FLCN_SEC2_MQ_HEAD
    GP10X_DG ` mq_tail=`,GP10X_FLCN_SEC2+GP10X_FLCN_SEC2_MQ_TAIL
    GP10X_DG ` inst=`,GP10X_FLCN_SEC2+0x054
    GP10X_DG ` fbifctl=`,GP10X_FLCN_SEC2+0x090
    GP10X_DG ` dmabase=`,GP10X_FLCN_SEC2+0x110
    GP10X_DG ` dmamoff=`,GP10X_FLCN_SEC2+0x114
    GP10X_DG ` dmacmd=`,GP10X_FLCN_SEC2+0x118
    GP10X_DG ` dmafoff=`,GP10X_FLCN_SEC2+0x11c
    GP10X_DG ` dbg30=`,GP10X_FLCN_SEC2+0x030
    GP10X_DG ` pri=`,GP10X_FLCN_SEC2+0x120
    GP10X_DG ` dmabase1=`,GP10X_FLCN_SEC2+0x128
    GP10X_DG ` r084=`,GP10X_FLCN_SEC2+0x084
    GP10X_DG ` vpr=`,0x100cd0
    GP10X_DG ` mmuc=`,0x100c80
    GP10X_DG ` pdb=`,0x100cb8
    GP10X_DG ` mtrg=`,0x100cbc
    GP10X_DG ` bar1=`,0x1704
    GP10X_DG ` bar2=`,0x1714
    dd -1
k_gp10x_ready: db `GP10X READY`,13,10,0
%include "build/gp10x_blobs.inc"
