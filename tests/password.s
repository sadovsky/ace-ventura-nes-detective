; A tiny game with a password screen and a planted bug: the password's check sum is tested, the stage number is not.
; Right moves the cursor, A changes the letter (0 to 15), Start checks the password.
; Lines marked @fixed are only in the fixed version.
Pad = $00
Old = $01
New = $02
Cursor = $03
Ptr = $04
Stage = $06
InStage = $07
Frame = $08
Counter = $09
Letters = $0400         ; 8 bytes. Stage 10 and up run them as code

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
        sta $0400,x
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
        lda InStage
        bne play
        jsr TypeLetters
        jmp Main
play:   jsr PlayStage
        jmp Main

TypeLetters:
        ldx Cursor
        lda New
        bpl notA
        lda Letters,x
        clc
        adc #1
        and #15
        sta Letters,x
notA:   lda New
        and #1
        beq notR
        inx
        txa
        and #7
        sta Cursor
notR:   lda New
        and #$10
        beq typed
        jsr CheckPassword
typed:  rts

CheckPassword:
        ldx #6
        lda #0
        clc
add:    adc Letters,x
        dex
        bpl add
        and #15
        cmp Letters+7
        bne wrong
        lda Letters
@fixed        cmp #10
@fixed        bcs wrong
        sta Stage
        inc InStage
wrong:  rts

PlayStage:
        lda Stage
        asl a
        tax
        lda StageTable,x
        sta Ptr
        lda StageTable+1,x
        sta Ptr+1
        jmp (Ptr)

StageUp:
        inc Counter
        rts
StageDown:
        dec Counter
        rts

StageTable:
        .word StageUp, StageDown, StageUp, StageDown, StageUp, StageDown, StageUp, StageDown, StageUp, StageDown
        .byte $00, $04, $00, $04, $00, $04, $00, $04, $00, $04, $00, $04

Nmi:    pha
        txa
        pha
        lda Pad
        sta Old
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
        lda Old
        eor #$ff
        and Pad
        sta New
        inc Frame
        pla
        tax
        pla
Irq:    rti

        .org $fffa
        .word Nmi, Reset, Irq
