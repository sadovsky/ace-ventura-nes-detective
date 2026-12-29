; A tiny game on the MMC2 board (mapper 9), which switches the left picture bank when tile $FD or $FE is fetched.
; With Select held it shows two sprites on the same lines, the first with tile $FD, the second with tile $FE. The console
; fetches them in that order, so the bank for $FE stays. Every CHR bank is filled with its own number; the game reads it
; back and jumps to RAM if it is not 2: a false hit if the sprites are fetched last to first. The version with the bug
; expects 1 and always jumps. Lines marked @bug or @fixed: see make_roms.py.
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
        lda #$f0
hide:   sta $0200,x
        inx
        bne hide
        lda #$03
        sta Ptr+1
        lda #$40                ; the two sprites: line, tile, attributes, column
        sta $0200
        sta $0204
        sta $0203
        lda #$80
        sta $0207
        lda #$fd
        sta $0201
        lda #$fe
        sta $0205
        lda #0
        sta $0202
        sta $0206
        lda #1
        sta $b000               ; left side after tile $FD: bank 1
        lda #2
        sta $c000               ; left side after tile $FE: bank 2
        lda #3
        sta $d000
        sta $e000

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
        lda #0
        sta $2003
        lda #2
        sta $4014
        lda #0
        sta $2005
        sta $2005
        lda #$10                ; background from the right side, sprites from the left
        sta $2000
        lda #$18
        sta $2001
shown:  bit $2002
        bpl shown
        lda #0
        sta $2001
        sta $2006
        sta $2006
        lda $2007               ; the first read only fills the buffer
        lda $2007
@fixed        cmp #2
@bug        cmp #1
        beq Main
        jmp (Ptr)               ; $0300

Irq:    rti

        .org $fffa
        .word Irq, Reset, Irq
