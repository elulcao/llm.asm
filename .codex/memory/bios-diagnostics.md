The BIOS say macro replaces RDI with a string pointer and AL is used by puts.

**Why:** A physical readback address in RDI can be misreported as a payload string address.

**How to apply:** Diagnostic values in RDI and RAX must be saved before say is invoked. The calling convention is defined in 00-engine/baremetal/bios/platform.inc.

[[MEMORY]]
