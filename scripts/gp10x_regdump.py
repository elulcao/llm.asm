#!/usr/bin/env python3
# Read-only BAR0 dump of GP106 SEC2/FBIF/MMU registers; run as root with a working driver loaded.
import glob
import mmap
import os
import struct
import sys

VENDOR, DEVICE = "0x10de", "0x1c03"
SEC2 = 0x87000
SEC2_REGS = [0x14, 0x40, 0x44, 0x48, 0x54, 0x58, 0x90, 0xA4, 0xDC, 0x100, 0x104, 0x108,
             0x10C, 0x110, 0x114, 0x118, 0x11C, 0x148, 0x240, 0x3C0] + list(range(0x600, 0x630, 4))
GLOBAL_REGS = [("pmc_boot", 0x0), ("pmc_intr", 0x100), ("pmc_en", 0x200)] + [
    ("mmu_%x" % o, o) for o in (0x100C80, 0x100CB8, 0x100CBC, 0x100E10, 0x100E14, 0x100E18, 0x100E1C,
                                0x100E20, 0x100E24, 0x100E28, 0x100E2C, 0x100000, 0x100004, 0x100200,
                                0x100204, 0x10020C)]
FALCONS = {"fecs": 0x409000, "gpccs": 0x41A000}
FALCON_REGS = [0x10, 0x14, 0x40, 0x44, 0x48, 0x54, 0x90, 0xA4, 0xDC, 0x100, 0x104, 0x108, 0x10C,
               0x148, 0x240, 0x604, 0x608, 0x60C, 0x610, 0x614, 0x618, 0x61C]
MISC_REGS = [("bar1_blk", 0x1704), ("bar2_blk", 0x1714), ("bind_status", 0x1710), ("pfifo_en", 0x2200),
             ("pfifo_intr", 0x2100), ("runlist_base", 0x2270), ("runlist", 0x2274),
             ("pgraph_status", 0x400700), ("pgraph_en", 0x400500), ("pgraph_intr", 0x400100),
             ("gpc_count", 0x2234), ("pbus_intr", 0x1100), ("ptop_info0", 0x22700), ("ptop_info1", 0x22704),
             ("ptop_info2", 0x22708), ("ptop_info3", 0x2270C), ("ptop_info4", 0x22710), ("ptop_info5", 0x22714),
             ("ptop_info6", 0x22718), ("ptop_info7", 0x2271C), ("ptop_info8", 0x22720), ("ptop_info9", 0x22724)]


def find_gpu():
    for p in glob.glob("/sys/bus/pci/devices/*"):
        with open(p + "/vendor") as v, open(p + "/device") as d:
            if v.read().strip() == VENDOR and d.read().strip() == DEVICE:
                return p
    sys.exit("GPU %s:%s not found" % (VENDOR, DEVICE))


def main():
    p = find_gpu()
    drv = os.path.basename(os.readlink(p + "/driver")) if os.path.exists(p + "/driver") else "none"
    print("device", os.path.basename(p), "driver", drv)
    fd = os.open(p + "/resource0", os.O_RDONLY)
    m = mmap.mmap(fd, 0x1000000, mmap.MAP_SHARED, mmap.PROT_READ)

    def rd(o):
        return struct.unpack("<I", m[o:o + 4])[0]

    for name, off in GLOBAL_REGS:
        print("%s %08x" % (name, rd(off)))
    for name, off in MISC_REGS:
        print("%s %08x" % (name, rd(off)))
    for fname, base in FALCONS.items():
        for off in FALCON_REGS:
            print("%s_%03x %08x" % (fname, off, rd(base + off)))
    for off in SEC2_REGS:
        print("sec2_%03x %08x" % (off, rd(SEC2 + off)))


main()
