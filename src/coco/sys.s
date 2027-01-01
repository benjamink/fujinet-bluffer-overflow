* The parts of the CoCo's screen, clock, keys and sound that C cannot do or
* would do too slowly. Arguments are on the stack, bytes as words.

        SECTION bss
_sys_ticks      EXPORT
_blit_rows      EXPORT
_blit_step      EXPORT
_sys_ticks      rmb     2
_blit_rows      rmb     1
_blit_step      rmb     1
left            rmb     1
across          rmb     1
mode            rmb     1
first           rmb     1       * masks of the outer bytes
last            rmb     1
end             rmb     2
keys            rmb     8       * typed while the program was busy
put             rmb     1
taken           rmb     1

        SECTION places,constant
* Variables in memory that BASIC does not need any more (PLACED in C): its
* cassette and line buffers, and what the server's two replies of 904 bytes
* leave of its text screen and disk buffers, from $0B10 to the picture at $0C00.
_url            EXPORT
_spec           EXPORT
_key_data       EXPORT
_lie            EXPORT
_line           EXPORT
_g              EXPORT
_room_field     EXPORT
_url            equ     $01DA   * 256 bytes
_line           equ     $0260   * 41, behind what main.c keeps in url while it asks
_spec           equ     $02DC   * 258
_key_data       equ     $02DC   * 66, while no request is running
_lie            equ     $03DE   * 29
_g              equ     $0B10   * 124
_room_field     equ     $0B90   * 64

        SECTION code
_sys_start      EXPORT
_sys_restart    EXPORT
_sys_key        EXPORT
_sys_wait       EXPORT
_sys_beep       EXPORT
_box            EXPORT
_blit           EXPORT
_expand         EXPORT

* BASIC's own interrupt routine counts in the memory that now has the replies.
_sys_start
        orcc    #$50
        ldd     #clock
        std     $010D           * after the JMP at $010C
        lda     #$7E
        sta     $010C
        andcc   #$EF
* PMODE 4 at $0C00, black and white
        sta     $FFC0           * V0 = 0
        sta     $FFC3           * V1 = 1
        sta     $FFC5           * V2 = 1
        sta     $FFC6           * page 6 of 512 bytes
        sta     $FFC9
        sta     $FFCB
        sta     $FFCC
        sta     $FFCE
        sta     $FFD0
        sta     $FFD2
        lda     $FF22
        anda    #$07
        ora     #$F8
        sta     $FF22
        rts

clock   lda     $FF02           * seen
        ldd     >_sys_ticks
        addd    #1
        std     >_sys_ticks
        jsr     [$A000]         * POLCAT: BASIC's keyboard routine
        beq     clock1
        ldb     >put
        ldx     #keys
        sta     b,x
        incb
        andb    #7
        cmpb    >taken          * full: forget it
        beq     clock1
        stb     >put
clock1  rti

* BASIC's memory is gone: a cold start.
_sys_restart
        orcc    #$50
        clr     >$0071
        jmp     [$FFFE]

_sys_key
        ldb     >taken
        cmpb    >put
        beq     nokey
        ldx     #keys
        lda     b,x
        incb
        andb    #7
        stb     >taken
        tfr     a,b
        rts
nokey   clrb
        rts

_sys_wait
        sync
        rts

* A square wave: half its length in steps of 8 cycles, and how many halves
_sys_beep
        ldx     4,s
        lda     $FF01           * the sound comes from the converter
        anda    #$F7
        sta     $FF01
        lda     $FF03
        anda    #$F7
        sta     $FF03
        lda     $FF23
        ora     #$08
        sta     $FF23
        ldb     #$C2            * bit 1 is the serial line at rest
note    pshs    x
        ldx     4,s
halfway leax    -1,x
        bne     halfway
        puls    x
        eorb    #$C0
        stb     $FF20
        leax    -1,x
        bne     note
        lda     $FF23
        anda    #$F7
        sta     $FF23
        rts

_box
        pshs    y,u
        ldd     6,s
        addd    10,s
        std     >end
        ldx     #masks
        andb    #7
        lda     b,x
        coma
        sta     >last           * none at 0
        ldb     7,s
        andb    #7
        lda     b,x
        sta     >first
        ldb     7,s
        lsrb
        lsrb
        lsrb
        stb     >left
        ldd     >end
        lsra
        rorb
        lsrb
        lsrb
        subb    >left
        stb     >across
        bne     box1
        lda     >first          * all of it in one byte
        anda    >last
        sta     >first
box1    lda     9,s
        ldb     #32
        mul
        addb    >left
        adca    #0
        addd    #$0C00
        tfr     d,u
box2    lda     >first
        coma
        anda    ,u
        sta     ,u
        lda     >first
        anda    15,s
        ora     ,u
        sta     ,u
        ldb     >across
        beq     box5
        leax    1,u
        lda     15,s
        decb
        beq     box4
box3    sta     ,x+
        decb
        bne     box3
box4    lda     >last
        beq     box5
        coma
        anda    ,x
        sta     ,x
        lda     >last
        anda    15,s
        ora     ,x
        sta     ,x
box5    leau    32,u
        dec     13,s
        bne     box2
        puls    y,u,pc

masks   fcb     $FF,$7F,$3F,$1F,$0F,$07,$03,$01

_blit
        pshs    y,u
        ldx     6,s
        ldu     8,s
        lda     >_blit_rows
        sta     >left
        lda     13,s
        bne     clear
set     ldb     ,x
        beq     set1
        lda     11,s
        mul
        ora     ,u
        orb     1,u
        std     ,u
set1    leau    32,u
        ldb     >_blit_step
        abx
        dec     >left
        bne     set
        puls    y,u,pc

clear   ldb     ,x
        beq     clear1
        lda     11,s
        mul
        coma
        comb
        anda    ,u
        andb    1,u
        std     ,u
clear1  leau    32,u
        ldb     >_blit_step
        abx
        dec     >left
        bne     clear
        puls    y,u,pc

_expand
        pshs    y,u
        ldx     6,s
        ldu     8,s
        lda     11,s
        sta     >mode
        ldy     #twice
        lda     #8
        sta     >left
row     lda     #16
        sta     >across
column  ldb     ,x
        lsrb
        lsrb
        lsrb
        lsrb
        bsr     two
        ldb     ,x+
        andb    #15
        bsr     two
        dec     >across
        bne     column
        leax    16,x
        leau    32,u
        dec     >left
        bne     row
        puls    y,u,pc

two     ldb     b,y
        beq     done
        tfr     b,a
        tst     >mode
        bne     off
        ora     ,u
        orb     32,u
        bra     store
off     coma
        comb
        anda    ,u
        andb    32,u
store   sta     ,u
        stb     32,u
done    leau    1,u
        rts

twice   fcb     $00,$03,$0C,$0F,$30,$33,$3C,$3F
        fcb     $C0,$C3,$CC,$CF,$F0,$F3,$FC,$FF

        END
