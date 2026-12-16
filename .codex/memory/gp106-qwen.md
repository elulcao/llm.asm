The GP106 BIOS recovery image was verified with Qwen3 0.6B Q8, ten cached layers and staged weights. All three projection widths passed without a reported SSE2 fallback.

**Why:** A complete greedy response was generated with this configuration.

**How to apply:** This configuration can be used as a hardware baseline for changes to VRAM placement or staging. Details are recorded in 00-engine/kernels/sm61/README.md.

[[bios-diagnostics]]

The Pascal BIOS dashboard is assembled with BIOS_FB_ONLY. Only the drawing and formatting routines are shared with the UEFI HUD.

**Why:** The framebuffer is supplied by VBE and Ampere sensor routines depend on a different driver.

**How to apply:** Screen geometry is bounded in bios/vbe.inc. Changes to those bounds must be checked against ui_buf in bios/dashboard.inc and the padded framebuffer test.

[[bios-diagnostics]]

The GP106 framebuffer offset is computed from PCI BIOS BAR1 when available. Standard QEMU VGA at 0xFD000000 was rejected by an unconditional 256 MiB alignment assumption.

**Why:** A physical framebuffer address alone does not establish its offset within a GPU aperture.

**How to apply:** The VBE handoff at 0xA300 can be checked in QEMU with standard VGA for graphics and Cirrus for text fallback. GPU execution requires GP106.

[[bios-diagnostics]]

The BIOS chat dashboard uses ui_active for console dispatch. A zero framebuffer address selects the VGA renderer after cache setup.

**Why:** Checking only the framebuffer address bypasses the text dashboard and token counters on systems without a compatible VBE mode.

**How to apply:** Both display paths should be exercised with /display and /context. Command dispatch precedes tokenization in bios/qwen.inc.

[[bios-diagnostics]]
