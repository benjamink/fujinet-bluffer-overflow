; The hi-res screen's inner loops, and time and sound, which are counted cycles.

        .export _box, _grab, _stamp_set, _stamp_clear
        .export _box_x, _box_line, _box_w, _box_h, _box_even, _box_odd
        .export _sys_wait, _sys_ticks, _sys_speed, _sys_beep
        .import popa
        .importzp ptr1, tmp1, tmp2, tmp3, tmp4
        .include "propfont.inc"

SPEAKER = $C030
ROWS    = 8                     ; of small letters that are doubled
WIDE    = 40

        .data
_sys_speed:     .byte 1

        .bss
_sys_ticks:     .res 2
_box_x:         .res 1
_box_line:      .res 1
_box_w:         .res 1
_box_h:         .res 1
_box_even:      .res 1
_box_odd:       .res 1
big:            .res ROWS*WIDE

        .code

; tmp1, tmp2 = the bytes in turn, tmp3 = the column after the last
_box:   lda     _box_w
        beq     @done
        clc
        adc     _box_x
        sta     tmp3
        ldx     _box_even
        ldy     _box_odd
        lda     _box_x
        lsr     a
        bcc     :+
        ldx     _box_odd
        ldy     _box_even
:       stx     tmp1
        sty     tmp2
        lda     _box_h
        beq     @done
@line:  lda     _box_line
        jsr     pf_line
        ldy     _box_x
@byte:  lda     tmp1
        sta     (pf_ptr),y
        iny
        cpy     tmp3
        bcs     @next
        lda     tmp2
        sta     (pf_ptr),y
        iny
        cpy     tmp3
        bcc     @byte
@next:  inc     _box_line
        dec     _box_h
        bne     @line
@done:  rts

_grab:  sta     tmp1            ; the line
        lda     #<big
        sta     ptr1
        lda     #>big
        sta     ptr1+1
        lda     #ROWS
        sta     tmp2
@row:   lda     tmp1
        jsr     pf_line
        ldy     #0
@byte:  sty     tmp3
        lda     (pf_ptr),y
        and     #$7F
        tax
        tya
        asl     a
        tay
        lda     left,x
        sta     (ptr1),y
        iny
        lda     right,x
        sta     (ptr1),y
        ldy     tmp3
        iny
        cpy     #WIDE/2
        bne     @byte
        jsr     down
        inc     tmp1
        dec     tmp2
        bne     @row
        rts

down:   lda     ptr1            ; the next row of big
        clc
        adc     #WIDE
        sta     ptr1
        bcc     :+
        inc     ptr1+1
:       rts

_stamp_set:
        ldx     #0
        beq     stamp
_stamp_clear:
        ldx     #$FF
stamp:  sta     tmp1
        stx     tmp3
        lda     #<big
        sta     ptr1
        lda     #>big
        sta     ptr1+1
        lda     #0
        sta     tmp2            ; lines done
@row:   lda     tmp1
        jsr     pf_line
        ldy     #WIDE-1
        bit     tmp3
        bmi     @clear
@set:   lda     (ptr1),y
        beq     :+
        ora     (pf_ptr),y
        sta     (pf_ptr),y
:       dey
        bpl     @set
        bmi     @next
@clear: lda     (ptr1),y
        beq     :+
        eor     #$FF
        and     (pf_ptr),y
        sta     (pf_ptr),y
:       dey
        bpl     @clear
@next:  inc     tmp1
        ldx     tmp2
        lda     last,x
        beq     :+
        jsr     down
:       inc     tmp2
        lda     tmp2
        cmp     #14
        bne     @row
        rts

; A frame of a 60 Hz machine has 17030 cycles of 1 MHz.
_sys_wait:
        lda     _sys_speed
        sta     tmp1
@again: ldy     #13
        ldx     #40
:       dex                     ; 5 cycles
        bne     :-
        dey
        bne     :-              ; the rest 256 times each
        dec     tmp1
        bne     @again
        inc     _sys_ticks
        bne     :+
        inc     _sys_ticks+1
:       rts

; A/X = how often the speaker moves, on the stack the time between in 9 cycles
_sys_beep:
        sta     tmp1
        stx     tmp2
        jsr     popa
        sta     tmp3
        inc     tmp2
@click: bit     SPEAKER
        lda     _sys_speed
        sta     tmp4
@slow:  ldx     tmp3
:       nop
        nop
        dex
        bne     :-
        dec     tmp4
        bne     @slow
        lda     tmp1
        bne     :+
        dec     tmp2
        beq     @done
:       dec     tmp1
        jmp     @click
@done:  rts

        .rodata
; 1 after the last line of a row: each has two, but the third and the sixth one,
; which leaves room for an outline on a band of 16 lines
last:   .byte   0,1, 0,1, 1, 0,1, 0,1, 1, 0,1, 0,1

; Seven pixels, bit 0 leftmost, as twice seven
left:   .repeat 128, i
        .byte   (i & 1) * 3 | (i >> 1 & 1) * 12 | (i >> 2 & 1) * 48 | (i >> 3 & 1) * 64
        .endrepeat
right:  .repeat 128, i
        .byte   (i >> 3 & 1) | (i >> 4 & 1) * 6 | (i >> 5 & 1) * 24 | (i >> 6 & 1) * 96
        .endrepeat
