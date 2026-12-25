; KFF2 MD128 + KFFMedia POC6 (experimental, altered launcher).
; Streaming media protocol with STM32. Only called for detected C128.
; 80x25, screen $0000, attributes $0800, font $2000; bitmap 640x200.
.importzp ptr1
.export _vdc_init, _media_mark, _media_request, _media_draw
.ifdef KFF_VDC_TEST
.import test_read
.endif
.macro read_byte
.ifdef KFF_VDC_TEST
    jsr test_read
.else
    lda $de00
.endif
.endmacro

.segment "BSS"
active: .res 1
failed: .res 1
last_key: .res 1
pending: .res 1
start_tick: .res 1
delay_ticks: .res 1
font_valid: .res 1
pal_mode: .res 1
old_color_mode: .res 1
frame_rows: .res 1
color_idx: .res 1
frame_mode: .res 1
frame_color: .res 1
selected_row: .res 1
fontbuf: .res 8
port: .res 1

.code
; X=register, A=value. Time out rather than hang the browser.
wr:
    stx $d600
put:
    bit failed
    bmi @done
    bit $d600
    bmi @ready
    pha
    txa
    pha
    ldx #0
@wait:
    bit $d600
    bmi @ok
    dex
    bne @wait
    lda #$80
    sta failed
    lda #0
    sta active
@ok:
    pla
    tax
    pla
    bit failed
    bmi @done
@ready:
    sta $d601
@done:
    rts

; R25 low nibble depends on the VDC revision. 0 for 8563 R7A,
; 7 for later 8563/8568 with R22=$78. A contains mode bits only.
.proc set_mode
    pha
    lda $d600
    and #$07
    beq @early
    pla
    ora #$07
    bne @write
@early:
    pla
@write:
    ldx #25
    jmp wr
.endproc

; A=address high, Y=address low. Select streaming data register.
addr:
    ldx #18
    jsr wr
    inx
    tya
    jsr wr
    ldx #31
    stx $d600
    rts

.proc _vdc_init
    lda active
    beq @detect
    rts
@detect:
    ; Additional check from POC1: the VIC-IIe extended keyboard register.
    php
    sei
    lda #0
    sta $d02f
    ldx $d02f
    lda #$ff
    sta $d02f
    plp
    cpx #$f8
    beq @detected
    rts
@detected:
    lda #0
    sta failed
    sta font_valid
    sta pal_mode
    sta old_color_mode
    sta last_key
    ; Blank displayed rows before configuring geometry.
    ldx #6
    jsr wr
    ldy #0
@table:
    ldx regs,y
    lda vals,y
    jsr wr
    iny
    cpy #reg_count
    bne @table
    bit failed
    bpl @low
    rts
    ; Detect VIC video standard from raster high half (PAL > 288 lines).
@low:
    bit $d011
    bmi @low
@high:
    bit $d011
    bpl @high
@raster:
    bit $d011
    bpl @ntsc
    lda $d012
    cmp #32
    bcc @raster
    inc pal_mode
    ldx #0
    lda #127
    jsr wr
    ldx #4
    lda #38
    jsr wr
    ldx #7
    lda #32
    jsr wr
@ntsc:
    ; POC3A: cold-start R28 is not a reliable DRAM type indication.
    ; Force stock flat C128 16 KiB DRAM mode; font base $2000.
    ; Set $30 instead ONLY for a confirmed 64 KiB DRAM machine.
    ldx #28
    lda #$20
    jsr wr
    lda #0
    jsr set_mode
    lda #30
    sta delay_ticks
    lda #1
    sta pending
    lda $a2
    sta start_tick
    bit failed
    bmi @done
    lda #1
    sta active
@done:
    rts
.endproc

; Copy both complete C64 ROM fonts, 256 glyphs each, padded to 16 bytes.
; KFF launcher uses that font. No scratch writes into program RAM.
.proc font
    lda #$20
    ldy #0
    jsr addr
    lda #0
    sta ptr1
    lda #$d0
    sta ptr1+1
    lda $01
    sta port
@glyph:
    php
    sei
    lda port
    and #$fb
    sta $01
    ldy #7
@copy:
    lda (ptr1),y
    sta fontbuf,y
    dey
    bpl @copy
    lda port
    sta $01
    plp
    ldy #0
@rows:
    lda fontbuf,y
    jsr put
    iny
    cpy #8
    bne @rows
    ldy #8
@pad:
    lda #0
    jsr put
    dey
    bne @pad
    clc
    lda ptr1
    adc #8
    sta ptr1
    bcc @glyph
    inc ptr1+1
    lda ptr1+1
    cmp #$e0
    bne @glyph
    rts
.endproc

; The tested POC1 extended keyboard scan. Save CIA state and IRQ state.
.ifndef KFF_VDC_TEST
.segment "MENUEXT"
.import sid_mark, sid_request, vic_mark, vic_request
.endif
.proc media_keys
    lda active
    beq @done
    php
    sei
    lda $dc00
    pha
    lda $dc02
    pha
    lda $dc03
    pha
    lda #$ff
    sta $dc00
    sta $dc02
    lda #0
    sta $dc03
    lda #$fb
    sta $d02f
    nop
    nop
    lda $dc01
    eor #$ff
    and #$78
    tay
    lda #$ff
    sta $d02f
    pla
    sta $dc03
    pla
    sta $dc02
    pla
    sta $dc00
    plp
    tya
    tax
    eor last_key
    stx last_key
    and last_key
    rts
@done:
    lda #0
    rts
.endproc

.proc _media_mark
.ifndef KFF_VDC_TEST
    jsr vic_mark
    jsr sid_mark
.endif
    lda #1
    sta pending
    lda $a2
    sta start_tick
    rts
.endproc

; Called only on idle. A = current row index, $ff if none.
; Send two bytes before returning a true result to the C menu loop.
.proc _media_request
    sta selected_row
    jsr media_keys
    tay
.ifndef KFF_VDC_TEST
    pha
    jsr sid_request
    tax
    pla
    tay
    txa
    bne @send
    jsr vic_request
    bne @send
.endif
    lda active
    beq @no
    lda pending
    beq @keys
    tya
    and #$18
    bne @new
    lda $a2
    sec
    sbc start_tick
    cmp delay_ticks
    bcc @no
@new:
    lda #0
    sta pending
    beq @send
@keys:
    tya
    and #$10
    beq @prev
    lda #1
    bne @send
@prev:
    tya
    and #$08
    beq @no
    lda #2
@send:
    ldx selected_row
    stx $de00
    sta $de00
    lda #1
    ldx #0
    rts
@no:
    lda #0
    tax
    rts
.endproc

.code
; Copy X whole pages, then Y-tail supplied separately by callers.
; Read KFF data even if VDC failed so the data stream is consumed.
.proc stream_pages
    ldy #0
@byte:
    read_byte
    jsr put
    iny
    bne @byte
    dex
    bne @byte
    rts
.endproc
.proc stream_tail
@byte:
    read_byte
    jsr put
    dey
    bne @byte
    rts
.endproc
.proc stream_2000
    ldx #7
    jsr stream_pages
    ldy #208
    jmp stream_tail
.endproc

 ; POC6: restore all geometry changed by a color frame. Screen is blanked.
.proc restore_geometry
    lda old_color_mode
    beq @done
    lda #0
    jsr set_mode             ; leave double-pixel before restoring 80 columns
    ldy #0
@loop:
    ldx geometry_regs,y
    lda normal_geometry,y
    jsr wr
    iny
    cpy #geometry_count
    bne @loop
    lda pal_mode
    beq @reset
    ldx #0
    lda #127
    jsr wr
    ldx #4
    lda #38
    jsr wr
    ldx #7
    lda #32
    jsr wr
@reset:
    lda #0
    sta old_color_mode
@done:
    rts
.endproc

; Fixed response: mode, delay, global colors, then mode-specific payload.
; 1=4000 text, 2=16000 mono, 3=off, 4/5/6=320 color, 7=640x176 color.
.proc _media_draw
    read_byte
    sta frame_mode
    read_byte
    sta delay_ticks
    read_byte
    sta frame_color
    lda frame_mode
    bne @change
    rts
@change:
    lda #0
    ldx #6
    jsr wr
    jsr restore_geometry
    lda #25
    sta frame_rows
    lda frame_mode
    cmp #3
    bne @not_off
    rts
@not_off:
    cmp #4
    bcc @old
    cmp #8
    bcc @color_jump
    rts
@color_jump:
    jmp color_bitmap
@old:
    cmp #2
    beq @bitmap
    cmp #1
    beq @text
    rts
@text:
    lda font_valid
    bne @font_ok
    jsr font
    lda #1
    sta font_valid
@font_ok:
    lda #$40
    jsr set_mode
    lda #0
    tay
    jsr addr
    jsr stream_2000
    lda #8
    ldy #0
    jsr addr
    jsr stream_2000
    jmp finish_frame
@bitmap:
    lda #0
    sta font_valid
    lda #$80
    jsr set_mode
    lda #0
    tay
    jsr addr
    ldx #62
    jsr stream_pages
    ldy #128
    jsr stream_tail
    jmp finish_frame
.endproc

; Compact color geometry. R4/R7 scale with height so frame timing is
; unchanged from POC5A. R1 is reduced BEFORE enabling double-pixel.
; R22=$89 is the 40-column geometry (8 logical pixels per byte).
.proc color_bitmap
    lda #0
    sta font_valid
    inc old_color_mode
    lda frame_mode
    sec
    sbc #4
    sta color_idx
    cmp #3
    beq @hires
    ldy #0
@wide:
    ldx wide_regs,y
    lda wide_vals,y
    jsr wr
    iny
    cpy #wide_count
    bne @wide
    ldy color_idx
    ldx #9
    lda cell_height_minus1,y
    jsr wr
    ldx #23
    lda cell_height,y
    jsr wr
    ldx #4
    lda pal_mode
    beq @ntsc
    lda pal_totals,y
    bne @total
@ntsc:
    lda ntsc_totals,y
@total:
    jsr wr
    ldx #7
    lda pal_mode
    beq @ntsc_sync
    lda pal_sync,y
    bne @sync
@ntsc_sync:
    lda ntsc_sync,y
@sync:
    jsr wr
    ; POC6C: only NTSC mode 6, verified on real C128.
    cpy #2
    bne @rows_ready
    lda pal_mode
    bne @rows_ready
    ldx #2
    lda #55
    jsr wr
    ldx #36
    lda #0
    jsr wr
@rows_ready:
    lda color_rows,y
    sta frame_rows
    lda #$d0
    jsr set_mode
    jmp @transfer
@hires:
    lda #22
    sta frame_rows
    lda #$c0
    jsr set_mode
@transfer:
    ldy color_idx
    ldx #20
    lda attr_high,y
    jsr wr
    ldx #21
    lda #0
    jsr wr
    tay
    jsr addr                 ; bitmap $0000
    ldy color_idx
    ldx bmp_pages,y
    jsr stream_pages
    ldy color_idx
    lda bmp_tail,y
    beq @no_bmp_tail
    tay
    jsr stream_tail
@no_bmp_tail:
    ldy color_idx
    lda attr_high,y
    ldy #0
    jsr addr
    ldy color_idx
    ldx attr_pages,y
    jsr stream_pages
    ldy color_idx
    lda attr_tail,y
    tay
    jsr stream_tail
    jmp finish_frame
.endproc

finish_frame:
    ldx #26
    lda frame_color
    jsr wr
    ldx #6
    lda frame_rows
    jmp wr

.rodata
; Standard non-interlaced timing: NTSC defaults, PAL overrides above.
; R28 configured separately. R30/31 not written as part of init.
regs: .byte 0,1,2,3,4,5,7,8,9,10,11,12,13,20,21,22,23,24,25,26,27,29,34,35,36
reg_count = *-regs
vals: .byte 126,80,102,$49,32,0,29,0,7,$20,7,0,0,8,0,$78,8,0,0,$f0,0,7,$7d,$64,5

; R0/1/2/3/4/7/9/20/21/22/23/34/35 altered by color modes.
geometry_regs: .byte 0,1,2,3,4,7,9,20,21,22,23,34,35,36
geometry_count = *-geometry_regs
normal_geometry: .byte 126,80,102,$49,32,29,7,8,0,$78,8,$7d,$64,5
wide_regs: .byte 1,0,2,3,22,34,35
wide_count = *-wide_regs
wide_vals: .byte 40,63,51,$44,$89,62,50
cell_height_minus1: .byte 7,3,1
cell_height: .byte 8,4,2
pal_totals: .byte 38,77,155
ntsc_totals: .byte 32,65,131
pal_sync: .byte 32,64,128
ntsc_sync: .byte 29,58,116
color_rows: .byte 25,50,100
attr_high: .byte $20,$20,$20,$37
bmp_pages: .byte 31,31,31,55
bmp_tail: .byte 64,64,64,0
attr_pages: .byte 3,7,15,6
attr_tail: .byte 232,208,160,224
