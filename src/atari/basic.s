; Runs before the rest is loaded: switches the XL's and XE's BASIC off. The
; screen is in the memory under it, and cc65's check for memory, the next part of
; the file, would end the program.

        .include "atari.inc"
        .import __BASIC_RUN__, __BASIC_SIZE__

UNDER   = $A000                 ; the ROM's first byte
OFF     = %00000010             ; PORTB: 1 = no BASIC

        .segment "BASICHDR"
        .word   __BASIC_RUN__, __BASIC_RUN__ + __BASIC_SIZE__ - 1

        .segment "BASICTRL"
        .word   INITAD, INITAD + 1, switch

        .segment "BASIC"
        rts                     ; some old DOSes call the first part's start
screen: .byte   "E:", $9B

; On a 400 or 800 this is the port of joysticks 3 and 4, an input: writing does
; nothing, and the test for memory decides.
switch: lda     PORTB
        and     #OFF
        bne     done
        lda     PORTB
        ora     #OFF
        sta     PORTB
        ldx     UNDER           ; is there memory now? Not with a cartridge or 16K
        txa
        eor     #$FF
        sta     UNDER
        cmp     UNDER
        bne     back
        stx     UNDER
        lda     #1
        sta     BASICF          ; Reset leaves it off, too
        lda     #$C0
        sta     RAMTOP
        sta     RAMSIZ
        ldx     #0              ; open the screen again: it moves up
        lda     #CLOSE
        sta     ICCOM,x
        jsr     CIOV
        ldx     #0
        lda     #OPEN
        sta     ICCOM,x
        lda     #<screen
        sta     ICBAL,x
        lda     #>screen
        sta     ICBAH,x
        lda     #OPNIN | OPNOT
        sta     ICAX1,x
        lda     #0
        sta     ICAX2,x
        jmp     CIOV
back:   lda     PORTB
        and     #<~OFF
        sta     PORTB
done:   rts
