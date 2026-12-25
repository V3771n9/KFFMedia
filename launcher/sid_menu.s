; KFFMedia POC8B. Chain the standard KERNAL IRQ during active playback.
; If a different vector owns the IRQ, tick in the foreground instead. The SD module matches exactly the one known to the ARM firmware.
.importzp ptr1
.export _sid_receive, _sid_stop, _sid_state, _sid_keys, sid_idle, sid_mark, sid_request
.bss
_sid_state: .res 1             ; 0 stopped, 1 playing, 2 paused
enabled: .res 1
panic: .res 1
dirty: .res 1
event: .res 1
last: .res 1
jiffy: .res 1
armed: .res 1
phase: .res 1
mark_tick: .res 1
remaining: .res 2
expired: .res 1

.segment "MENUEXT"
mute:
    lda #0
    ldx #24
@loop:
    sta $d400,x
    dex
    bpl @loop
    rts

_sid_stop:
    php
    sei
    lda #0
    sta remaining
    sta remaining+1
    sta expired
    lda armed
    beq @mute
    lda #$31
    sta $0314
    lda #$ea
    sta $0315
    lda #0
    sta armed
@mute:
    lda _sid_state
    beq @end
    jsr mute
    sta _sid_state
@end:
    plp
    rts

arm_irq:
    php
    sei
    lda $0314
    cmp #$31
    bne @end
    lda $0315
    cmp #$ea
    bne @end
    lda #<sid_irq
    sta $0314
    lda #>sid_irq
    sta $0315
    inc armed
@end:
    plp
    rts

; KERNAL owns CIA1 timing and acknowledgement. No access to cartridge I/O,
; cc65 zero page or the keyboard buffer on the interrupt path.
sid_irq:
    pha
    txa
    pha
    tya
    pha
    ; KERNAL has scanned the keyboard on the preceding tick (CTRL + P).
    ; This also catches panic during long foreground VDC transfers.
    lda $028d
    and #4
    beq @play
    lda $cb
    cmp #41
    bne @play
    jsr _sid_stop
    lda #1
    sta panic
    lda #0
    sta event
    beq @restore
@play:
    jsr tick
@restore:
    pla
    tay
    pla
    tax
    pla
    jmp $ea31

sid_idle:
    lda armed
    beq tick
    rts
tick:
    lda _sid_state
    cmp #1
    bne @end
    lda $a2
    cmp jiffy
    beq @end
    sta jiffy
    inc phase
    lda phase
    cmp #6                    ; KERNAL jiffy clock 60 Hz, preview 50 Hz
    bcc @play
    lda #0
    sta phase
@end:
    rts
@play:
    jsr timer_tick
    jmp $4003

sid_mark:
    lda #1
    sta dirty
    lda $a2
    sta mark_tick
    rts

; Input A = upper C128 cursor edge mask; returns an action (0,3,4,5).
sid_request:
    ldx panic
    bne @none
    and #$60
    beq @event
    cmp #$20
    beq @prev
    lda #5
    bne @ready
@prev:
    lda #4
    bne @ready
@event:
    lda event
    bne @ready
    jsr timer_request
    bne @ready
    lda dirty
    beq @none
    lda $a2
    sec
    sbc mark_tick
    cmp #12
    bcc @none
    lda #3
@ready:
    ldx #0
    stx event
    stx dirty
    ldx _sid_state
    beq @done
    ora #$80
@done:
    rts
@none:
    lda #0
    rts

; Called before KERNAL cgetc() so a held CTRL chord cannot open Search.
; Save CIA directions, output latch and interrupt state as in POC8A.
_sid_keys:
    lda enabled
    ora panic
    bne @scan
    lda $028d                ; silent/missing player: do not probe the CIA
    and #4                   ; still allow CTRL+P before the first preview
    bne @scan
    tax
    rts
@scan:
    jsr sid_idle
    php
    sei
    lda $dc00
    pha
    lda $dc02
    pha
    lda $dc03
    pha
    lda #$ff
    sta $dc02
    lda #0
    sta $dc03
    ldy #0
    lda #$7f
    sta $dc00
    lda $dc01
    and #4
    bne @restore
    lda #$df
    sta $dc00
    lda $dc01
    ldy #8
    and #2
    beq @restore
    lda $dc01
    ldy #4
    and #$80
    beq @restore
    lda $dc01
    ldy #5
    and #$10
    beq @restore
    lda #$bf
    sta $dc00
    lda $dc01
    ldy #6
    and #$20
    beq @restore
    ldy #0
@restore:
    pla
    sta $dc03
    pla
    sta $dc02
    pla
    sta $dc00
    plp
    tya
    beq @released
    ldx #0
    stx $c6                  ; swallow KERNAL translation of the chord
    cpy last
    beq @held
    sty last
    cpy #8
    bne @transport
    jsr _sid_stop
    lda #1
    sta panic
    lda #0
    sta event
    beq @held
@transport:
    cpy #6
    bne @track
    lda _sid_state
    beq @restart
    cmp #1
    bne @resume
    lda #2
    sta _sid_state
    jsr mute
    lda #2
    bne @held
@resume:
    lda #1
    sta _sid_state
    bne @held
@restart:
    lda #0
    sta panic
    ldy #3
@track:
    lda panic
    bne @held
    sty event
@held:
    lda #1
    ldx #0
    rts
@released:
    sta last
    tax
    rts

_sid_receive:
    lda $de00
    cmp #$ff
    beq @end
    cmp #$fe
    bne @packet
    lda #0
    sta enabled
    jmp _sid_stop
@packet:
    ldx #1
    stx enabled
    pha
    jsr _sid_stop
    pla
    beq @end
    cmp #65
    bcs @end
    tax
    lda panic
    bne @end
    lda #$40
    sta ptr1+1
    ldy #0
    sty ptr1
@copy:
    lda $de00
    sta (ptr1),y
    iny
    bne @copy
    inc ptr1+1
    dex
    bne @copy
    jsr timer_load
    jsr $4000
    lda #0
    sta phase
    lda #1
    sta _sid_state
    jsr arm_irq
@end:
    rts

.segment "LOWCODE"
; Count actual 50 Hz player calls, not wall time; pause freezes countdown.
timer_tick:
    lda remaining
    ora remaining+1
    beq @done
    lda remaining
    bne @low
    dec remaining+1
@low:
    dec remaining
    lda remaining
    ora remaining+1
    bne @done
    inc expired
@done:
    rts

timer_request:
    lda _sid_state
    cmp #1
    bne @none
    lda expired
    beq @none
    lda #0
    sta expired
    lda #6
    rts
@none:
    lda #0
    rts

timer_load:
    lda $de00
    sta remaining
    lda $de00
    sta remaining+1
    rts
