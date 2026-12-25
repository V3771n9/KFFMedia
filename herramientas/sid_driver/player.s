; SID frame player. Two entry points, no ZP. A frame is 25 SID registers.
; The validated ARM packet stores the exclusive end at $4100.
.org $4000
start:  jmp init
        jmp play
init:   lda #2
        sta frame+1
        lda #$41
        sta frame+2
        lda #0
        sta done
        rts
play:   lda done
        bne exit
        lda frame+1
        cmp $4100
        bne emit
        lda frame+2
        cmp $4101
        bne emit
        inc done
        lda #0
        sta $d418
exit:   rts
emit:   ldx #24
frame:  lda $4102,x
        sta $d400,x
        dex
        bpl frame
        clc
        lda frame+1
        adc #25
        sta frame+1
        bcc exit
        inc frame+2
        rts
done:   .byte 0
.res 256-(*-start),0
