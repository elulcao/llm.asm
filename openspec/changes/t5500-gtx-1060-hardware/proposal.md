## Why

The revised BIOS chat layout and automatic context restart are verified only in the renderer test and under QEMU. The last hardware baseline on the Dell T5500 (GTX 1060, GP106) predates those changes. A tracked list separates verified items from pending ones.

## What Changes

- A hardware verification checklist is tracked for the T5500 recovery image (legacy BIOS, Qwen3 0.6B Q8_0).
- Evidence is recorded per step with a status of done or pending.
- Open anomalies are listed with the condition that closes each one.
- The T5500 serves an OpenAI-compatible endpoint at `192.168.1.81` on TCP 80 from the legacy BIOS image: network build option, polled BCM5761 Ethernet driver and the existing `net/http_openai.inc` server (sections 7 to 11).
- Both Xeon sockets and the full RAM are used: AP startup, a shared work queue, row-split CPU projections and a larger memory map (section 12).
- Wi-Fi is delivered through an Ethernet bridge or an add-in NIC with an existing driver. A native AX200 driver is out of scope.
- No source changes are included in the verification sections unless a failed check requires a fix, which is then tracked as a separate change.

## Capabilities

### New Capabilities

- `bios-chat-hardware`: acceptance criteria for the Pascal BIOS chat dashboard on physical GP106 hardware.
- `bios-remote-inference`: acceptance criteria for network bring-up and serving inference from the legacy BIOS image.

### Modified Capabilities

None.

## Impact

- Reference document: `00-engine/kernels/sm61/README.md` (sections "Dashboard verification" and "Hardware verification").
- Affected code under verification: `bios/dashboard.inc`, `bios/vbe.inc`, `bios/qwen.inc`.
- Hardware: Dell T5500, GTX 1060 6144 MiB, VBE 1024x768 through BAR3.
- Network code: `hal/net_ops.inc`, `hal/net_layout.inc`, `hal/net_pci_ids.inc`, `drivers/net_bcm5761/`, `bios/hal.inc`, `bios/payload.asm`, `bios/qwen_build.py`, `bios/qwen_commands.inc`, `net/http_openai.inc`, `tests/net_qemu.py`.
- Network hardware: Broadcom BCM5761 (`14e4:1681`), Intel AX200 (`8086:2723`), a wired LAN and a client on it. No credential is committed.
- Network limits: the context window is 1024 tokens and the model is 0.6B, so agent tools with long system prompts or tool calling are out of scope.
