#!/usr/bin/env python3
"""Emit a NASM include that incbins the unmodified GP106 linux-firmware blobs and LICENCE.nvidia."""
import os
import shutil
import sys

BLOBS = [
    ("acr_bl", "gp102/acr/bl.bin"),
    ("acr_load", "gp102/acr/ucode_load.bin"),
    ("acr_unload_bl", "gp102/acr/unload_bl.bin"),
    ("acr_unload", "gp102/acr/ucode_unload.bin"),
    ("sec2_desc", "gp102/sec2/desc.bin"),
    ("sec2_image", "gp102/sec2/image.bin"),
    ("sec2_sig", "gp102/sec2/sig.bin"),
    ("nvdec_scrubber", "gp102/nvdec/scrubber.bin"),
    ("fecs_data", "gp106/gr/fecs_data.bin"),
    ("fecs_sig", "gp106/gr/fecs_sig.bin"),
    ("gpccs_data", "gp106/gr/gpccs_data.bin"),
    ("gpccs_sig", "gp106/gr/gpccs_sig.bin"),
    ("fecs_bl", "gm200/gr/fecs_bl.bin"),
    ("gpccs_bl", "gm200/gr/gpccs_bl.bin"),
    ("fecs_inst", "gp102/gr/fecs_inst.bin"),
    ("gpccs_inst", "gp102/gr/gpccs_inst.bin"),
    ("sw_ctx", "gp102/gr/sw_ctx.bin"),
    ("sw_nonctx", "gp102/gr/sw_nonctx.bin"),
    ("sw_bundle_init", "gp102/gr/sw_bundle_init.bin"),
    ("sw_method_init", "gp102/gr/sw_method_init.bin"),
]


def find(root, rel):
    for base in (os.path.join(root, "nvidia"), root):
        path = os.path.join(base, rel)
        if os.path.isfile(path):
            return os.path.abspath(path)
    sys.exit("missing firmware blob: %s under %s" % (rel, root))


def main():
    if len(sys.argv) != 3:
        sys.exit("usage: gen_gp10x_blobs.py FIRMWARE_DIR OUT.inc")
    root, out = sys.argv[1], sys.argv[2]
    if not root or not os.path.isdir(root):
        sys.exit("FIRMWARE must name the linux-firmware directory")
    licence = os.path.join(root, "LICENCE.nvidia")
    if not os.path.isfile(licence):
        sys.exit("missing LICENCE.nvidia in %s" % root)
    shipped = os.path.join(os.path.dirname(os.path.abspath(out)), "LICENCE.nvidia")
    shutil.copyfile(licence, shipped)
    lines = []
    for name, rel in BLOBS:
        lines += ["align 16, db 0", "gp10x_fw_%s:" % name,
                  '    incbin "%s"' % find(root, rel), "gp10x_fw_%s_end:" % name]
    lines += ["align 16, db 0", "gp10x_fw_licence:", '    incbin "%s"' % shipped, "gp10x_fw_licence_end:"]
    with open(out, "w") as fh:
        fh.write("\n".join(lines) + "\n")


main()
