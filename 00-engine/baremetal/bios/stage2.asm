; Stage 2: E820, A20, payload load above 1 MiB, identity paging and the switch to long mode.
%include "bios/bios.inc"
bits 16
org BIOS_S2_ADDR
    cli
    xor ax,ax
    mov ds,ax
    mov es,ax
    mov ss,ax
    mov sp,0x7c00
    sti
    mov [drive],dl
    mov si,msg_banner
    call print16
    call e820
    call a20
    call cpu_check
    call load_payload
%ifdef QWEN_BYTES
    ; The model and heap must fit within a single E820 RAM extent.
    mov ecx,[BIOS_E820_COUNT]
    mov di,BIOS_E820_ENTRIES
.range:
    cmp dword [di+16],1
    jne .next
    cmp dword [di+4],0
    jne .next
    mov eax,[di]
    cmp eax,0x4000000
    ja .next
    cmp dword [di+12],0
    jne .load
    add eax,[di+8]
    jc .load
    cmp eax,QWEN_LIMIT
    jae .load
.next:
    add di,24
    dec ecx
    jnz .range
    mov si,msg_ram
    jmp fatal
.load:
%ifdef QWEN_MIRROR
    mov si,msg_recovery
    call print16
%endif
    mov si,msg_model
    call print16
    mov dword [next_lba],QWEN_LBA
    mov word [read_phase],msg_model_error
    mov dword [dst],0x4000000
    mov dword [left],(QWEN_BYTES+511)/512
    call load_payload.chunk
    call vbe_select
%endif
    jmp enter_long

e820:
    xor ebx,ebx
    xor bp,bp
    mov di,BIOS_E820_ENTRIES
.next:
    mov dword [di+20],1
    mov eax,0xe820
    mov edx,0x534d4150
    mov ecx,24
    int 0x15
    jc .done
    cmp eax,0x534d4150
    jne .done
    cmp ecx,20
    jb .skip
    je .keep
    test byte [di+20],1
    jz .skip
.keep:
    mov eax,[di+8]
    or eax,[di+12]
    jz .skip
    inc bp
    add di,24
    cmp bp,BIOS_E820_MAX
    jae .done
.skip:
    test ebx,ebx
    jnz .next
.done:
    movzx eax,bp
    mov [BIOS_E820_COUNT],eax
    test eax,eax
    jnz .ret
    mov si,msg_e820
    jmp fatal
.ret:
    ret

a20:
    call a20_test
    jnz .ok
    mov ax,0x2401
    int 0x15
    call a20_test
    jnz .ok
    in al,0x92
    and al,0xfe
    or al,2
    out 0x92,al
    mov cx,0xffff
.wait:
    call a20_test
    jnz .ok
    loop .wait
    mov si,msg_a20
    jmp fatal
.ok:
    ret

; ZF set when the 1 MiB address wrap is still active (A20 off).
a20_test:
    push es
    mov ax,0xffff
    mov es,ax
    mov ax,[0x7dfe]
    not ax
    mov [0x7dfe],ax
    cmp [es:0x7e0e],ax
    not ax
    mov [0x7dfe],ax
    pop es
    ret

cpu_check:
    mov eax,0x80000000
    cpuid
    cmp eax,0x80000001
    jb .bad
    mov eax,0x80000001
    cpuid
    bt edx,29
    jnc .bad
    bt edx,26
    setc [gb_pages]
    ret
.bad:
    mov si,msg_cpu
    jmp fatal

; The first payload sector starts with its total sector count.
load_payload:
    mov dword [next_lba],BIOS_PAYLOAD_LBA
    mov ax,1
    call read_dap
    mov ax,BIOS_BOUNCE_SEG
    mov fs,ax
    mov eax,[fs:0]
    mov [left],eax
    mov dword [dst],BIOS_PAYLOAD_ADDR
.chunk:
    mov eax,[left]
    cmp eax,[read_limit]
    jbe .count
    mov eax,[read_limit]
.count:
    call read_dap
    call enter_unreal
    push ds
    mov ax,BIOS_BOUNCE_SEG
    mov ds,ax
    xor esi,esi
    mov edi,[cs:dst]
    movzx ecx,word [cs:requested]
    shl ecx,7
    cld
    a32 rep movsd
    mov [cs:dst],edi
    pop ds
    sti
    movzx eax,word [requested]
    add [next_lba],eax
    sub [left],eax
%ifdef QWEN_BYTES
    jz .loaded
    test dword [dst],0xffffff
    jnz .chunk
    mov si,msg_progress
    call print16
    jmp .chunk
.loaded:
%else
    ja .chunk
%endif
    ret

read_dap:
    mov [requested],ax
.size:
%ifdef QWEN_MIRROR
    mov dword [copy_offset],0
.copy:
%endif
    mov byte [attempts],3
.retry:
    ; The packet may be modified by firmware even on a failed transfer.
    mov word [dap],16
    mov ax,[requested]
    mov [dap_n],ax
    mov dword [dap+4],BIOS_BOUNCE_SEG << 16
    mov eax,[next_lba]
%ifdef QWEN_MIRROR
    add eax,[copy_offset]
%endif
    mov [dap_lba],eax
    mov dword [dap_lba+4],0
    push ds
    pop es
    mov si,dap
    mov dl,[drive]
    mov ah,0x42
    push ds
    stc
    int 0x13
    pop ds
    sti
    cld
    jc .fail
    mov ax,[requested]
    cmp [dap_n],ax
    jne .short
%ifdef QWEN_MIRROR
    cmp dword [copy_offset],0
    je .ok
    mov si,msg_recovered
    call print16
.ok:
%endif
    ret
.short:
    mov ah,0xff
.fail:
    mov [status],ah
    xor ah,ah
    mov dl,[drive]
    push ds
    int 0x13
    pop ds
    sti
    cld
    dec byte [attempts]
    jnz .retry
%ifdef QWEN_MIRROR
    ; Only the disk address is redirected. The destination and logical cursor are unchanged.
    cmp word [read_phase],msg_model_error
    jne .reduce
    cmp dword [copy_offset],0
    jne .reduce
    mov dword [copy_offset],QWEN_MIRROR-QWEN_LBA
    jmp .copy
.reduce:
%endif
    cmp word [requested],1
    je .report
    ; The same LBA is retried with a smaller buffer before any data is copied.
    shr word [requested],1
    movzx eax,word [requested]
    mov [read_limit],eax
    jmp .size
.report:
    mov si,[read_phase]
    call print16
    mov eax,[next_lba]
%ifdef QWEN_MIRROR
    add eax,[copy_offset]
%endif
    call hex32_16
    mov si,msg_status
    call print16
    movzx eax,byte [status]
    call hex32_16
    mov si,msg_drive
    call print16
    movzx eax,byte [drive]
    call hex32_16
    jmp hang16

hex32_16:
    mov cx,8
.digit:
    rol eax,4
    push eax
    push cx
    and al,15
    cmp al,10
    jb .number
    add al,'A'-'0'-10
.number:
    add al,'0'
    mov bx,7
    mov ah,0x0e
    int 0x10
    pop cx
    pop eax
    loop .digit
    ret

fatal:
    call print16
    jmp hang16

; Loads a flat 4 GiB limit into ES and returns to real mode with interrupts off.
enter_unreal:
    cli
    lgdt [gdtr]
    mov eax,cr0
    or al,1
    mov cr0,eax
    mov bx,0x10
    mov es,bx
    and al,0xfe
    mov cr0,eax
    ret

enter_long:
    cli
    lgdt [gdtr]
    mov eax,cr0
    or al,1
    mov cr0,eax
    jmp dword 0x08:pm32

%include "bios/print16.inc"
%ifdef QWEN_BYTES
%include "bios/vbe.inc"
%endif

bits 32
pm32:
    mov ax,0x10
    mov ds,ax
    mov es,ax
    mov ss,ax
    mov esp,0x7c00
    mov edi,BIOS_PML4
    mov ecx,0x6000/4
    xor eax,eax
    rep stosd
    mov dword [BIOS_PML4],BIOS_PDPT|3
    xor ecx,ecx
    cmp byte [gb_pages],0
    je .pd2m
.leaf1g:
    mov eax,ecx
    shl eax,30
    or eax,0x83
    mov [BIOS_PDPT+ecx*8],eax
    inc ecx
    cmp ecx,4
    jb .leaf1g
    jmp .paging
.pd2m:
    mov eax,ecx
    shl eax,12
    add eax,BIOS_PD|3
    mov [BIOS_PDPT+ecx*8],eax
    inc ecx
    cmp ecx,4
    jb .pd2m
    xor ecx,ecx
.leaf2m:
    mov eax,ecx
    shl eax,21
    or eax,0x83
    mov [BIOS_PD+ecx*8],eax
    inc ecx
    cmp ecx,2048
    jb .leaf2m
.paging:
    mov eax,cr4
    or eax,0x20
    mov cr4,eax
    mov eax,BIOS_PML4
    mov cr3,eax
    mov ecx,0xc0000080
    rdmsr
    or eax,0x100
    wrmsr
    mov eax,cr0
    or eax,0x80000000
    mov cr0,eax
    jmp 0x18:lm64

bits 64
lm64:
    mov eax,BIOS_PAYLOAD_ADDR+4
    jmp rax

align 8
gdt: dq 0,0x00cf9a000000ffff,0x00cf92000000ffff,0x00209a0000000000
gdtr: dw 31
    dd gdt
align 16
dap:
    db 16,0
dap_n: dw 0
    dw 0,BIOS_BOUNCE_SEG
dap_lba: dq 0
next_lba: dd 0
read_limit: dd BIOS_BOUNCE_SECTORS
%ifdef QWEN_MIRROR
copy_offset: dd 0
msg_recovery: db `Model recovery enabled, R = backup read\r\n`,0
msg_recovered: db 'R',0
%endif
requested: dw 0
read_phase: dw msg_read
attempts: db 0
status: db 0
left: dd 0
dst: dd 0
drive: db 0
gb_pages: db 0
msg_banner: db `llm.asm stage2\r\n`,0
msg_e820: db `no E820 map\r\n`,0
msg_a20: db `A20 failed\r\n`,0
msg_cpu: db `no long mode\r\n`,0
%ifdef QWEN_BYTES
msg_ram: db 'Insufficient contiguous RAM for Qwen model and heap',0
msg_progress: db '.',0
msg_model: db `Hold Shift for VGA text. Loading `
%ifdef QWEN_Q4
    db 'Q4_0'
%else
    db 'Q8_0'
%endif
    db ` model from disk...\r\n`,0
msg_model_error: db `\r\nModel disk read failed LBA=`,0
%endif
msg_read: db `\r\nPayload read failed LBA=`,0
msg_status: db ' status=',0
msg_drive: db ' drive=',0
times BIOS_S2_SECTORS*BIOS_SECTOR-($-$$) db 0
