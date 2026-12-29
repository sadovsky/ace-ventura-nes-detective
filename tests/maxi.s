; A tiny game on the board of Maxi 15 (mapper 234). Reading $FF90 there switches the bank. The game reads it with Select
; held, and a JMP to RAM follows. The second bank holds the same game with three NOPs in place of that JMP, so on the
; console nothing happens: a hit is a false one. In the version with the bug the second bank has the JMP, too.
; Both versions of this file are the same; make_roms.py builds the second bank.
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
        ldx #0
        lda $ff90,x
        jmp (Ptr)               ; $0300
        jmp Main

Irq:    rti

        .org $ff90
        .byte $01               ; block 1: the second bank of 32 KB

        .org $fffa
        .word Irq, Reset, Irq
