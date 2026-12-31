; A display list interrupt for every line, each with colors of its own.

        .export _line_pf0, _line_pf1, _line_pf2, _line_bak
        .export _video_on, _video_off
        .include "atari.inc"

MAX_LINES = 28

        .zeropage
next_pf0:       .res 1          ; the next line's colors, fetched ahead
next_pf1:       .res 1
next_pf2:       .res 1
next_bak:       .res 1

        .bss
_line_pf0:      .res MAX_LINES
_line_pf1:      .res MAX_LINES
_line_pf2:      .res MAX_LINES
_line_bak:      .res MAX_LINES
line:           .res 1
old_vbi:        .res 2

        .code

; At the last scan line of a line: colors for the next. The screen leaves the
; processor some 60 cycles of that scan line, and the OS uses half of them, so
; nothing more fits before WSYNC.
dli:    pha
        txa
        pha
        lda     next_pf2
        ldx     next_pf1
        sta     WSYNC
        sta     COLPF2
        stx     COLPF1
        lda     next_bak
        sta     COLBK
        lda     next_pf0
        sta     COLPF0
        inc     line
        ldx     line
        jsr     fetch
        pla
        tax
        pla
        rti

fetch:  lda     _line_pf0,x
        sta     next_pf0
        lda     _line_pf1,x
        sta     next_pf1
        lda     _line_pf2,x
        sta     next_pf2
        lda     _line_bak,x
        sta     next_bak
        rts

; The immediate vertical blank runs during SIO, too, when the deferred does not
vbi:    lda     _line_pf0
        sta     COLPF0
        sta     COLOR0
        lda     _line_pf1
        sta     COLPF1
        sta     COLOR1
        lda     _line_pf2
        sta     COLPF2
        sta     COLOR2
        lda     _line_bak
        sta     COLBK
        sta     COLOR4
        ldx     #1
        stx     line
        jsr     fetch
        jmp     (old_vbi)

_video_on:
        lda     VVBLKI
        sta     old_vbi
        lda     VVBLKI+1
        sta     old_vbi+1
        lda     #<dli
        sta     VDSLST
        lda     #>dli
        sta     VDSLST+1
        lda     #6
        ldx     #>vbi
        ldy     #<vbi
        jsr     SETVBV
        lda     #$C0
        sta     NMIEN
        rts

_video_off:
        lda     #$40
        sta     NMIEN
        lda     #6
        ldx     old_vbi+1
        ldy     old_vbi
        jmp     SETVBV
