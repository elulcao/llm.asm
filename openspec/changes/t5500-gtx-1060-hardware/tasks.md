## 0. Build identity

- [x] 0.1 Build under test is the revised build: decode chart label reads `0 to 4 tok/s`
- [x] 0.2 Revised-build markers are reachable: `Context full. Starting fresh without history.` notice and `Did you mean` command suggestion (sections 4 and 5)

## 1. Baseline (hardware, legacy BIOS, recovery image, revised build)

- [x] 1.1 Boot reaches READY with Qwen3 0.6B Q8_0, 28 layers, GTX1060 Pascal label
- [x] 1.2 `/display` reports `VBE 1024 x 768   BAR3`
- [x] 1.3 `/context` reports 0 / 1024 (revised build) with Prompt 0 and Generated 0
- [x] 1.4 All three Q8 projection widths checked (Widths checked 3), layer cache 159, VRAM 6144

At the initial prompt and after `/display` and `/context`, the dashboard showed `READY` and `SM61 GPU`. The GPU launch count was unchanged, all token counters were zero, and decode speed was pending.

## 2. Input editing

- [x] 2.1 Type across a row boundary, check wrap at spaces
- [x] 2.2 Backspace into the previous word, check reflow, cursor alignment and right border
- [x] 2.3 Check scrolling when the conversation exceeds the visible rows

## 3. Reply streaming (next step)

- [x] 3.1 Short prompt reaches REPLYING and streams the first token
- [x] 3.2 Short reply completes and returns to READY, decode speed displayed
- [x] 3.3 A prompt that yields a reply longer than 64 tokens streams to completion with readable punctuation
- [x] 3.4 Decode chart near 38 percent at 1.5 tok/s, numeric average shown
- [x] 3.5 Confirm no SSE2 fallback: dashboard Projections reads SM61 GPU

## 4. Context management

- [x] 4.1 Follow up prompts until capacity, fresh conversation notice is shown
- [x] 4.2 Next prompt after restart is answered
- [x] 4.3 Context bar color changes at 768 and 960 tokens, reset hint at 960
- [x] 4.4 Manual `/reset` clears counters and keeps visible text
- [x] 4.5 `/help` lists commands and the sampling prefix
- [x] 4.6 A one character typo of a command is suggested

## 5. VGA fallback

- [x] 5.1 Boot with Shift held, color VGA dashboard shown
- [x] 5.2 Short chat completes, `/display` and `/context` work

## 6. Open anomalies

- [x] 6.1 GPU launch counter never decreases within a boot. A decrease is traced to a reset path or a different boot (code: `ui_base` set once at boot in `bios/dashboard.inc:153`, counter is a monotonic submit count, a decrease implies a different boot)
- [x] 6.2 A reply that stays in REPLYING with one generated token is classified as slow decode or a stall using dashboard observation (startup greeting observed in flight with Generated 1 and later complete at READY, slow decode and not a stall; code: Generated 1 means the forward pass for token 2 is pending, `bios/qwen.inc:188-195`, the decode wait is bounded by `GP10X_WAIT_TSC` in `gp10x_chan.inc:344-360` and a timeout is checked at `qwen_gpu.inc:210-214`)
- [ ] 6.3 Captures and exact prompts recorded for any regression, fix changes opened per failed task

## 7. Network: build and BIOS init

- [x] 7.1 `BIOS_NET` build flag in `bios/qwen_build.py`, network code absent from default builds
- [x] 7.1a `make t5500-net` in `profiles/t5500-gtx1060.mk` builds the network image and writes the USB, `make t5500` stays network-free
- [x] 7.2 Boot-time halt when `bss_end` is not below `QWEN_BASE` (`bios/entry.inc`, network builds only)
- [x] 7.3 `BOOT_BIOS` branch in `net_init` (`hal/net_ops.inc`) with `net_tsc_per_ms` derived from `tsc_per_us`
- [x] 7.4 `BIOS_ETHERNET_DIAGNOSTICS` defined by the network build so `/network` is present
- [x] 7.5 Static address `192.168.1.81`, netmask `255.255.255.0` in the build profile

## 8. QEMU verification

- [ ] 8.1 `tests/net_qemu.py` boots SeaBIOS with an e1000 NIC
- [ ] 8.2 ARP and ping smoke test against the guest address
- [ ] 8.3 `net/http_openai.inc` bound to the BIOS `qwen` generation path
- [ ] 8.4 Host request completes `/v1/models` and a streamed `/v1/chat/completions`
- [ ] 8.5 Oversized request returns an HTTP error

## 9. BCM5761 driver

- [ ] 9.1 Read-only identity on hardware: chip revision, firmware mailbox, ASF or APE flags (photo of `/network`)
- [x] 9.2 BAR0 mapped as 64 KiB uncached
- [ ] 9.3 Reset, private rings, MAC address and link bring-up
- [ ] 9.4 Mock-MMIO native test for ring indexing
- [x] 9.5 `NET_SKU` entry and vtable in `hal/net_pci_ids.inc`

## 10. Hardware verification

- [x] 10.1 LAN host pings `192.168.1.81`
- [x] 10.2 HTTP request to port 80 `/health` answers
- [ ] 10.3 Streamed chat completion from a LAN client, dashboard counters move
- [ ] 10.4 Oversized request returns an error and local chat still works
- [ ] 10.5 Codex completes a prompt through /v1/responses
- [x] 10.6 Claude Code completes a prompt through /v1/messages

Headless capture of the 1 s diagnostic beacon (EtherType 0x88b5) from a LAN host: `sudo tcpdump -i IF -e -XX 'ether proto 0x88b5'`

## 11. Wi-Fi

- [ ] 11.1 Chat completion verified through a client-mode Ethernet bridge on the BCM5761 port
- [ ] 11.2 Optional: add-in 82574L or RTL8111H card validated as a fallback NIC
- [ ] 11.3 Native AX200 driver, deferred and out of scope

## 12. Multi-core and full RAM use

- [x] 12.1 Topology inventory on hardware: ACPI MADT processor count, x2APIC or xAPIC mode, per-socket memory ranges (SRAT), shown by a read-only `/cpu` command
- [x] 12.2 Memory map: E820 ranges above 4 GiB mapped, free RAM total shown on the dashboard
- [x] 12.3 AP startup (INIT, SIPI) with a real-mode trampoline below 1 MiB, per-core stacks and GDT, cores parked in a polled work loop
- [x] 12.4 Work queue and barrier primitive shared by all cores, mock test for ordering
- [x] 12.5 SSE2 projections split by rows across cores, output identical to the single-core path
- [x] 12.6 Model and KV cache placement uses the larger RAM budget, with NUMA-local allocation per socket where SRAT is present
- [x] 12.7 Dashboard shows active cores and RAM in use
- [ ] 12.8 Hardware: all cores start, decode speed measured against the single-core baseline, local chat and network serving unaffected

## 13. Larger Qwen3 models and VRAM residency

- [x] 13.1 Full layer and tied head allocation with partial layer caching and staging on allocation failure
- [x] 13.2 BIOS assembly and layout checks for 0.6B and 1.7B Q8_0 and Q4_0, and 4B Q4_0
- [x] 13.3 SM61 Q4_0 projections checked against scalar reference results in the instruction interpreter
- [ ] 13.4 Hardware verification of full residency, width checks and decode rate for the 0.6B Q8_0 baseline
- [ ] 13.5 Hardware verification of model CRC, full residency, two projection widths and chat for 1.7B Q8_0
- [ ] 13.6 Hardware verification of model CRC, full residency, three projection widths and chat for 4B Q4_0
- [x] 13.7 Hardware verification of staged SM61 projections and multi-turn chat for 4B Q4_0
- [x] 13.8 Recovery images built from pretrained 0.6B Q8_0, 1.7B Q8_0 and 4B Q4_0 exports. Both model copies and the embedded CRC32 were verified locally for each image.
- [ ] 13.9 Hardware verification of multicore SSE2 fallback for Q4_0
- [x] 13.10 Hardware verification of automatic backend selection and sustained 4B Q4_0 decode rate
