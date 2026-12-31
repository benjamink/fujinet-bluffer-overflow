; Interrupts and memory banks.
;
; The bitmap is under the KERNAL's ROM. To draw over what is there, the ROM is
; switched off for some milliseconds; interrupts go on, through vectors in the
; RAM below it, so that the title screen stays split.

        .export _sys_start, _sys_stop, _rom_out, _rom_in
        .export _split_on, _split_off, _read_charset
        .importzp ptr1
        .include "c64.inc"

LOGO_END = 50 + 112             ; the last raster line of the logo
BOTTOM   = 251

        .bss
old_irq:        .res 2
old_nmi:        .res 2

        .code

_sys_start:
        sei
        lda     IRQVec
        sta     old_irq
        lda     IRQVec+1
        sta     old_irq+1
        lda     NMIVec
        sta     old_nmi
        lda     NMIVec+1
        sta     old_nmi+1
        lda     #<irq
        sta     IRQVec
        lda     #>irq
        sta     IRQVec+1
        lda     #<nothing       ; Restore must not end the program
        sta     NMIVec
        sta     $FFFA
        lda     #>nothing
        sta     NMIVec+1
        sta     $FFFB
        lda     #<ram_irq
        sta     $FFFE
        lda     #>ram_irq
        sta     $FFFF
        cli
        rts

_sys_stop:
        jsr     _split_off
        sei
        lda     old_irq
        sta     IRQVec
        lda     old_irq+1
        sta     IRQVec+1
        lda     old_nmi
        sta     NMIVec
        lda     old_nmi+1
        sta     NMIVec+1
        cli
        rts

nothing:
        rti

_rom_out:
        lda     $01
        and     #%11111000
        ora     #%00000101      ; I/O, and RAM everywhere else
        sta     $01
        rts

_rom_in:
        lda     $01
        and     #%11111000
        ora     #%00000110      ; I/O and KERNAL
        sta     $01
        rts

; With the ROM in: it has saved the registers. Bit 7 tells whether the VIC wants
; this interrupt; bit 0 is set on the line even while its interrupt is off.
irq:    lda     VIC_IRR
        bpl     clock
        jsr     split
        jmp     $EA81           ; restore them and return
clock:  jmp     (old_irq)

; With the ROM out. A keyboard scan is lost now and then.
ram_irq:
        pha
        lda     VIC_IRR
        bpl     :+
        jsr     split
        pla
        rti
:       lda     CIA1_ICR
        pla
        rti

; Bitmap in multicolor above, in high resolution below
split:  lda     #1              ; seen
        sta     VIC_IRR
        lda     VIC_HLINE
        cmp     #BOTTOM
        bcs     top
        lda     #$08
        sta     VIC_CTRL2
        lda     #BOTTOM
        sta     VIC_HLINE
        rts
top:    lda     #$18
        sta     VIC_CTRL2
        lda     #LOGO_END
        sta     VIC_HLINE
        rts

_split_on:
        sei
        lda     #BOTTOM
        sta     VIC_HLINE
        lda     #$3B            ; bitmap, screen on, line below 256
        sta     VIC_CTRL1
        lda     #1
        sta     VIC_IRR
        sta     VIC_IMR
        cli
        rts

_split_off:
        sei
        lda     #0
        sta     VIC_IMR
        lda     #1
        sta     VIC_IRR
        lda     #$08
        sta     VIC_CTRL2
        cli
        rts

_read_charset:
        sta     ptr1
        stx     ptr1+1
        sei
        lda     $01
        pha
        and     #%11111011      ; the character ROM in place of I/O
        sta     $01
        ldy     #0
:       lda     $D000,y
        sta     (ptr1),y
        iny
        bne     :-
        inc     ptr1+1
:       lda     $D100,y
        sta     (ptr1),y
        iny
        bne     :-
        pla
        sta     $01
        cli
        rts
