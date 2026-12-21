## ADDED Requirements

### Requirement: Network build isolation
The network stack SHALL be included only in builds that request it, and the image SHALL fail to build when network BSS overlaps the model region.

#### Scenario: Default build
- **WHEN** the default recovery image is built
- **THEN** no network code is included

#### Scenario: Overlapping BSS
- **WHEN** `bss_end` reaches `QWEN_BASE`
- **THEN** the build fails

### Requirement: Ethernet identity on hardware
The BCM5761 probe SHALL report chip revision, firmware mailbox state and management firmware flags on screen.

#### Scenario: Network command
- **WHEN** `/network` is entered on the T5500
- **THEN** the BCM5761 identity, BAR0 and link state are shown

### Requirement: Address
The BCM5761 driver SHALL hold the IPv4 address `192.168.1.81` and answer ARP for it.

#### Scenario: Wired LAN
- **WHEN** the cable is connected and a LAN host pings `192.168.1.81`
- **THEN** the T5500 replies and `/network` shows the address

### Requirement: OpenAI-compatible endpoint
The T5500 SHALL serve `/v1/models` and `POST /v1/chat/completions` on TCP 80 using the local model.

#### Scenario: Chat completion over the LAN
- **WHEN** a LAN client posts a short chat completion with `stream:true`
- **THEN** SSE tokens stream back and the dashboard shows Generated counting up

#### Scenario: Oversized request
- **WHEN** a request exceeds the 1024-token window
- **THEN** an HTTP error is returned and the chat stays responsive

### Requirement: Wi-Fi access without a native driver
Wi-Fi SHALL be reached through an Ethernet bridge or an add-in NIC with an existing driver.

#### Scenario: Bridged link
- **WHEN** a client-mode bridge is connected to the BCM5761 port
- **THEN** the chat completion scenario passes unchanged
