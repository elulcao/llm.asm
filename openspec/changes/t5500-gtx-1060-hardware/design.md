## Context

The T5500 baseline reported `VBE 1024 x 768   BAR3`, ten cached layers, about 1.5 tok/s and a correct reply to `Say hello.`. The dashboard, chat budget and automatic restart were revised afterwards. Hardware evidence is photographic, so each criterion is stated in terms visible on screen.

## Decisions

- One change tracks verification only. A failing check opens a separate fix change that references the failed task number.
- Task status follows evidence. A step is marked done only when a photo shows the expected output.
- Photos and prompts are stored outside the repository. Only the findings are recorded in `tasks.md`.

- A capture counts only for the build it shows. Builds that predate the revised chat are identified by a decode chart label other than `0 to 4 tok/s`, by `Context full. Shorten input or use /reset.` instead of an automatic restart, or by an unsuggested command typo. Such captures do not close tasks in sections 2 to 5.

## Risks and open questions

- The GPU launch counter is expected to increase monotonically within a boot. A decrease between observations indicates a reset, a different boot or a defect.
- A reply that stays in REPLYING with one generated token is either normal slow decode or a stall. A later capture of the same reply distinguishes the two.
- Decode speed is displayed after the second output token. A capture with speed shown is needed for the throughput check.

## Network context

The existing stack under `net/` and the e1000 and rtl8168h drivers were written for the UEFI loader. `net_init` in `hal/net_ops.inc` relies on loader symbols (`net_ecam`, `bar_lengths`). The BIOS payload runs in long mode with 4 GiB identity-mapped and the model at 64 MiB. Register-level details below follow Linux tg3 and FreeBSD if_bge and are unverified for this chip.

## Network decisions

- Ethernet first. A native AX200 driver (firmware load, 802.11, WPA2 with PBKDF2-SHA1 and CCMP) is estimated at 10k+ lines and is excluded. Wi-Fi is reached through a client-mode bridge on the BCM5761 port, or an add-in 82574L or RTL8111H card, whose drivers' behavior on this hardware is unverified.
- BCM5761 uses private rings (standard RX 16 KiB, return 16 KiB, send 8 KiB, 80-byte status block). The 16-byte descriptor layout in `hal/net_layout.inc` does not fit tg3 32-byte RX descriptors.
- BCM5761 bring-up order: PCI misc host control, firmware mailbox magic and core reset, memory arbiter enable, firmware handshake, GRC and DMA mode, buffer manager, ring control blocks, host coalescing and DMA engines, MAC modes, MAC address and PHY link. ASF or APE management firmware presence is checked first.
- BAR0 is mapped as 64 KiB uncached. `bcm5761_map` maps one page.
- Network BSS is about 1.9 MiB, placed between `BIOS_PAYLOAD_ADDR` (1 MiB) and `QWEN_BASE` (64 MiB). The build asserts `bss_end < QWEN_BASE`.
- The T5500 is the server. `net/http_openai.inc` (TCP 80 on the T5500 BIOS image via `BIOS_NET_PORT`, 8080 by default, `/v1/models`, `POST /v1/chat/completions`, SSE or JSON) is reused and its generation callback is bound to the BIOS `qwen` path. No HTTP client is built.
- The address is `192.168.1.81`, set statically in the build profile. Requests that exceed the 1024-token window are rejected with an HTTP error instead of truncated.
- Cleartext HTTP on a trusted LAN. An optional bearer token is a build-time value and is never committed.
- Machine commands live in `profiles/t5500-gtx1060.mk` (`make t5500`, `make t5500-img`, `make t5500-net`) and the root `Makefile` carries only `-include profiles/*.mk`, so upstream merges stay conflict free. Core network code stays in shared paths under `net/`, `hal/` and `drivers/`.

## Network testing

- QEMU with e1000: `BOOT_BIOS` net init, ARP, TCP, then an HTTP request from the host against the guest endpoint through slirp port forwarding. `tests/net_qemu.py` needs a SeaBIOS mode.
- Mock-MMIO native test for BCM5761 ring indexing, in the style of `tests/native_rtl8168h.asm`.
- Hardware only: tg3 reset and handshake, PHY link, DMA tuning, throughput.

## Network risks

- QEMU upstream has no tg3 model (unverified), so the driver is first exercised on the T5500.
- A reset sequence that omits the management firmware pause can hang the NIC.
- Prompts and replies cross the LAN in cleartext HTTP.
- Claude Code (Anthropic Messages API) and Codex (OpenAI Responses and chat completions) are served natively by the BIOS NET build on the common port, with prompts up to the 8192 token context; the request body limit is 64 KiB with 60 KiB of decoded message text.

## Client configuration

The server speaks OpenAI Chat Completions, OpenAI Responses (`POST /v1/responses`) and Anthropic Messages (`POST /v1/messages`, `POST /v1/messages/count_tokens`, `HEAD`/`GET /api/hello`). Text only; tool definitions are ignored on the Responses and Messages routes. The stable model id is `qwen3-0.6b`. Authentication accepts `Authorization: Bearer <token>` or `x-api-key: <token>`.

- Headless token: a 32 character token from `[A-Za-z0-9._-]` is embedded at build time through `NET_TOKEN` (or `qwen_build.py --token`, or `T5500_TOKEN` in `profiles/t5500-gtx1060.mk`). The value is read from the environment, never echoed, and only lands in the local build image. Unset keeps the boot-time random token.
- Codex, `~/.codex/config.toml`:

```toml
model = "qwen3-0.6b"
model_provider = "t5500"

[model_providers.t5500]
name = "T5500"
base_url = "http://192.168.1.81/v1"
wire_api = "responses"
env_key = "T5500_TOKEN"
```

- Claude Code, environment:

```sh
export ANTHROPIC_BASE_URL=http://192.168.1.81
export ANTHROPIC_AUTH_TOKEN="$T5500_TOKEN"
export ANTHROPIC_MODEL=qwen3-0.6b
export CLAUDE_CODE_DISABLE_NONESSENTIAL_TRAFFIC=1
```

- Limits: request text above 16 KiB per message or 24 KiB total is rejected with 400/413, which excludes the stock Claude Code and Codex system prompts. Generation routes answer 503 until the engine is bound (task 8.3).
