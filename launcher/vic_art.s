; VIC bank 0: display matrix $0c00; bitmap $2000-$3fff. The menu's
; text screen at $0400 stays intact. $1000 backs up the shared color RAM.
.export _vic_visible, _vic_draw, _vic_hide, _vic_toggle, vic_mark, vic_request
.importzp ptr1
.bss
mode: .res 1
pending: .res 1
_vic_visible: .res 1
old_ctrl: .res 1
old_horiz: .res 1
old_mem: .res 1
old_bg: .res 1
.segment "MENUEXT"
.export _gallery_close, _gallery_keys
.bss
gallery_latch: .res 1
.segment "LOWCODE"
_gallery_close:
    lda #0
    sta mode
    sta pending
    jmp _vic_hide

; Standard keyboard matrix: row 7 bit 2 = CTRL; row 0 bits 2/7 = CRSR.
_gallery_keys:
    lda $028d
    and #4
    ora gallery_latch
    bne @scan
    tax
    rts
@scan:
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
    lda #$7f
    sta $dc00
    lda $dc01
    and #4
    tax
    lda #$fe
    sta $dc00
    lda $dc01
    and #$84
    ldy #0
    cmp #$84
    beq @clear
    ldy #1
    lda gallery_latch
    bne @eat
    txa
    bne @clear
    ldy #9
    lda $dc01
    and #4
    beq @new
    iny
@new:
    sty gallery_latch
@eat:
    lda #0
    sta $c6
    beq @restore
@clear:
    ldy #0
    sty gallery_latch
@restore:
    pla
    sta $dc03
    pla
    sta $dc02
    pla
    sta $dc00
    plp
    tya
    ldx #0
    rts
.segment "MENUEXT"
_vic_toggle:
    lda mode
    eor #1
    sta mode
vic_mark:
    lda mode
    sta pending
    rts
vic_request:                 ; preserve Y (VDC keyboard state)
    lda pending
    beq @done
    lda #0
    sta pending
    lda #7
@done:
    rts

_vic_hide:
    lda _vic_visible
    beq @done
    lda #0
    sta _vic_visible
    ldx #0
@color:
    .repeat 4,I
    lda $1000+I*$100,x
    sta $d800+I*$100,x
    .endrepeat
    inx
    bne @color
    lda old_mem
    sta $d018
    lda old_horiz
    sta $d016
    lda old_bg
    sta $d021
    lda old_ctrl
    sta $d011
    jmp vic_mark
@done:
    rts

_vic_draw:
    lda $de00
    beq @done
    pha
    lda $dd00                 ; the browser uses VIC bank zero
    and #3
    cmp #3
    beq @bank_ok
    pla
@done:
    rts
@bank_ok:
    lda _vic_visible
    bne @saved
    lda $d011
    and #$7f
    sta old_ctrl
    lda $d016
    sta old_horiz
    lda $d018
    sta old_mem
    lda $d021
    sta old_bg
    ldx #0
@colors:
    .repeat 4,I
    lda $d800+I*$100,x
    sta $1000+I*$100,x
    .endrepeat
    inx
    bne @colors
@saved:
    lda $de00
    sta $d021
    pla
    sta _vic_visible
    cmp #1
    bne @text
    lda #$20
    ldx #32
    jsr pages
@text:
    lda #$0c
    ldx #4
    jsr pages
    lda #$d8
    ldx #4
    jsr pages
    lda _vic_visible
    cmp #1
    bne @name
    lda #$38
    sta $d018
    lda old_horiz
    ora #$10
    sta $d016
    lda old_ctrl
    ora #$20
    sta $d011
    rts
@name:
    lda #$36                  ; screen at $0c00, ROM lower/upper charset
    sta $d018
    lda old_horiz
    and #$ef
    sta $d016
    lda old_ctrl
    and #$df
    sta $d011
    rts
pages:
    sta ptr1+1
    ldy #0
    sty ptr1
@byte:
    lda $de00
    sta (ptr1),y
    iny
    bne @byte
    inc ptr1+1
    dex
    bne @byte
    rts
