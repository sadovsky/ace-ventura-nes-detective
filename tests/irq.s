; A tiny MMC3 game that tests the core, not the detective. It shows a picture on the top lines only: the NMI turns
; rendering on and asks for an interrupt on a scanline, and the interrupt turns rendering off. In between the game
; only reads the pads. If the interrupt comes late while Select is held, the game jumps to RAM. It does not come late
; on the console, so a hit here is a false one: the core delivered the interrupt at the end of the frame.
; In the version with the bug the game itself asks for a line far down. Lines marked @bug or @fixed: see make_roms.py.
Pad = $00
Loops = $01             ; how often the pads were read since the NMI
Ptr = $02
Held = $04

        .org $c000
Reset:  sei
        cld
        ldx #$ff
        txs
        inx
        stx $2000
        stx $2001
wait1:  bit $2002
        bpl wait1
        txa
clear:  sta $00,x
        sta $0300,x
        inx
        bne clear
wait2:  bit $2002
        bpl wait2
        lda #$03
        sta Ptr+1
        lda #$40
        sta $4017               ; no interrupts from the sound chip
        lda #$88                ; NMI on, sprites from $1000: the MMC3 counts lines by the switch between the tables
        sta $2000
        cli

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
        lda Pad
        sta Held
        inc Loops
        bne Main
        dec Loops               ; stay at 255
        jmp Main

Nmi:    pha
        bit $2002               ; clears the vertical blank flag, as many games do
        lda #0
        sta Loops
@fixed        lda #8
@bug        lda #200
        sta $c000
        sta $c001
        sta $e000
        sta $e001
        lda #$1e
        sta $2001
        pla
        rti

Irq:    pha
        sta $e000
        lda #0
        sta $2001
        lda Loops
        cmp #60                 ; about 9,000 cycles; line 8 comes after about 3,300
        bcc fine
        lda Held
        and #$20
        bne late
fine:   pla
        rti
late:   jmp (Ptr)               ; $0300

        .org $fffa
        .word Nmi, Reset, Irq
