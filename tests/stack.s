; A tiny game that wraps its stack pointer while Select is held, and nothing bad comes of it. In the version with
; the bug that is the only time. The fixed version wraps it on every round, also when nobody presses anything, so a
; wrapped stack is normal there and the hit is probably a false alarm. Lines marked @bug or @fixed: see make_roms.py.
Pad = $00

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
        inx
        bne clear

Main:   lda #1
        sta $4016
        lda #0
        sta $4016
        ldx #8
read:   lda $4016
        lsr a
        rol Pad
        dex
        bne read
wait:   bit $2002
        bpl wait
@fixed        ldx #0
@fixed        txs
@fixed        pha             ; from $00 to $ff
@fixed        ldx #$ff
@fixed        txs
        lda Pad
        and #$20
        beq Main
        ldx #0
        txs
        pha                     ; the same, only while Select is held
        ldx #$ff
        txs
        jmp Main

Nmi:    rti
Irq:    rti

        .org $fffa
        .word Nmi, Reset, Irq
