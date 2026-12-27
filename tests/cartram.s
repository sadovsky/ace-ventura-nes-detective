; A tiny game without RAM on its cartridge. It writes to $6001 and reads the address back: on the console nothing
; answers, and the CPU reads the last byte of the instruction again, $60. A core that puts RAM there anyway gives
; back what was written, and with Select held the game then jumps to RAM: a false hit.
; Both versions of this game are the same.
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
        lda #$03
        sta $6001
        lda $6001
        cmp #$60
        beq Main
        jmp (Ptr)               ; $0300

Irq:    rti

        .org $fffa
        .word Irq, Reset, Irq
