; A tiny game with a planted bug: the pad's Left and Right bits pick a routine from a table, and nobody thought of
; Left and Right together. Lines marked @fixed are only in the fixed version.
Pad1 = $00
Pad2 = $01
Dir = $02
Ptr = $04
PlayerX = $06
Frame = $07
PadCopy = $0310         ; the bytes that the bug runs as code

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
        lda #$80
        sta $2000
        lda #$08
        sta $2001

Main:   lda Frame
same:   cmp Frame
        beq same
        jsr Move
        jmp Main

Move:   lda Dir
@fixed        cmp #3
@fixed        bcs Stay
        asl a
        tax
        lda MoveTable,x
        sta Ptr
        lda MoveTable+1,x
        sta Ptr+1
        jmp (Ptr)

Stay:   rts
Right:  inc PlayerX
        rts
Left:   dec PlayerX
        rts

MoveTable:
        .word Stay, Right, Left
Speeds: .byte $10, $03, $20, $30        ; read as the fourth entry: $0310

Nmi:    pha
        txa
        pha
        lda #1
        sta $4016
        lda #0
        sta $4016
        ldx #8
read:   lda $4016
        lsr a
        rol Pad1
        lda $4017
        lsr a
        rol Pad2
        dex
        bne read
        lda Pad1
        sta PadCopy
        and #3
        sta Dir
        lda Pad2
        sta PadCopy+1
        lda Frame
        and #3
        tax
        lda Speeds,x            ; the table is data, too
        inc Frame
        pla
        tax
        pla
Irq:    rti

        .org $fffa
        .word Nmi, Reset, Irq
