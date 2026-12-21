; ============================================================================
; net/net_data.inc - Read-Only Strings & Protocol Constants for Bare-Metal Net
; ============================================================================

k_eth_bcast:     db 0xff,0xff,0xff,0xff,0xff,0xff
k_net_no_nic:    db `NET: no supported NIC initialized (offline mode)\r\n`,0
k_net_dhcp_start: db `NET: running DHCPv4...\r\n`,0
%ifdef BOOT_BIOS
k_net_unplugged: db `Ethernet offline. Local chat ready.\r\n`,0
%endif
k_net_offline:   db `NET: OFFLINE (no NIC)\r\n`,0
k_net_st0:       db `NET: [`,0
k_net_st_mac:    db `] MAC=`,0
k_net_st_link:   db ` link=`,0
k_net_st_bmsr:   db ` BMSR=`,0
k_net_st_macst:  db ` MACST=`,0
k_net_up:        db `UP`,0
k_net_down:      db `DOWN`,0
k_net_st_ip:     db `NET: http://`,0
k_net_st_port:   db ':',NET_PORT_STR,'/  GW=',0
k_net_st_gw:     db ``,0
k_net_dhcp_tag:  db ` (DHCP)`,0
k_net_stat_tag:  db ` (STATIC)`,0
k_net_st_rx:     db `NET: rx_pkts=`,0
k_net_st_tx:     db ` tx_pkts=`,0
k_net_st_http:   db ` http_reqs=`,0
c_net:           db `net`,0

; HUD Card 5 Network Line strings
k_hud_net_lbl:   db `NET  : `,0
k_hud_net_off:   db `OFFLINE (no NIC)`,0
k_hud_net_port: db ':',NET_PORT_STR,' [',0
k_http_host_sfx: db ':',NET_PORT_STR,0
k_hud_net_rb:    db `]`,0
k_hud_net_nolink: db ` NO LINK`,0

; Left chat pane LAN activity log strings
k_lan_log0:      db `[LAN `,0
k_lan_log1:      db `] POST /v1/chat/completions -> `,0
k_lan_log2:      db ` tok @ `,0
k_lan_log3:      db ` tok/s`,0

; HTTP routing & header tokens
k_hdr_separators: dq 0xfc00930400000000, 0x2800000038000001 ; ()<>@,;: backslash quote /[]?={}
k_hdr_host:      db "host:"
k_hdr_host_len equ $ - k_hdr_host
k_hdr_auth:      db "authorization:"
k_hdr_auth_len equ $ - k_hdr_auth
k_hdr_transfer:  db "transfer-encoding:"
k_hdr_transfer_len equ $ - k_hdr_transfer
k_bearer:        db "Bearer ",0
k_hdr_xkey:      db "x-api-key:"
k_hdr_xkey_len equ $ - k_hdr_xkey
k_expect_100:    db "100-continue",0
k_hex_digits:    db "0123456789abcdef"
k_net_token:     db "NET: Bearer ",0
k_net_build_token: db "NET: Bearer token set at build",0
k_net_no_token:  db "NET: Hardware entropy unavailable; protected routes disabled",0
k_p_preview:     db "/preview",0
k_hdr_cl:        db `content-length:`
k_hdr_cl_len equ $ - k_hdr_cl
k_hdr_ct:        db `content-type:`
k_hdr_ct_len equ $ - k_hdr_ct
k_hdr_expect:    db `expect:`
k_hdr_expect_len equ $ - k_hdr_expect
k_m_get:         db `GET`,0
k_m_post:        db `POST`,0
k_m_options:     db `OPTIONS`,0
k_p_root:        db `/`,0
k_p_index:       db `/index.html`,0
k_p_health:      db `/health`,0
k_p_models:      db `/v1/models`,0
k_p_shot:        db `/screenshot`,0
k_p_chat:        db `/v1/chat/completions`,0
k_p_msgs:        db `/v1/messages`,0
k_p_count:       db `/v1/messages/count_tokens`,0
k_p_resp:        db `/v1/responses`,0
k_p_hello:       db `/api/hello`,0
k_m_head:        db `HEAD`,0
k_p_apps_pre:    db `/apps/`,0

; JSON keys
k_jk_stream:     db `stream`,0
k_jk_max_tokens: db `max_tokens`,0
k_jk_max_comp:   db `max_completion_tokens`,0
k_jk_messages:   db `messages`,0
k_jk_stop:       db `stop`,0
k_jk_n:          db `n`,0
k_jk_stream_opts: db `stream_options`,0
k_jk_incl_usage: db `include_usage`,0
k_jk_temperature: db `temperature`,0
k_jk_top_p:      db `top_p`,0
k_jk_top_k:      db `top_k`,0
k_jk_seed:       db `seed`,0
k_jk_resp_format: db `response_format`,0
k_jk_type:       db `type`,0
k_jv_text:       db `text`,0
k_jv_json_object: db `json_object`,0
k_jk_tools:      db `tools`,0
k_jk_system:     db `system`,0
k_jk_instr:      db `instructions`,0
k_jk_input:      db `input`,0
k_jk_max_out:    db `max_output_tokens`,0
k_jk_tool_choice: db `tool_choice`,0
k_jk_tool_calls: db `tool_calls`,0
k_jk_function:   db `function`,0
k_jk_name:       db `name`,0
k_jk_arguments:  db `arguments`,0
k_jv_none:       db `none`,0
k_jv_auto:       db `auto`,0
k_jr_tool:       db `tool`,0
; The caller's tools go into the system turn the way the Qwen chat template writes them
k_tools_pre:     db `# Tools\n\nYou may call one or more functions to assist with the user query.\n\n`
                 db `You are provided with function signatures within <tools></tools> XML tags:\n<tools>\n`,0
k_tools_post:    db `</tools>\n\nFor each function call, return a json object with function name and arguments `
                 db `within <tool_call></tool_call> XML tags:\n<tool_call>\n`
                 db `{"name": <function-name>, "arguments": <args-json-object>}\n</tool_call>`,0
k_tc_hist_a:     db `<tool_call>\n{"name": "`,0
k_tc_hist_b:     db `", "arguments": `,0
k_tc_hist_c:     db `}\n</tool_call>`,0
k_tr_hist_a:     db `<tool_response>\n`     ; 16 bytes: HTTP_TR_PRE_LEN
k_tr_hist_b:     db `\n</tool_response>`,0
k_nl2:           db `\n\n`,0
k_empty_obj:     db `{}`,0
k_cf_nl_http:    db `\n`,0
k_tc_out_a:      db `"tool_calls":[{`,0
k_tc_out_idx:    db `"index":0,`,0
k_tc_out_b:      db `"id":"call_`,0
k_tc_out_c:      db `","type":"function","function":{"name":"`,0
k_tc_out_d:      db `","arguments":"`,0
k_tc_out_e:      db `"}}]`,0
k_sse_tc_b:      db `","choices":[{"index":0,"delta":{`,0
k_cmpl_tc:       db `",`,0
k_fin_tool_calls: db `tool_calls`,0
k_err_nofit: db `{"error":{"message":"Messages and tools do not fit the request buffer","type":"invalid_request_error","code":400}}`
K_ERR_NOFIT_LEN equ $-k_err_nofit
k_err_ctxlen: db `{"error":{"message":"Prompt exceeds the context length","type":"invalid_request_error","code":"context_length_exceeded"}}`
K_ERR_CTXLEN_LEN equ $-k_err_ctxlen
align 4
k_net_f1000:     dd 1000.0
k_jk_role:       db `role`,0
k_jk_content:    db `content`,0
k_jk_text:       db `text`,0
k_jr_system:     db `system`,0
k_jr_assistant:  db `assistant`,0
k_jr_developer:  db `developer`,0

; HTTP headers & status lines
k_http_100:      db `HTTP/1.1 100 Continue\r\n\r\n`
K_HTTP_100_LEN   equ ($ - k_http_100)
k_http_200:      db `HTTP/1.1 200 OK\r\n`,0
k_http_400:      db `HTTP/1.1 400 Bad Request\r\n`,0
k_http_401:      db `HTTP/1.1 401 Unauthorized\r\nWWW-Authenticate: Bearer\r\n`,0
k_http_404:      db `HTTP/1.1 404 Not Found\r\n`,0
k_http_413:      db `HTTP/1.1 413 Payload Too Large\r\n`,0
k_http_415:      db `HTTP/1.1 415 Unsupported Media Type\r\n`,0
k_http_503:      db `HTTP/1.1 503 Service Unavailable\r\n`,0
k_http_ct_hdr:   db `Content-Type: `,0
k_ct_json:       db `application/json`,0
k_ct_bmp:        db `image/bmp`,0
k_ct_sandbox:    db `text/html; charset=utf-8\r\nContent-Security-Policy: sandbox; default-src 'none'; style-src 'unsafe-inline'; form-action 'none'; base-uri 'none'; frame-ancestors 'none'`,0
k_ct_html:       db `text/html; charset=utf-8`,0
k_http_crlf:     db `\r\n`,0
%ifdef CORS_ALLOW_ANY
k_http_close_cl: db `Access-Control-Allow-Origin: *\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\nConnection: close\r\nContent-Length: `,0
%else
k_http_close_cl: db `Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\nConnection: close\r\nContent-Length: `,0
%endif
k_http_hdr_end:  db `\r\n\r\n`,0

%ifdef CORS_ALLOW_ANY
k_http_204_opts: db `HTTP/1.1 204 No Content\r\nAccess-Control-Allow-Origin: *\r\nAccess-Control-Allow-Methods: GET, POST, OPTIONS\r\nAccess-Control-Allow-Headers: Content-Type, Authorization\r\nContent-Length: 0\r\nConnection: close\r\n\r\n`
%else
k_http_204_opts: db `HTTP/1.1 204 No Content\r\nContent-Length: 0\r\nConnection: close\r\n\r\n`
%endif
K_HTTP_204_OPTS_LEN equ ($ - k_http_204_opts)

%ifdef CORS_ALLOW_ANY
k_http_sse_hdr:  db `HTTP/1.1 200 OK\r\nAccess-Control-Allow-Origin: *\r\nContent-Type: text/event-stream\r\nCache-Control: no-cache\r\nConnection: close\r\n\r\n`
%else
k_http_sse_hdr:  db `HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-cache\r\nConnection: close\r\n\r\n`
%endif
K_HTTP_SSE_HDR_LEN equ ($ - k_http_sse_hdr)

; Static & dynamic JSON responses & fragments
k_models_0:      db `{"object":"list","data":[{"id":"`,0
k_models_1:      db `","object":"model","created":1735689600,"owned_by":"llm.asm"}]}`,0
%ifdef BIOS_NET
k_models_def:    db BIOS_MODEL_NAME,0
%else
k_models_def:    db `qwen3.5-35b-a3b`,0
%endif
k_models_json:   db `{"object":"list","data":[{"id":"qwen3.5-35b-a3b","object":"model","created":1735689600,"owned_by":"llm.asm"}]}`
K_MODELS_JSON_LEN equ ($ - k_models_json)

k_err_badreq:    db `{"error":{"message":"Bad HTTP request","type":"invalid_request_error"}}`
K_ERR_BADREQ_LEN equ ($ - k_err_badreq)
k_err_badjson:   db `{"error":{"message":"Invalid JSON or empty messages array","type":"invalid_request_error"}}`
K_ERR_BADJSON_LEN equ ($ - k_err_badjson)
k_err_param:     db `{"error":{"message":"Unsupported or out-of-range parameter value","type":"invalid_request_error"}}`
K_ERR_PARAM_LEN  equ ($ - k_err_param)
k_err_notfound:  db `{"error":{"message":"Not found","type":"not_found"}}`
K_ERR_NOTFOUND_LEN equ ($ - k_err_notfound)
k_err_large:     db `{"error":{"message":"Request exceeds 24 KiB receive buffer","type":"invalid_request_error"}}`
K_ERR_LARGE_LEN  equ ($ - k_err_large)
k_err_ct:        db `{"error":{"message":"Content-Type must be application/json","type":"invalid_request_error"}}`
K_ERR_CT_LEN     equ ($ - k_err_ct)
k_err_noeng:     db `{"error":{"message":"Inference engine not loaded","type":"server_error"}}`
K_ERR_NOENG_LEN  equ ($ - k_err_noeng)

k_health:        db '{"status":"ok"}'
K_HEALTH_LEN equ $ - k_health
k_err_auth:      db '{"error":"Bearer token required"}'
K_ERR_AUTH_LEN equ $ - k_err_auth

; SSE chunks (dynamic model name injected between _a and _b)
k_sse_pre_a:     db `data: {"id":"chatcmpl-asm","object":"chat.completion.chunk","model":"`,0
k_sse_pre_b:     db `","choices":[{"index":0,"delta":{"content":"`,0
k_sse_post:      db `"},"finish_reason":null}]}\n\n`,0

k_sse_done_a:    db `data: {"id":"chatcmpl-asm","object":"chat.completion.chunk","model":"`,0
k_sse_done_b:    db `","choices":[{"index":0,"delta":{},"finish_reason":"`,0
k_sse_done_c:    db `"}]}\n\n`,0
k_sse_usage_b:     db `","choices":[],"usage":{"prompt_tokens":`,0
k_sse_usage_end:   db `}}\n\n`,0
k_sse_done_tail:   db `data: [DONE]\n\n`,0

; Non-streaming OpenAI chat.completion JSON fragments
k_cmpl_0a:       db `{"id":"chatcmpl-asm","object":"chat.completion","created":1735689600,"model":"`,0
k_cmpl_0b:       db `","choices":[{"index":0,"message":{"role":"assistant","content":"`,0
k_cmpl_1:        db `"},"finish_reason":"`,0
k_fin_stop:      db `stop`,0
k_fin_length:    db `length`,0
k_cmpl_2:        db `"}],"usage":{"prompt_tokens":`,0
k_cmpl_3:        db `,"completion_tokens":`,0
k_cmpl_4:        db `,"total_tokens":`,0
k_cmpl_5:        db `}}`,0

; Anthropic Messages (mode 1)
k_am_start_a:    db `event: message_start\ndata: {"type":"message_start","message":{"id":"msg_asm","type":"message","role":"assistant","model":"`,0
k_am_start_b:    db `","content":[],"stop_reason":null,"stop_sequence":null,"usage":{"input_tokens":0,"output_tokens":0}}}\n\n`
                 db `event: content_block_start\ndata: {"type":"content_block_start","index":0,"content_block":{"type":"text","text":""}}\n\n`
                 db `event: ping\ndata: {"type":"ping"}\n\n`,0
k_am_delta_a:    db `event: content_block_delta\ndata: {"type":"content_block_delta","index":0,"delta":{"type":"text_delta","text":"`,0
k_am_delta_b:    db `"}}\n\n`,0
k_am_stop_a:     db `event: content_block_stop\ndata: {"type":"content_block_stop","index":0}\n\n`
                 db `event: message_delta\ndata: {"type":"message_delta","delta":{"stop_reason":"`,0
k_am_stop_b:     db `","stop_sequence":null},"usage":{"output_tokens":`,0
k_am_stop_c:     db `}}\n\nevent: message_stop\ndata: {"type":"message_stop"}\n\n`,0
k_am_end_turn:   db `end_turn`,0
k_am_max_tok:    db `max_tokens`,0
k_am_msg_a:      db `{"id":"msg_asm","type":"message","role":"assistant","model":"`,0
k_am_msg_b:      db `","content":[{"type":"text","text":"`,0
k_am_msg_c:      db `"}],"stop_reason":"`,0
k_am_msg_d:      db `","stop_sequence":null,"usage":{"input_tokens":`,0
k_am_msg_e:      db `,"output_tokens":`,0
k_am_msg_f:      db `}}`,0
k_am_count_a:    db `{"input_tokens":`,0
k_am_count_b:    db `}`,0
k_am_ping:       db `event: ping\ndata: {"type":"ping"}\n\n`
K_AM_PING_LEN    equ $-k_am_ping
k_hello_body:    db `{"status":"ok"}`
K_HELLO_BODY_LEN equ $ - k_hello_body

; OpenAI Responses (mode 2)
k_rs_created_a:  db `event: response.created\ndata: {"type":"response.created","response":{"id":"resp_asm","object":"response","status":"in_progress","model":"`,0
k_rs_created_b:  db `","output":[]}}\n\n`
                 db `event: response.output_item.added\ndata: {"type":"response.output_item.added","output_index":0,"item":{"id":"msg_asm","type":"message","status":"in_progress","role":"assistant","content":[]}}\n\n`
                 db `event: response.content_part.added\ndata: {"type":"response.content_part.added","item_id":"msg_asm","output_index":0,"content_index":0,"part":{"type":"output_text","text":"","annotations":[]}}\n\n`,0
k_rs_delta_a:    db `event: response.output_text.delta\ndata: {"type":"response.output_text.delta","item_id":"msg_asm","output_index":0,"content_index":0,"delta":"`,0
k_rs_delta_b:    db `"}\n\n`,0
k_rs_tdone_a:    db `event: response.output_text.done\ndata: {"type":"response.output_text.done","item_id":"msg_asm","output_index":0,"content_index":0,"text":"`,0
k_rs_tdone_b:    db `"}\n\n`,0
k_rs_pdone_a:    db `event: response.content_part.done\ndata: {"type":"response.content_part.done","item_id":"msg_asm","output_index":0,"content_index":0,"part":{"type":"output_text","text":"`,0
k_rs_pdone_b:    db `","annotations":[]}}\n\n`,0
k_rs_idone_a:    db `event: response.output_item.done\ndata: {"type":"response.output_item.done","output_index":0,"item":`,0
k_rs_idone_b:    db `}\n\n`,0
k_rs_comp_a:     db `event: response.completed\ndata: {"type":"response.completed","response":{"id":"resp_asm","object":"response","status":"completed","model":"`,0
k_rs_comp_b:     db `}}\n\n`,0
k_rs_obj_a:      db `{"id":"resp_asm","object":"response","created_at":1735689600,"status":"completed","model":"`,0
k_rs_obj_b:      db `","output":[`,0
k_rs_item_a:     db `{"id":"msg_asm","type":"message","status":"completed","role":"assistant","content":[{"type":"output_text","text":"`,0
k_rs_item_b:     db `","annotations":[]}]}`,0
k_rs_usage_a:    db `],"usage":{"input_tokens":`,0
k_rs_usage_b:    db `,"output_tokens":`,0
k_rs_usage_c:    db `,"total_tokens":`,0
k_rs_usage_d:    db `}`,0
