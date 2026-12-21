; Listen port: BIOS_NET_PORT build define, 8080 when undefined; NET_PORT_STR is its decimal text.
%ifndef NET_PORT_INC
%define NET_PORT_INC
%ifdef BIOS_NET_PORT
%define TCP_LISTEN_PORT     BIOS_NET_PORT
%else
%define TCP_LISTEN_PORT     8080
%endif
%defstr NET_PORT_STR        TCP_LISTEN_PORT
%endif
