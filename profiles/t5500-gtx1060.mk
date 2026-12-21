# Dell T5500 + GTX 1060 (GP106, SM61) legacy BIOS chat profile.
# Usage: make t5500 [FIRMWARE=<linux-firmware dir>] [DRIVE=disk4|sdb]
# FIRMWARE defaults to the shared cache path. DRIVE is auto-detected when exactly one USB disk is attached.
T5500_FIRMWARE ?= $(HOME)/.cache/llm.asm/firmware/linux-firmware
T5500_IMAGE := 00-engine/baremetal/build/qwen/t5500.img
T5500_MODEL := models/qwen3-4b-q4_0.asmbin

T5500_IP ?= 192.168.1.81
T5500_GW ?= 192.168.1.1
T5500_PORT ?= 80
# A private build/qwen/t5500.token is reused unless T5500_TOKEN is supplied.
T5500_TOKEN ?=
export T5500_TOKEN

.PHONY: t5500 t5500-img t5500-net t5500-write gtx-1060-t5500
.PHONY: t5500-check
t5500-check:
	cd 00-engine/baremetal && python3 bios/t5500_check.py "$(T5500_IP)" "$(T5500_PORT)"

t5500-img: $(T5500_MODEL)
	$(MAKE) -B -C 00-engine/baremetal USE_DOCKER=0 TARGET=nvidia-gp10x FIRMWARE="$(abspath $(or $(FIRMWARE),$(T5500_FIRMWARE)))" build/gp10x_blobs.inc build/sm61_decoder.bin
	cd 00-engine/baremetal && NET_TOKEN="$$T5500_TOKEN" python3 bios/qwen_build.py --model "$(abspath $(T5500_MODEL))" --recovery --tuned --net --ip "$(T5500_IP)" --gw "$(T5500_GW)" --port "$(T5500_PORT)"

t5500: t5500-img
t5500 t5500-write:
	./buildusb-writeusb.sh --image "$(T5500_IMAGE)" "$(DRIVE)"

gtx-1060-t5500: t5500
t5500-net: t5500
