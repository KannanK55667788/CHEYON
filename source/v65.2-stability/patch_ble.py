#!/usr/bin/env python3
"""Patch a copy of the exact active BLE source; fail if expected anchors differ."""
import sys, pathlib, re, shutil
if len(sys.argv)!=3: raise SystemExit('Usage: patch_ble.py ACTIVE_SERVER.c NEW_DIRECTORY')
src=pathlib.Path(sys.argv[1]); out=pathlib.Path(sys.argv[2]); t=src.read_text(); hdr=src.parent/'vehicle_ble_live.h'; h=hdr.read_text()
def once(old,new):
    global t
    if t.count(old)!=1: raise SystemExit('Unmatched anchor (no output written): '+old[:100])
    t=t.replace(old,new,1)
if 'static int uart_rx_pump(' in t: raise SystemExit('Already patched')
# Full V57-compatible feature set is required: never accidentally downgrade V64 host.
for marker in ('query_read(', 'doc_forward(', 'voice_endpoint_read(', 'approval_begin('):
    if marker not in t: raise SystemExit('Not the voice/document-capable host source: '+marker)
anchor='/* Monotonic timeout handling */'
once(anchor,'''/* V65.2 drain incoming UART bytes even while waiting for TX. No change to approval, baud or hardware flow-control settings. */
#define RX_RING_SIZE 16384u
static uint8_t rx_ring[RX_RING_SIZE];
static unsigned rx_head,rx_tail;
static uint32_t rx_lsr;
static int uart_rx_pump(void){
    if(uart_fault)return 0;
    for(unsigned i=0;i<RX_RING_SIZE;i++){
        rx_lsr=reg_read(UART_LSR);
        if(rx_lsr&0x1E){uart_fault=1;fprintf(stderr,"UART error: 0x%02X\\n",(unsigned)(rx_lsr&0x1E));return 0;}
        if(!(rx_lsr&LSR_DR))return 1;
        unsigned next=(rx_head+1)%RX_RING_SIZE;
        if(next==rx_tail){uart_fault=1;fputs("UART software RX ring full; resync required\\n",stderr);return 0;}
        rx_ring[rx_head]=(uint8_t)reg_read(UART_RBR);rx_head=next;
    }
    return 1;
}

'''+anchor)
once('if ((reg_read(offset) & mask) == mask)','if (!uart_rx_pump()) return 0;\n        if ((((offset==UART_LSR)?rx_lsr:reg_read(offset)) & mask) == mask)')
a=t.index('static int read_byte('); b=t.index('/* Send HCI command',a)
t=t[:a]+'''static int read_byte(uint8_t *value, uint64_t deadline)
{
    while(now_ms()<deadline){
        if(!uart_rx_pump())return 0;
        if(rx_tail!=rx_head){*value=rx_ring[rx_tail];rx_tail=(rx_tail+1)%RX_RING_SIZE;return 1;}
        short_sleep();
    }
    return 0;
}

'''+t[b:]
once('read_byte(&type, now_ms() + 1000)','read_byte(&type, now_ms() + 20)')
once('    printf("ATT RX opcode: 0x%02X\\n", op);','    /* Per-transaction synchronous debug printing disabled. */')
once('    printf("ATT TX:");\n\n    for (unsigned int i = 0; i < n; i++)\n        printf(" %02X", p[i]);\n\n    printf("\\n");','    /* Avoid per-byte disk logging in HCI path. */')
# Service UART during telemetry drains. Still validates all input.
old='for(unsigned i=0;i<128;i++){'; assert h.count(old)==1
h=h.replace(old,old+'\n        if(!uart_rx_pump())return;',1)
# Pump between application housekeeping and bounded incoming-frame read.
once('        phone_poll();media_cmd_poll(connected);doc_poll();','        if(!uart_rx_pump())return 0;\n        phone_poll();if(!uart_rx_pump())return 0;\n        media_cmd_poll(connected);if(!uart_rx_pump())return 0;doc_poll();')
if out.exists(): raise SystemExit('Use a new output directory')
out.mkdir(parents=True)
for p in src.parent.glob('*.h'): shutil.copy2(p,out/p.name)
(out/'vehicle_ble_live.h').write_text(h);(out/'bt_gatt_server_v65_2.c').write_text(t)
print('Patched candidate:',out/'bt_gatt_server_v65_2.c')
