; pal_diagnostic: the project-authored PAL diagnostic guest, assembled with
; DASM for the 4 KiB cartridge at $F000. The guest exercises the vertical
; structure of the recommended 312-line PAL field (3 VSYNC lines, 45 VBLANK
; lines, 228 visible lines, 36 overscan lines), the 284 to 342 line sweep, the
; four VSYNC widths 1, 2, 3 and 4, all 128 TIA colour codes, the authored
; audio schedule, the two-load RIOT divide-by-64 schedule and a
; one-input-sample-per-visible-line cadence.
;
; The frame layout is fixed except for two independent selections. The VSYNC
; width selects how many whole lines VSYNC stays high. The line-count variant
; selects the overscan loop count only: 284 lines yields 8 overscan lines, 312
; yields 36, 336 yields 60 and 342 yields 66, while VSYNC, VBLANK and the 228
; kernel lines stay fixed. Both indices advance every fourth frame.
;
; Image layout: every byte not given a value is an explicit $EA fill, and the
; end of the code region and of every data region is asserted so nothing can
; overrun a fixed address. The code region is Reset..CODE_END; the first fill
; byte after the code region is the byte at CODE_END. The covered intervals are
; Reset..CODE_END, each table name..name_END, and $FFFA-$FFFF; every other byte
; is fill.
;
;   $F000        Reset and the frame loop
;   $F200        COLOR_TABLE     128 bytes, byte i is i
;   $F280        VSYNC_WIDTHS    1, 2, 3, 4
;   $F284        FRAME_VARIANTS  284, 312, 336, 342 (16-bit line counts)
;   $F28C        VARIANT_SAMPLES 877, 963, 1037, 1056 (per-frame audio samples)
;   $F294        AUDIO_SCHEDULE  three (visible line, AUDV0) pairs
;   $F29A        REGION_MARKERS  1 VSYNC, 2 VBLANK, 3 kernel, 4 overscan
;   $FFFA-$FFFF  vectors, all $F000
;
; The RIOT timer is programmed at the frame boundary, in line 0, with the
; divide-by-64 prescale. Its count is eight bits, so the frozen 370-interval
; schedule is authored as two loads, 255 then 115. The kernel services the first
; underflow with a once-per-line `bit TIMINT` poll and reads INTIM at the next
; frame boundary, storing it in INTIM_BOUND. That poll granularity means the
; second interval can be cancelled by the frame boundary; the guest records the
; observation rather than asserting a frame-spanning expiry. The 45-line VBLANK
; is ended by a WSYNC-count loop, not by the timer, so the timer schedule stays
; observable.

    processor 6502
    include "regs.h"

; RIOT RAM cells (offset equals address minus $80)
FRAME        = $80
VARIANT_IDX  = $81
WIDTH_IDX    = $82
INPUT_LAST   = $83
INTIM_BOUND  = $84
OVERSCAN_CNT = $85
WIDTH        = $86
INPUT_COUNT  = $88               ; per-frame visible-line input-sample count

; Frozen geometry equates, mirrored from the committed expectations header.
VSYNC_LINES   = 3
VBLANK_LINES  = 45
VBLANK_WAITS  = VBLANK_LINES - 1  ; 44 complete VBLANK-asserted lines (3-46)
VISIBLE_LINES = 228
FRAME_BASE    = 276              ; VSYNC + VBLANK + VISIBLE for a three-line VSYNC
OVERSCAN_BIAS = FRAME_BASE & $FF ; low byte of FRAME_BASE ($0114)

; Fixed entry and data addresses
Reset           = $F000
COLOR_TABLE     = $F200
VSYNC_WIDTHS    = $F280
FRAME_VARIANTS  = $F284
VARIANT_SAMPLES = $F28C
AUDIO_SCHEDULE  = $F294
REGION_MARKERS  = $F29A

    org $0000
    rorg $F000

Reset:
    sei
    cld
    ldx #$FF
    txs
    lda #0
    ldx #$7F
.clear
    sta $80,x                ; clear RIOT RAM $80-$FF, never the TIA
    dex
    bpl .clear
    jmp Frame

; One frame. The opening WSYNC ends the previous frame's last line, so the
; timer read and write below happen in line 0, the VSYNC boundary.
Frame:
    sta WSYNC
    lda INTIM                ; read the timer at the frame boundary (observation)
    sta INTIM_BOUND
    lda #0
    sta INPUT_COUNT          ; reset the per-frame input-sample counter
    lda #255                 ; divide-by-64: first part of the 370-interval frame
    sta TIM64T
    lda #2
    sta VSYNC                ; VSYNC high in line 0
    ldy WIDTH_IDX
    lda VSYNC_WIDTHS,y
    sta WIDTH
    ldx WIDTH
.vs
    sta WSYNC                ; VSYNC stays high for the selected whole lines
    dex
    bne .vs
    lda #0
    sta VSYNC                ; the fall opens the VBLANK region
    lda #2
    sta VBLANK
    ldx #VBLANK_WAITS        ; the current line is the first of the 45-line VBLANK region
.vb
    sta WSYNC
    dex
    bne .vb
    lda #0
    sta VBLANK
    lda #4
    sta AUDC0                ; pure tone, as the authored schedule names
    lda #3
    sta AUDF0
    ldx #0
.kernel
    sta WSYNC                ; one visible line
    txa
    and #$7F
    tay
    lda COLOR_TABLE,y        ; one colour-table entry per visible line
    sta COLUBK
    lda INPT4                ; exactly one input read per visible line
    sta INPUT_LAST
    inc INPUT_COUNT          ; accumulate the cadence, not just the last value
    cpx AUDIO_SCHEDULE+0     ; authored audio positions, in kernel-line order
    bne .a1
    lda AUDIO_SCHEDULE+1
    sta AUDV0
.a1
    cpx AUDIO_SCHEDULE+2
    bne .a2
    lda AUDIO_SCHEDULE+3
    sta AUDV0
.a2
    cpx AUDIO_SCHEDULE+4
    bne .a3
    lda AUDIO_SCHEDULE+5
    sta AUDV0
.a3
    bit TIMINT               ; first divide-by-64 underflow: load the remainder
    bpl .no_reload
    lda #115                 ; second part of the 370-interval frame
    sta TIM64T
.no_reload
    inx
    cpx #VISIBLE_LINES
    bne .kernel
    lda #2
    sta VBLANK
    ldy VARIANT_IDX
    lda FRAME_VARIANTS,y     ; low byte of the selected line count
    sec
    sbc #OVERSCAN_BIAS       ; every variant is $01xx, so the low-byte form is exact
    sta OVERSCAN_CNT
    tax
.os
    sta WSYNC
    dex
    bne .os
    inc FRAME
    lda FRAME
    and #$03
    bne .no_advance
    lda VARIANT_IDX
    clc
    adc #2                   ; table offsets are 0, 2, 4, 6
    and #$07
    sta VARIANT_IDX
    lda WIDTH_IDX
    clc
    adc #1
    and #$03
    sta WIDTH_IDX
.no_advance
    jmp Frame

    if . > COLOR_TABLE
        err
    endif
CODE_END:
    ds COLOR_TABLE-.,$EA

; 128 TIA colour codes, one per visible line. Byte i is i.
COLOR_TABLE:
    .byte 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15
    .byte 16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
    .byte 32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47
    .byte 48,49,50,51,52,53,54,55,56,57,58,59,60,61,62,63
    .byte 64,65,66,67,68,69,70,71,72,73,74,75,76,77,78,79
    .byte 80,81,82,83,84,85,86,87,88,89,90,91,92,93,94,95
    .byte 96,97,98,99,100,101,102,103,104,105,106,107,108,109,110,111
    .byte 112,113,114,115,116,117,118,119,120,121,122,123,124,125,126,127
COLOR_TABLE_END:
    if . > VSYNC_WIDTHS
        err
    endif
    ds VSYNC_WIDTHS-.,$EA

; Four VSYNC widths. Every width completes exactly one boundary.
VSYNC_WIDTHS:
    .byte 1,2,3,4
VSYNC_WIDTHS_END:
    if . > FRAME_VARIANTS
        err
    endif
    ds FRAME_VARIANTS-.,$EA

; Four line-count variants. The overscan loop count follows the selected one.
FRAME_VARIANTS:
    .word 284,312,336,342
FRAME_VARIANTS_END:
    if . > VARIANT_SAMPLES
        err
    endif
    ds VARIANT_SAMPLES-.,$EA

; Per-frame audio sample ceilings for the four variants.
VARIANT_SAMPLES:
    .word 877,963,1037,1056
VARIANT_SAMPLES_END:
    if . > AUDIO_SCHEDULE
        err
    endif
    ds AUDIO_SCHEDULE-.,$EA

; Three (visible line, AUDV0) pairs: lines 0, 76 and 152.
AUDIO_SCHEDULE:
    .byte 0,4,76,8,152,0
AUDIO_SCHEDULE_END:
    if . > REGION_MARKERS
        err
    endif
    ds REGION_MARKERS-.,$EA

; Region markers: 1 VSYNC, 2 VBLANK, 3 kernel, 4 overscan.
REGION_MARKERS:
    .byte 1,2,3,4
REGION_MARKERS_END:
    if . > $FFFA
        err
    endif
    ds $FFFA-.,$EA

    .word Reset              ; NMI
    org $FFC
    rorg $FFFC
    .word Reset              ; reset
    .word Reset              ; IRQ/BRK
; FROZEN-EXPECTATIONS-SHA256: 4132590ea90abcb0645a2219cee32373592277c2084c869deaa056df801df655
