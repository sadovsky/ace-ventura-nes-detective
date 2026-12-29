; A tiny game on the NINA board (mapper 79). Its bank switch answers only at $4100-$5FFF. The second bank is all NOPs and
; ends with a JMP ($0002), to RAM. With Select held the game writes 8 to $8058, which does nothing on the console: a hit there is
; a false one. The version with the bug writes to $4100 and really switches.
; Lines marked @bug or @fixed: see make_roms.py.
Pad = $00
Ptr = $02

        .org $c000
Reset:  sei
        cld
        ldx #$ff
        txs
        inx
        stx $2000
        stx $2001
        txa
clear:  sta $00,x
        sta $0300,x
        inx
        bne clear
        lda #$03
        sta Ptr+1

Main:   bit $2002
        bpl Main
        lda #1
        sta $4016
        lda #0
        sta $4016
        ldx #8
read:   lda $4016
        lsr a
        rol Pad
        dex
        bne read
        lda Pad
        and #$20
        beq Main
        lda #8
@fixed        sta $8058
@bug        sta $4100
        jmp Main

Irq:    rti

        .org $fffa
        .word Irq, Reset, Irq
