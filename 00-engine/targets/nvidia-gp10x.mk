# Target profile: NVIDIA Pascal GP10x (SM61)
# Target SKU: GTX 1060 6GB (GP106, PCI 10de:1c03) on a Dell Precision T5500.
# Status: driver is blind-written (see baremetal/drivers/nvidia_gp10x/SPEC.md); GP10X_UNV_* constants are hardware-unconfirmed.
# Build: make -C 00-engine/baremetal TARGET=nvidia-gp10x FIRMWARE=<linux-firmware dir> build/BOOTX64.EFI
# FIRMWARE must hold nvidia/{gp102,gp106,gm200}/... and LICENCE.nvidia; blobs are embedded unmodified.

TARGET_NAME       := nvidia-gp10x
GPU_VENDOR        := nvidia
GPU_ISA           := sm61
GPU_DRIVER        := nvidia_gp10x
# GSP_FIRMWARE names the linux-firmware tree, not a GSP ELF; Pascal has no GSP.
GSP_FIRMWARE      ?=
# QWEN35_ENGINE is omitted: kernels/sm61 carries no qwen35-moe or dense pack.
BAREMETAL_DEFINES := -DGPU_TARGET_GP10X -DNO_GSP_BLOBS
