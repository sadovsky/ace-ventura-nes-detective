; A tiny CNROM game (mapper 3) whose header says that the board has bus conflicts. With Select held it writes 3 over a ROM
; byte that holds 1, so the console selects CHR bank 1. Every CHR bank is filled with its own number; the game reads it back
; and jumps to RAM if it is not 1: a false hit without the conflict. The version with the bug expects 3 and always jumps.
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
        lda #3
        sta One                 ; 3 AND 1: bank 1
        lda #0
        sta $2006
        sta $2006
        lda $2007               ; the first read only fills the buffer
        lda $2007
@fixed        cmp #1
@bug        cmp #3
        beq Main
        jmp (Ptr)               ; $0300
One:    .byte 1

Irq:    rti

        .org $fffa
        .word Irq, Reset, Irq
