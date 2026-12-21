# Dell T5500 + GTX 1060 (GP106, SM61) legacy BIOS chat profile.
# Usage: make t5500 [FIRMWARE=<linux-firmware dir>] [DRIVE=disk4|sdb]
# FIRMWARE defaults to the shared cache path. DRIVE is auto-detected when exactly one USB disk is attached.
T5500_FIRMWARE ?= $(HOME)/.cache/llm.asm/firmware/linux-firmware
T5500_IMAGE := 00-engine/baremetal/build/qwen/qwen3-recovery.img

T5500_IP ?= 192.168.1.81
T5500_GW ?= 192.168.1.1
T5500_PORT ?= 80
# T5500_TOKEN (32 characters of A-Z a-z 0-9 . _ -) fixes the API token in the image; unset keeps the boot-time random token.
T5500_TOKEN ?=
T5500_NET_IMAGE := 00-engine/baremetal/build/qwen/qwen3-net-recovery.img

.PHONY: t5500 t5500-img t5500-net gtx-1060-t5500
t5500-img:
	$(MAKE) -B -C 00-engine/baremetal USE_DOCKER=0 FIRMWARE=$(abspath $(or $(FIRMWARE),$(T5500_FIRMWARE))) gp10x-qwen-fetch gp10x-qwen-recovery

t5500: t5500-img
	./buildusb-writeusb.sh --image $(T5500_IMAGE) $(DRIVE)

gtx-1060-t5500: t5500
t5500-net:
	NET_TOKEN="$$T5500_TOKEN" $(MAKE) -B -C 00-engine/baremetal USE_DOCKER=0 FIRMWARE=$(abspath $(or $(FIRMWARE),$(T5500_FIRMWARE))) NET=1 NET_IP=$(T5500_IP) NET_GW=$(T5500_GW) NET_PORT=$(T5500_PORT) gp10x-qwen-fetch gp10x-qwen-recovery
	./buildusb-writeusb.sh --image $(T5500_NET_IMAGE) $(DRIVE)
