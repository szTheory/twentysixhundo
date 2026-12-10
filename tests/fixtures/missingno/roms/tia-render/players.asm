; players — a player's 8 graphics bits are drawn most-significant bit
; first, at the left edge.
;
; A player is one of the TIA's movable objects; the TIA is the console's
; video chip. There are two players, each with its own 8-bit graphics
; register: GRP0 for player 0, GRP1 for player 1. When the electron beam
; reaches a player's horizontal position, the TIA shifts those 8 bits out
; one per pixel. A bit of 1 draws the player's colour, taken from COLUP0.
; A bit of 0 leaves the pixel transparent. The bit order is fixed: bit 7
; is drawn at the left edge and bit 0 at the right. The NUSIZ0 register
; can stretch each graphics bit to 2 or 4 pixels wide. This test runs the
; player at quad width, so each of the 8 bits becomes a 4-pixel column
; and the whole player is 32 pixels across.
;
; A self-test has no screen to inspect. It reads the player's shape
; through the missile-player collision latch, CXM1P bit 7. The probe is
; missile 1 at its narrowest, one pixel wide.
;
; The test sweeps the probe across the line in sixteen coarse steps,
; recording at each step whether the probe found a lit column. The 16
; answers form a 16-bit profile. The player carries the asymmetric
; pattern GRP0 = $B4 (1011 0100), drawn most-significant bit first at 4px
; per bit and spanning x = [37..69). Its lit columns sit at fixed
; positions, so the profile is a hardware constant. Only two steps land
; inside a lit column: step 9 at x=50 (bit 4) and step 11 at x=38
; (bit 7). Every other step misses. The expected profile is low byte $00,
; high byte $0A. A decoder that draws the bits least-significant bit
; first, or that misplaces the player, returns a different profile.
;
;   CODE $01 = low 8 probe positions wrong  (steps 0-7,  x 104..62)
;        $02 = high 8 probe positions wrong (steps 8-15, x 56..14)
;
; Self-test: verdict in RESULT ($80); region-independent.

        processor 6502
        include "vcs.h"
        include "macro.h"
        include "result.h"

VEC     = $8A                   ; RAM pointer for the computed jmp (2 bytes)
PROFILE = $90                   ; 2-byte collision bitfield ($90 lo, $91 hi)
IDX     = $92                   ; sweep index 0..STEPS-1
STEPS   = 16

        org $F000

Reset:
        CLEAN_START
        TEST_BEGIN

        lda #$0E
        sta COLUP0              ; player colour (any lit pixel shows this)
        lda #$B4               ; asymmetric pattern 1011 0100 (MSB-left check)
        sta GRP0
        lda #$07
        sta NUSIZ0             ; quad P0: each bit 4px, 32px total
        lda #$00
        sta NUSIZ1             ; missile 1 at its narrowest: 1px probe
        lda #$02
        sta ENAM1              ; enable missile 1 (the swept probe)

        jsr vertical_sync
        jsr vblank_lines        ; beam on

        sta WSYNC
        SLEEP 30
        sta RESP0              ; anchor the player, centred in the sweep

        lda #$00
        sta PROFILE            ; profile = 0000: no lit columns found yet
        sta PROFILE+1

        ldx #0                 ; step index 0..15
.sweep:
        stx IDX
        sta WSYNC              ; fresh scanline for this probe position
        txa                    ; VEC = Sled + step: entry point skips `step` NOPs
        clc
        adc #<Sled
        sta VEC
        lda #>Sled
        adc #0
        sta VEC+1
        jmp (VEC)              ; jump `step` NOPs into the sled
Sled:
        REPEAT STEPS
        nop                    ; each skipped NOP = 2 cycles = 6 colour clocks
        REPEND
        sta RESM1              ; strobe missile to x = 104 - 6*step

        sta CXCLR              ; clear the collision latches
        jsr latch              ; hold 2 beam-on lines so the overlap latches
        lda CXM1P
        and #$80               ; missile-1-vs-player-0: was this column lit?
        beq .miss              ; no overlap -> leave the profile bit clear

        lda IDX                ; hit: OR bit (step & 7) into the profile...
        and #$07
        tay
        lda Bit,y
        ldx IDX
        cpx #8
        bcc .lo                ; steps 0-7 -> low byte, steps 8-15 -> high byte
        ora PROFILE+1
        sta PROFILE+1
        jmp .next
.lo:
        ora PROFILE
        sta PROFILE
        jmp .next
.miss:
        nop
.next:
        ldx IDX
        inx
        cpx #STEPS
        bne .sweep             ; next probe position

        ASSERT_EQ PROFILE,   $00, $01   ; steps 0-7: no lit column found
        ASSERT_EQ PROFILE+1, $0A, $02   ; steps 8-15: bits 1,3 = steps 9,11 lit
        PASS_TEST

Bit:
        .byte $01,$02,$04,$08,$10,$20,$40,$80

; Two beam-on lines: enough for the static overlap to latch. Clobbers X (index in
; IDX).
latch:
        ldx #2
.ll:
        sta WSYNC
        dex
        bne .ll
        rts

        include "frame.asm"
        include "result_screen.asm"

        org $FFFC
        .word Reset
        .word Reset
