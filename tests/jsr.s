; A tiny game that tests the core, not the detective. It copies a JSR into the stack page and runs it there with the
; stack pointer right above it, so the pushed return address overwrites the high byte of the JSR's own target.
; The processor reads that byte after the pushes: it goes to $f240. A core that reads it before goes to $c240.
; One of the two is harmless, and the other jumps to RAM while Select is held. In the fixed version the harmless one
; is $f240, so a hit there is a false one. Lines marked @bug or @fixed: see make_roms.py.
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
        lda #$20                ; jsr $c240 at $01f0
        sta $01f0
        lda #$40
        sta $01f1
        lda #$c2
        sta $01f2
        ldx #$f3                ; the pushes go to $01f3 and $01f2: $01, then $f2
        txs
        jmp $01f0

Check:  lda Pad
        and #$20
        beq Main
        jmp (Ptr)

        .org $c240
@fixed        jmp Check
@bug        jmp Main

        .org $f240
@fixed        jmp Main
@bug        jmp Check

Nmi:    rti
Irq:    rti

        .org $fffa
        .word Nmi, Reset, Irq
