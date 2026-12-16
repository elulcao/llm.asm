# Pascal GP106 (SM61) kernel pack skeleton. Built only with NASM; see README.md.

NASM      := nasm
BUILD     := build
NASMFLAGS := -Werror -f elf64 -I.

.PHONY: all test clean

all: $(BUILD)/kernels_sm61.o

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/%.o: %.asm sass_sm61.inc | $(BUILD)
	$(NASM) $(NASMFLAGS) -o $@ $<

test: all
	python3 test_transformer.py
	python3 test_q8.py
	python3 test_sm61.py $(NASM)

clean:
	rm -rf $(BUILD)
