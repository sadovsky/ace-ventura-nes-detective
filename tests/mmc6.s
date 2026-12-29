; A tiny game on the MMC6 board. It switches the RAM on its cartridge on the way that board wants it: bit 5 of $8000,
; then $F0 to $A001. An MMC3 would take the same $F0 for write protection. With Select held the game writes to that RAM
; and reads it back, and if the value is lost it jumps to RAM: a false hit in the version without the bug.
; The version with the bug expects a wrong value and always jumps. Lines marked @bug or @fixed: see make_roms.py.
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
        lda #$20
        sta $8000
        lda #$f0
        sta $a001
        lda #$42
        sta $7000
        lda #0
        lda $7000
@fixed        cmp #$42
@bug        cmp #$43
        beq Main
        jmp (Ptr)               ; $0300

Irq:    rti

        .org $fffa
        .word Irq, Reset, Irq
