; A tiny game that tests the core, not the detective. With Select held, a branch at $8010 goes to $7FCD, into another
; page, where nothing answers: the CPU runs the last byte that was on the bus. That byte comes from the branch's own
; second dummy read, at $80CD (the old page with the new low byte). A core that reads $8012 again runs the other byte.
; One of the two is RTS and harmless. The other is NOP: it slides to $8000 and jumps to RAM. In the fixed version
; $80CD has the RTS, so a jump to RAM there is a false one. Lines marked @bug or @fixed: see make_roms.py.
Pad = $00
Ptr = $02

        .org $c000
        jmp Slid                ; $8000 is the same byte as $c000

        .org $c010
        .byte $90, $bb          ; at $8010: bcc $7fcd
@fixed        .byte $ea
@bug        .byte $60

        .org $c0cd
@fixed        .byte $60
@bug        .byte $ea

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
        sta Ptr+1               ; Ptr = $0300

Main:   ldx #$ff
        txs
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
wait:   bit $2002
        bpl wait
        lda Pad
        and #$20
        beq Main
        clc
        jsr $8010
        jmp Main

Slid:   jmp (Ptr)

Irq:    rti

        .org $fffa
        .word Irq, Reset, Irq
