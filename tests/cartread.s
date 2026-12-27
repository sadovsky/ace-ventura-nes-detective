; A tiny game on a board without RAM, and its header says so. With Select held it jumps through a pointer.
; The version with the bug reads $6AFD first, which it never wrote. On the console nothing answers, the CPU reads the
; last byte of the address again, $6A, and the game goes on. A core that puts RAM there reads 0, and the game jumps to
; RAM: a false hit. The other version never touches $6000-$7FFF and jumps to RAM anyway: a real hit.
; Lines marked @bug or @fixed: see make_roms.py.
Pad = $00
Held = $01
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
        lda #$c1
        sta Ptr+1
@bug        ldx $6afd               ; 0 from RAM that was never written, $6a from nothing
@fixed        ldx #0
        bne aim
        lda #$03
        sta Ptr+1
aim:    jmp (Ptr)               ; $0300 after a 0, otherwise Calm

Irq:    rti

        .org $c100
Calm:   jmp Main

        .org $fffa
        .word Irq, Reset, Irq
