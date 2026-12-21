; One coherent launch allocation is reused only after the system release has completed.
%define Q8_INPUT (ADD_DONE+64)
%define Q8_OUTPUT (Q8_INPUT+QWEN_K2*4)
%define Q8_ROWS 6144
%define Q8_CPU_CHUNK 16
%define Q8_SCRATCH (QWEN_K2*4)
%define Q8_STAGE_BYTES (128*3264)
%ifdef QWEN_Q4
%define QWEN_DEQUANT dequant_row_q4_0
%define QWEN_QUANT 'Q4'
%else
%define QWEN_DEQUANT dequant_row_q8_0
%define QWEN_QUANT 'Q8'
%endif

%macro Q8_UPLOAD_CODE 2
    mov edi,q8_%{1}_end-q8_%1
    mov esi,2
    call driver_alloc
    test rax,rax
    jz Q8_ALLOC_ERROR
    mov [q8_programs+%2*8],rax
    mov rdi,rax
    lea rsi,[q8_%1]
    mov ecx,(q8_%{1}_end-q8_%1)/8
    rep movsq
%endmacro

%ifdef QWEN_TUNED
%include "bios/qwen_vram.inc"
%define Q8_CACHE_MISS .cache_miss
%else
%define Q8_CACHE_MISS .stage
%endif

%ifdef QWEN_CACHE
align 8,db 0
q8_copy_code:
    S61_COPY_U32
q8_copy_end:
%endif

%ifdef QWEN_TUNED
%define Q8_ALLOC_ERROR q8_no_launch
q8_no_launch:
    mov byte [q8_why],GPU_ALLOC
    mov qword [q8_end],0
    jmp q8_select_backend
%else
%define Q8_ALLOC_ERROR qwen_alloc_error
%endif

q8_init:
    Q8_UPLOAD_CODE QWEN_K0,0
    Q8_UPLOAD_CODE QWEN_K1,1
%if QWEN_K2 != QWEN_K1
    Q8_UPLOAD_CODE QWEN_K2,2
%endif
    mov edi,Q8_OUTPUT+4*Q8_ROWS
%ifdef QWEN_CACHE
    lea rsi,[q8_copy_code]
    mov edx,q8_copy_end-q8_copy_code
%else
    xor edx,edx
%endif
    call gp10x_prepare_launch
    test rax,rax
    jz Q8_ALLOC_ERROR
    mov [q8_launch],rax
    mov word [rax+ADD_QMD+18*4+2],32
    mov byte [rax+ADD_QMD+123],16
    lea rsi,[rax+ADD_QMD]
    lea rdi,[q8_template]
    mov ecx,32
    rep movsq
    lea rsi,[rax+Q8_INPUT]
    mov [rax+ADD_CBUF+0x148],rsi
    lea rsi,[rax+Q8_OUTPUT]
    mov [rax+ADD_CBUF+0x150],rsi
    mov dword [rax+ADD_CBUF+0x158],-8
%ifdef QWEN_DIRECT
    jmp q8_select_backend
%else
%ifdef QWEN_TUNED
    call q8_prepare_weights
    cmp qword [q8_end],0
    je q8_select_backend
%endif
    mov edi,Q8_STAGE_BYTES
    mov esi,2
    call driver_alloc
    test rax,rax
    jz Q8_ALLOC_ERROR
    mov [q8_stage],rax
%ifdef QWEN_CACHE
%ifdef QWEN_TUNED
    mov r12,[q8_start]
%else
    ; The tied head and all layers are cached when the allocation fits.
    mov r12,[qwen_header+HDR_OFF_EMBED]
    mov rdi,[qwen_header+HDR_OFF_FINAL_NORM]
    sub rdi,r12
    xor esi,esi
    call driver_alloc
    test rax,rax
    jnz .allocated
    ; Only complete layers are retained when the full allocation fails.
    mov r12,[qwen_header+HDR_OFF_LAYERS]
    mov edi,[qwen_header+HDR_N_LAYERS]
    imul rdi,[qwen_header+HDR_LAYER_STRIDE]
.retry_bytes:
    call driver_alloc
    test rax,rax
    jnz .allocated
    sub rdi,[qwen_header+HDR_LAYER_STRIDE]
    jz .no_vram
    jmp .retry_bytes
.allocated:
    ; The copy kernel uses complete blocks and a single high address word per buffer.
    test edi,(4*VEC_THREADS)-1
    jnz .stage_only
    mov [q8_start],r12
    add rdi,r12
    mov [q8_end],rdi
    sub rax,r12
    mov [q8_weights],rax
%endif
    mov rbx,[q8_launch]
    xor r14d,r14d
.upload:
    mov r13,[q8_end]
    sub r13,r12
    mov eax,Q8_STAGE_BYTES
    cmp r13,rax
    cmova r13,rax
    lea rsi,[r12+QWEN_BASE]
    mov rdi,[q8_stage]
    mov rcx,r13
    shr ecx,3
    rep movsq
    mov rsi,[q8_stage]
    mov rdi,[q8_weights]
    add rdi,r12
    call .transfer
    jc .copy_failed
    ; Stale upload data is invalidated before the reverse transfer.
    mov rdi,[q8_stage]
    mov rcx,r13
    shr ecx,3
    xor eax,eax
    rep stosq
    mov rsi,[q8_weights]
    add rsi,r12
    mov rdi,[q8_stage]
    call .transfer
    jc .copy_failed
    lea rsi,[r12+QWEN_BASE]
    mov rdi,[q8_stage]
    mov rcx,r13
    shr ecx,2
    repe cmpsd
    jne .read_failed
    add r12,r13
    inc r14d
    test r14d,31
    jnz .next
    mov al,'.'
    call emit
.next:
    cmp r12,[q8_end]
    jb .upload
    call nl
%ifndef QWEN_TUNED
    mov rax,[q8_start]
    cmp rax,[qwen_header+HDR_OFF_EMBED]
    jne .partial
%endif
    say q8_resident
%ifdef QWEN_TUNED
    jmp q8_select_backend
%else
    ret
.partial:
    say q8_partial
    ret
.no_vram:
    mov byte [q8_why],1
    say q8_no_vram
    jmp .stage_only
%endif
.transfer:
    mov [rbx+ADD_CBUF+0x160],rsi
    mov [rbx+ADD_CBUF+0x168],rdi
    lea rsi,[q8_template]
    lea rdi,[rbx+ADD_QMD]
    mov ecx,32
    rep movsq
    mov eax,r13d
    shr eax,S61_BLOCK_SHIFT+2
    mov [rbx+ADD_QMD+12*4],eax
    mov word [rbx+ADD_QMD+18*4+2],VEC_THREADS
    mov qword [rbx+ADD_DONE],0
    call gp10x_submit_launch
    test eax,eax
    jz .pending
    cmp qword [rbx+ADD_DONE],1
    jne .pending
    clc
    ret
.pending:
    stc
    ret
.copy_failed:
    ; The arena is reserved indefinitely when a transfer has no valid release.
    mov byte [q8_why],2
    mov [q8_fail_addr],r12d
    call q8_report_transfer
%ifdef QWEN_DEMO
    jmp halt
%elifdef QWEN_TUNED
    jmp .stage_only
%else
    mov qword [q8_end],0
    mov byte [q8_cpu],1
    ret
%endif
.read_failed:
    mov byte [q8_why],3
    mov eax,[rsi-4]
    mov [q8_fail_exp],eax
    mov eax,[rdi-4]
    mov [q8_fail_act],eax
    sub rsi,QWEN_BASE+4
    mov [q8_fail_addr],esi
    call q8_report_mismatch
%endif
.stage_only:
    mov qword [q8_end],0
%ifdef QWEN_TUNED
    jmp q8_select_backend
%else
    say q8_staged
    ret
%endif
%endif

%ifdef QWEN_AUTO
%include "bios/qwen_auto.inc"
%endif

%ifdef QWEN_CACHE
q8_report_transfer:
    mov rbx,[q8_launch]
    say q8_copy_failed
    mov eax,[q8_fail_addr]
    call hex32
    mov rax,[rbx+ADD_CBUF+0x160]
    cmp rax,[q8_stage]
    jne .read
    say .upload
    mov eax,[rbx+ADD_CBUF+0x168]
    jmp .address
.read:
    say .download
    mov eax,[rbx+ADD_CBUF+0x160]
.address:
    call hex32
    call nl
    jmp sm61_launch_status
.upload: db ' write VRAM=',0
.download: db ' read VRAM=',0

q8_report_mismatch:
    say q8_read_failed
    mov eax,[q8_fail_addr]
    call hex32
    say k_expected
    mov eax,[q8_fail_exp]
    call hex32
    say k_actual
    mov eax,[q8_fail_act]
    call hex32
    jmp nl
%endif

; Shared transformer ABI is W, x, output, rows, columns in RDI, RSI, RDX, RCX, R8.
tp_matmul_q8_0:
    push rbx
    push rbp
    push r12
    push r13
    push r14
    push r15
    mov rbx,[q8_launch]
    mov r12,rdi
    sub r12,QWEN_BASE
    mov r13,rdx
    mov r14,rcx
    mov r15,r8
    mov rbp,r8
    shr rbp,4
%ifdef QWEN_Q4
    shr r8,1
%endif
    add rbp,r8
    xor eax,eax
    cmp r15,QWEN_K0
    je .width_ok
    inc eax
    cmp r15,QWEN_K1
    je .width_ok
%if QWEN_K2 != QWEN_K1
    inc eax
    cmp r15,QWEN_K2
    je .width_ok
%endif
    jmp .invalid
.width_ok:
    lea r8,[q8_programs]
    mov eax,[r8+rax*8]
    mov [q8_template+8*4],eax
    cmp r14,151936
    ja .invalid
    test r14,r14
    jz .invalid
    mov eax,QWEN_BYTES
    cmp r12,rax
    jae .invalid
    imul rcx,rbp
    add rcx,r12
    cmp rcx,rax
    ja .invalid
    mov [q8_x],rsi
    cmp byte [q8_cpu],0
    jne .cpu
    lea rdi,[rbx+Q8_INPUT]
    mov ecx,r15d
    rep movsd
.chunk:
    lea rsi,[q8_template]
    lea rdi,[rbx+ADD_QMD]
    mov ecx,32
    rep movsq
%ifdef QWEN_DIRECT
    lea rdx,[r12+QWEN_BASE]
%elifdef QWEN_CACHE
%ifdef QWEN_TUNED
    lea rdx,[r12+QWEN_BASE]
    cmp qword [q8_end],0
    je .mapped
%endif
    cmp r12,[q8_start]
    jb Q8_CACHE_MISS
    mov rax,r14
    imul rax,rbp
    add rax,r12
    cmp rax,[q8_end]
    ja Q8_CACHE_MISS
    mov rdx,[q8_weights]
    add rdx,r12
.mapped:
%endif
%ifndef QWEN_STAGE_ONLY
    mov eax,Q8_ROWS
    cmp r14,rax
    cmovb eax,r14d
%endif
%ifndef QWEN_AUTO
%ifdef QWEN_CACHE
    jmp .launch
%endif
.stage:
    ; Whole rows are staged in the coherent arena until the system release.
    mov eax,Q8_STAGE_BYTES
    xor edx,edx
    div ebp
    cmp r14,rax
    cmovb eax,r14d
    mov ecx,eax
    imul ecx,ebp
    shr ecx,3
    lea rsi,[r12+QWEN_BASE]
    mov rdi,[q8_stage]
    mov rdx,rdi
    rep movsq
%endif
.launch:
    mov [q8_count],eax
    mov [rbx+ADD_QMD+12*4],eax
    mov [rbx+ADD_CBUF+0x140],rdx
    mov qword [rbx+ADD_DONE],0
    mov ecx,eax
    lea rdi,[rbx+Q8_OUTPUT]
    mov eax,0x7fc00000
    rep stosd
    call gp10x_submit_launch
    test eax,eax
    jz .timeout
    cmp qword [rbx+ADD_DONE],1
%ifdef QWEN_TUNED
    jne .release_failed
%else
    jne .timeout
%endif
    ; The first and last rows of every chunk are checked against the host model.
    xor r10d,r10d
    call .check_row
    jc .bad_output
    mov r10d,[q8_count]
    dec r10d
    call .check_row
    jc .bad_output
    mov eax,r15d
    shr eax,9
    bts dword [q8_checked],eax
    jc .checked
    mov byte [ui_quiet],1
    say q8_width
    mov eax,r15d
    call hex32
    say q8_pass
    mov byte [ui_quiet],0
.checked:
    mov ecx,[q8_count]
    lea rsi,[rbx+Q8_OUTPUT]
    mov rdi,r13
.copy:
    lodsd
    mov edx,eax
    and edx,0x7fffffff
    cmp edx,0x7f800000
    jae .bad_output
    stosd
    dec ecx
    jnz .copy
    mov r13,rdi
    mov eax,[q8_count]
    sub r14,rax
    imul rax,rbp
    add r12,rax
    test r14,r14
    jnz .chunk
.return:
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbp
    pop rbx
    ret
; An outstanding GPU launch owns its buffers for the rest of the boot.
.cpu:
    lea rax,[r12+QWEN_BASE]
    mov [q8_mp],rax
    mov [q8_mp+16],r15
    mov rax,[q8_x]
    mov [q8_mp+24],rax
    mov [q8_mp+32],r13
%ifdef QWEN_TUNED
    cmp byte [q8_packed],0
    je .float
    mov rdi,rax
    mov rsi,r15
    call quantize_x_q8_0
    cmp byte [q8_packed],2
    jne .packed_ready
    mov rdi,r15
    call q4_pack_bytes
.packed_ready:
    cmp byte [q8_schedule],2
    jne .queue
    mov [q8_mp+8],r14
    lea rdi,[q8_static_job]
    lea rsi,[q8_mp]
    call smp_run_each
    jmp .completed
.queue:
    lea rdi,[q8_packed_job]
    jmp .dispatch
.float:
%endif
    cmp dword [smp_cores],2
    jb .cpu_solo
    mov [q8_mp+8],rbp
    mov dword [q8_mp+40],0
    lea rdi,[q8_cpu_job]
.dispatch:
    lea rsi,[q8_mp]
    mov rdx,r14
    mov ecx,Q8_CPU_CHUNK
%ifdef QWEN_TUNED
    cmp byte [q8_schedule],1
    jne .run
    mov ecx,64
.run:
%endif
    call smp_run
.completed:
    test eax,eax
%ifdef QWEN_TUNED
    jnz .invalid
    cmp byte [q8_packed],0
    je .float_done
    mov rdx,r14
%ifdef BIOS_Q4_PAIR
    cmp qword [q8_pair_stride],0
    je .scan
    add rdx,r14
.scan:
%endif
    xor ecx,ecx
.finite:
    mov eax,[r13+rcx*4]
    and eax,0x7fffffff
    cmp eax,0x7f800000
    jae .invalid
    inc rcx
    cmp rcx,rdx
    jb .finite
    jmp .return
.float_done:
%else
    jnz .cpu_solo
%endif
    cmp dword [q8_mp+40],0
    jne .invalid
    jmp .return
.cpu_solo:
    xor r10d,r10d
.cpu_row:
    call .reference
    movss [r13+r10*4],xmm0
    inc r10
    cmp r10,r14
    jb .cpu_row
    jmp .return
.reference:
    push r10
    mov rdi,r10
    imul rdi,rbp
    add rdi,r12
    add rdi,QWEN_BASE
    lea rsi,[q8_reference]
    mov rdx,r15
    call QWEN_DEQUANT
    lea rdi,[q8_reference]
    mov rsi,[q8_x]
    mov rdx,r15
    call dot_f32_avx2
    pop r10
    movd eax,xmm0
    and eax,0x7fffffff
    cmp eax,0x7f800000
    jae .invalid
    ret
.check_row:
    call .reference
    movd xmm1,eax
    addss xmm1,[q8_one]
    mulss xmm1,[q8_tolerance]
    movaps xmm2,xmm0
    subss xmm2,[rbx+Q8_OUTPUT+r10*4]
    movd eax,xmm2
    and eax,0x7fffffff
    movd edx,xmm1
    cmp eax,edx
    ja .mismatch
    clc
    ret
.mismatch:
    say q8_row
    mov eax,r10d
    call hex32
    say k_expected
    movd eax,xmm0
    call hex32
    say k_actual
    mov eax,[rbx+Q8_OUTPUT+r10*4]
    call hex32
    call nl
    stc
    ret
%ifdef QWEN_TUNED
.release_failed:
    mov byte [q8_why],GPU_RELEASE
    jmp .fallback
.cache_miss:
    mov byte [q8_why],GPU_CACHE_MISS
    jmp .fallback
%endif
.bad_output:
%ifdef QWEN_TUNED
    mov byte [q8_why],GPU_RESULT
%endif
%ifdef QWEN_AUTO
    ; The entire unfinished chunk is recomputed before its output can be consumed.
    jmp .fallback
%else
    jmp .invalid
%endif
.timeout:
    say q8_timeout
    call .diag
%ifdef QWEN_DEMO
    jmp halt
%else
%ifdef QWEN_TUNED
    mov byte [q8_why],4
.fallback:
    mov [q8_fail_addr],r12d
%else
.fallback:
    mov byte [q8_why],4
%endif
    mov byte [q8_cpu],1
    say q8_fallback
    jmp .cpu
%endif
.invalid:
    say q8_invalid
    call .diag
    jmp halt
.diag:
    mov eax,r15d
    call hex32
    say q8_remaining
    mov eax,r14d
    call hex32
    say q8_offset
    mov eax,r12d
    call hex32
    say q8_why_label
    movzx eax,byte [q8_why]
    call hex32
    say q8_end_label
    mov rax,[q8_end]
    call hex32
    say q8_ptr_label
    mov rax,[rbx+ADD_CBUF+0x140]
    shr rax,32
    call hex32
    mov eax,[rbx+ADD_CBUF+0x140]
    call hex32
    jmp sm61_launch_status

%ifdef QWEN_TUNED
q8_report_status:
    call ui_benchmark
    say ui_num
    call nl
    lea rdi,[ui_num]
    lea rsi,[.float_label]
    call ui_append_str
    mov rax,[q8_float_ticks]
    call ui_benchmark.ms
    lea rsi,[.packed_label]
    call ui_append_str
    mov rax,[q8_packed_ticks]
    call ui_benchmark.ms
    say ui_num
    call nl
    cmp byte [q8_has_ssse3],0
    je .schedules
    lea rdi,[ui_num]
    lea rsi,[.byte_label]
    call ui_append_str
    mov rax,[q8_byte_ticks]
    call ui_benchmark.ms
    say ui_num
    call nl
.schedules:
    cmp qword [q8_static_ticks],0
    je .tags
    lea rdi,[ui_num]
    lea rsi,[.wide_label]
    call ui_append_str
    mov rax,[q8_wide_ticks]
    call ui_benchmark.ms
    lea rsi,[.static_label]
    call ui_append_str
    mov rax,[q8_static_ticks]
    call ui_benchmark.ms
    cmp qword [q8_numa_ticks],0
    je .show
    lea rsi,[.numa_label]
    call ui_append_str
    mov rax,[q8_numa_ticks]
    call ui_benchmark.ms
.show:
    say ui_num
    call nl
    cmp byte [q8_schedule],2
    je .fixed
    cmp byte [q8_schedule],1
    je .wide
    say .default_rows
    jmp .placement
.fixed:
    say .static_rows
    jmp .placement
.wide:
    say .wide_rows
.placement:
    cmp byte [q8_numa],0
    je .newline
    say .local_rows
.newline:
    call nl
.tags:
%ifdef BIOS_Q4_PAIR
    cmp qword [q8_serial_ticks],0
    je .link_status
    lea rdi,[ui_num]
    lea rsi,[.serial_label]
    call ui_append_str
    mov rax,[q8_serial_ticks]
    call ui_benchmark.ms
    lea rsi,[.pair_label]
    call ui_append_str
    mov rax,[q8_pair_ticks]
    test rax,rax
    jz .mismatch
    call ui_benchmark.ms
    cmp byte [q8_pair_enabled],0
    je .print_pair
    lea rsi,[.pair_used]
    jmp .append_pair
.mismatch:
    lea rsi,[.pair_error]
.append_pair:
    call ui_append_str
.print_pair:
    say ui_num
    call nl
    jmp .link_status
.serial_label: db 'Prefill ms serial ',0
.pair_label: db ' pair ',0
.pair_used: db ' selected',0
.pair_error: db 'mismatch, serial selected',0
.link_status:
%endif
    cmp dword [q8_link],0
    je .framebuffer
    say .link_gen
    mov esi,[q8_link]
    and esi,15
    call cmd_decimal
    say .lanes
    mov esi,[q8_link]
    shr esi,4
    call cmd_decimal
    call nl
.framebuffer:
    cmp byte [q8_fb_sampled],0
    je .tag_error
    say .remap
    mov eax,[q8_fb_remap]
    call hex32
    say .mode
    mov eax,[q8_fb_mode]
    call hex32
    call nl
.tag_error:
    cmp dword [q8_tag_addr],0
    je .selection
    say .bad_tag
    mov eax,[q8_tag_addr]
    call hex32
    say .decoded
    mov eax,[q8_tag_read]
    call hex32
    call nl
.selection:
    movzx eax,byte [q8_why]
    cmp eax,2
    je .transfer
    cmp eax,3
    je q8_report_mismatch
    test eax,eax
    jnz .failure
    cmp byte [q8_cpu],0
    jne .cpu
    cmp qword [q8_end],0
    jne .cached
    say .host_ok
    ret
.cached:
    say .gpu_ok
    ret
.cpu:
    cmp byte [q8_packed],2
    je .bytes
    cmp byte [q8_packed],1
    je .packed
    say .cpu_ok
    ret
.packed:
    say .packed_ok
    ret
.bytes:
    say .byte_ok
    ret
.transfer:
    push rbx
    call q8_report_transfer
    pop rbx
    ret
.failure:
    lea rdi,[.reasons]
    movsxd rax,dword [rdi+rax*4]
    add rdi,rax
    call puts
    mov al,[q8_why]
    cmp al,4
    je .launch
    cmp al,GPU_RELEASE
    je .launch
    cmp al,GPU_RESULT
    je .offset
    cmp al,GPU_CACHE_MISS
    jne .done
    jmp .offset
.launch:
    call .offset
    push rbx
    mov rbx,[q8_launch]
    call sm61_launch_status
    pop rbx
    ret
.offset:
    say q8_offset
    mov eax,[q8_fail_addr]
    call hex32
    jmp nl
.done:
    jmp nl
.host_ok: db `SM61 projections selected using system RAM.\r\n`,0
.gpu_ok: db `SM61 projections selected.\r\n`,0
.float_label: db 'SSE2 ms FP ',0
.packed_label: db ' Q8 ',0
.byte_label: db 'SSSE3 ms Q8 ',0
.wide_label: db 'CPU ms 64 rows ',0
.static_label: db ' static ',0
.numa_label: db ' NUMA best ',0
.default_rows: db 'CPU schedule 16 rows',0
.wide_rows: db 'CPU schedule 64 rows',0
.static_rows: db 'CPU schedule static',0
.local_rows: db ' with NUMA copy',0
.cpu_ok: db `SSE2 FP32 selected by benchmark.\r\n`,0
.packed_ok: db `SSE2 Q8 selected by benchmark.\r\n`,0
.byte_ok: db `SSSE3 Q8 selected by benchmark.\r\n`,0
.link_gen: db 'PCIe Gen',0
.lanes: db ' x',0
.remap: db 'FB 100C14=',0
.mode: db ' 100C80=',0
.decoded: db ' decoded=',0
.reasons:
    dd 0,q8_no_vram-.reasons,0,0
    dd .timeout-.reasons,.range-.reasons,.space-.reasons,.bad_tag-.reasons
    dd .slot-.reasons,.flush-.reasons,.host_space-.reasons,.host_map-.reasons
    dd .host_flush-.reasons,.result-.reasons,.miss-.reasons,.alignment-.reasons
    dd .table_read-.reasons,.release-.reasons,.runlist-.reasons
    dd .init-.reasons,.self_test-.reasons,.alloc-.reasons
.init: db 'GPU initialization failed. CPU active.',0
.self_test: db 'GPU self-test failed. CPU active.',0
.alloc: db 'GPU launch allocation failed. CPU active.',0
.runlist: db 'GPU runlist timeout (7/0x76). CPU active.',0
.table_read: db 'GPU VRAM page table readback failed',0
.release: db 'GPU projection invalid release',0
.timeout: db 'GPU projection timeout',0
.range: db 'GPU VRAM allocation range invalid',0
.space: db 'GPU VRAM page table space exhausted',0
.bad_tag: db 'VRAM cache skipped. Tag mismatch at ',0
.slot: db 'GPU VRAM page table slot occupied',0
.flush: db 'GPU VRAM MMU flush failed',0
.host_space: db 'GPU host page table space exhausted',0
.host_map: db 'GPU host mapping failed',0
.host_flush: db 'GPU host MMU flush failed',0
.result: db 'GPU projection validation failed',0
.miss: db 'GPU projection outside cache',0
.alignment: db 'GPU copy size misaligned',0

%endif
%ifdef QWEN_CACHE
q8_no_vram: db `VRAM model allocation failed\r\n`,0
q8_copy_failed: db `\r\nVRAM copy failed offset=`,0
q8_read_failed: db `\r\nVRAM readback failed model offset=`,0
q8_resident: db `All layers and tied head cached in VRAM.\r\n`,0
%ifndef QWEN_TUNED
q8_partial: db `VRAM layer cache ready. Remaining weights staged.\r\n`,0
%endif
%endif
%ifndef QWEN_AUTO
q8_staged: db `All weights staged through system RAM.\r\n`,0
%endif
q8_fallback: db `GPU disabled. CPU projections for this boot.\r\n`,0
q8_offset: db ' offset=',0
q8_one: dd 1.0
q8_tolerance: dd 0.0002
q8_row: db QWEN_QUANT,' FAIL row=',0
q8_width: db QWEN_QUANT,' K=0x',0
q8_pass: db ` PASS\r\n`,0
q8_timeout: db QWEN_QUANT,' TIMEOUT K=',0
q8_invalid: db QWEN_QUANT,' INVALID K=',0
q8_remaining: db ' rows left=',0
q8_end_label: db ' end=',0
q8_why_label: db ' why=',0
q8_ptr_label: db ' w=',0
%include "build/qwen/projections.inc"
section .bss
q8_programs: resq 3
q8_end: resq 1
%ifndef QWEN_DIRECT
q8_stage: resq 1
%endif
q8_x: resq 1
q8_launch: resq 1
q8_count: resd 1
q8_template: resb 256
q8_checked: resd 1
q8_reference: resd QWEN_K2
q8_cpu: resb 1
q8_why: resb 1
%ifdef QWEN_CACHE
q8_weights: resq 1
q8_start: resq 1
q8_fail_addr: resd 1
q8_fail_exp: resd 1
q8_fail_act: resd 1
%endif
section .text
%include "bios/qwen_cpu.inc"
