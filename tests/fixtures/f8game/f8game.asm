; f8game: a small two-bank (F8, 8192 byte) Atari 2600 game authored for this
; project and assembled with DASM. A cursor moves along a row of sixteen cells
; with the joystick, a target cell is picked with a documented LFSR, reaching it
; scores and plays a short tone. Logic runs in bank 0 and the display kernel and
; the target-pick routine run in bank 1, so every frame crosses banks through
; trampolines in a common region.
;
; Image layout: bank 0 is image bytes 0..4095 and bank 1 is bytes 4096..8191;
; both run at $F000. Every byte not given a value is an explicit $EA fill, and
; the end of each code region is asserted so nothing can overrun a fixed
; address.
;
;   $F000-$F0FF  common region, byte-identical in both banks
;   $F100        Logic       (code in bank 0, RTS stub in bank 1)
;   $F200        Kernel      (code in bank 1, RTS stub in bank 0)
;   $F300        PickTarget  (code in bank 1, RTS stub in bank 0)
;   $F340/$F350  playfield mask tables (bank 1)
;   $FFF7        bank signature ($B0 in bank 0, $B1 in bank 1)
;   $FFFA-$FFFF  vectors, all $F000
;
; F8 hotspots: a read of $1FF8 selects bank 0 and a read of $1FF9 selects
; bank 1. The cartridge window is 4096 bytes, so $1FF7 is the signature.
;
; Picture: 262 lines per frame. Lines 0-2 hold VSYNC on, line 3 switches it
; off, lines 3-39 are VBLANK (ended by the RIOT 64-clock timer, so the logic
; run time never moves the picture), lines 40-231 are the 192 kernel lines and
; lines 232-261 are overscan.

    processor 6502
    include "regs.h"

; RIOT RAM cells (offset equals address minus $80)
MODE      = $80
POS       = $81
TARGET    = $82
SCORE     = $83
RNG       = $84
FRAME     = $85
DELAY     = $86
SOUND     = $87
LASTB     = $88
SPEED     = $89
LOGICBANK = $8A
PICKBANK  = $8B
DRAWBANK  = $8C
; Kernel scratch (not part of the checked state): playfield masks per band
MASKP1    = $90
MASKP2    = $91
MASKT1    = $92
MASKT2    = $93

; Fixed entry addresses shared by both banks
Reset      = $F000
Frame      = $F040
InitGame   = $F050
CallKernel = $F080
CallLogic  = $F0A0
CallPick   = $F0C0
Logic      = $F100
Kernel     = $F200
PickTarget = $F300
Pf1Tab     = $F340
Pf2Tab     = $F350

; ---------------------------------------------------------------------------
; Common region: emitted once per bank so both banks hold identical bytes.
    MAC COMMON
    ; $F000 Reset: clear RIOT RAM with an explicit loop (never the TIA), then
    ; set the boot state with the routine shared with the Reset switch path
    sei
    cld
    ldx #$FF
    txs
    lda #0
    ldx #$7F
.clr
    sta $80,x
    dex
    bpl .clr
    ldy #$FF                 ; boot LASTB (no switch pressed)
    jsr InitGame
    jmp Frame
    ds Frame-.,$EA
    ; $F040 Frame: the loop never returns
    jsr CallKernel
    jmp Frame
    ds InitGame-.,$EA
    ; $F050 InitGame: MODE 0, POS 0, TARGET 3, SCORE 0, RNG $A5, DELAY 0,
    ; SOUND 0, SPEED 3, LASTB = Y. Reached by JSR from Reset and by JMP from
    ; Logic; the RTS returns to whichever caller is on the stack.
    ; Cycles: 2 + 5*3 + 2 + 3 + 3 + 2 + 3 + 3 + 6 = 39
    lda #0
    sta MODE
    sta POS
    sta SCORE
    sta DELAY
    sta SOUND
    lda #3
    sta TARGET
    sta SPEED
    lda #$A5
    sta RNG
    sty LASTB
    rts
    ds CallKernel-.,$EA
    ; $F080 CallKernel: select bank 1, run the kernel, return with RTS
    lda $1FF9
    jmp Kernel
    ds CallLogic-.,$EA
    ; $F0A0 CallLogic: select bank 0, run the logic, select bank 1 again
    lda $1FF8
    jsr Logic
    lda $1FF9
    rts
    ds CallPick-.,$EA
    ; $F0C0 CallPick: select bank 1, pick a target, select bank 0 again
    lda $1FF9
    jsr PickTarget
    lda $1FF8
    rts
    ds $F100-.,$EA
    ENDM

; ---------------------------------------------------------------------------
; Bank 0: logic
    org $0000
    rorg $F000
    COMMON
    ; $F100 Logic: one call per frame. Cycle counts are per instruction; a
    ; taken branch costs one more than a branch not taken and no branch below
    ; crosses a page.
    inc FRAME                ; 5
    lda $1FF7                ; 4  bank signature
    sta LOGICBANK            ; 3
    lda SWCHB                ; 4
    tay                      ; 2  Y keeps the switches
    and #$01                 ; 2  Reset switch, active low
    bne .noreset             ; 3/2
    jmp InitGame             ; 3  Reset path: InitGame stores Y in LASTB
.noreset
    tya                      ; 2
    eor #$FF                 ; 2  pressed switches become ones
    and LASTB                ; 3  and were released last call
    and #$02                 ; 2  Select edge
    beq .nosel               ; 3/2
    lda SPEED                ; 3
    eor #$02                 ; 2  3 <-> 1
    sta SPEED                ; 3
.nosel
    sty LASTB                ; 3
    lda MODE                 ; 3
    bne .play                ; 3/2
    bit INPT4                ; 3  title: Fire (bit 7 low) starts play
    bmi .done                ; 3/2
    lda #1                   ; 2
    sta MODE                 ; 3
.done
    rts                      ; 6
.play
    lda SOUND                ; 3
    beq .nosnd               ; 3/2
    dec SOUND                ; 5
.nosnd
    lda DELAY                ; 3
    beq .move                ; 3/2
    dec DELAY                ; 5
    rts                      ; 6
.move
    lda SWCHA                ; 4
    asl                      ; 2  Right (bit 7) into carry, Left to bit 7
    tay                      ; 2
    bcs .left                ; 3/2
    ldx POS                  ; 3
    cpx #15                  ; 2
    bcs .left                ; 3/2 blocked Right falls through to Left
    inx                      ; 2
    stx POS                  ; 3
    jmp .moved               ; 3
.left
    tya                      ; 2
    bmi .nomove              ; 3/2
    ldx POS                  ; 3
    beq .nomove              ; 3/2
    dex                      ; 2
    stx POS                  ; 3
.moved
    lda SPEED                ; 3
    sta DELAY                ; 3
    cpx TARGET               ; 3
    bne .nomove              ; 3/2
    inc SCORE                ; 5
    lda #6                   ; 2
    sta SOUND                ; 3
    jsr CallPick             ; 6 (+57 round trip through bank 1)
.nomove
    rts                      ; 6
    if . > Kernel
        err
    endif
    ds Kernel-.,$EA
    ; $F200 Kernel: wrong-bank stub
    rts
    ds PickTarget-.,$EA
    ; $F300 PickTarget: wrong-bank stub
    rts
    ds $FFF7-.,$EA
    .byte $B0                ; $FFF7 bank signature
    .byte $EA,$EA            ; $FFF8-$FFF9 filler
    .word Reset              ; NMI
    .word Reset              ; reset
    .word Reset              ; IRQ/BRK

; ---------------------------------------------------------------------------
; Bank 1: kernel and target pick
    org $1000
    rorg $F000
    COMMON
    ; $F100 Logic: wrong-bank stub
    rts
    ds Kernel-.,$EA
    ; $F200 Kernel: one 262-line frame, then return with RTS
    lda $1FF7
    sta DRAWBANK
    lda #2
    sta WSYNC                ; start of line 0
    sta VBLANK
    sta VSYNC                ; VSYNC on in line 0
    sta WSYNC                ; line 1
    lda #0
    sta CTRLPF               ; repeated playfield, no priority or score mode
    sta PF0
    sta WSYNC                ; line 2
    sta WSYNC                ; line 3
    lda #0
    sta VSYNC                ; 5 cycles: VSYNC falls in line 3
    lda #44
    sta TIM64T               ; 6 cycles: VBLANK ends on this timer window
    jsr CallLogic            ; returns by cycle 37 + body of line 3 (<= 226)
    lda #4
    sta AUDC0
    lda #3
    sta AUDF0
    lda SOUND
    beq .quiet               ; A is zero when taken
    lda #8
.quiet
    sta AUDV0                ; at most 20 cycles after the return
    lda #0
    ldx MODE
    bne .bg
    lda #$62                 ; title background
.bg
    sta COLUBK
    ldx POS
    lda Pf1Tab,x
    sta MASKP1
    lda Pf2Tab,x
    sta MASKP2
    ldx TARGET
    lda Pf1Tab,x
    sta MASKT1
    lda Pf2Tab,x
    sta MASKT2               ; all of the above is done well before cycle 400
.wait
    lda INTIM                ; 4
    bne .wait                ; 3 taken: a round is 7 cycles
    sta VBLANK               ; A is 0: VBLANK ends in line 39, so line 40 is clear from clock 0
    sta WSYNC                ; end of line 39: releases at the start of line 40
    ; ---- kernel line 0 (line 40): score band, writes done by cycle 14
    sta PF2
    lda SCORE
    sta PF1
    lda #$8E
    sta COLUPF
    ldx #32                  ; lines 0..31
.band0
    sta WSYNC
    dex
    bne .band0
    ; ---- kernel line 32: blank, writes done by cycle 12
    lda #0
    sta PF1
    sta PF2
    ldx #16                  ; lines 32..47
.gap1
    sta WSYNC
    dex
    bne .gap1
    ; ---- kernel line 48: player band, writes done by cycle 21
    lda MASKP1
    sta PF1
    lda MASKP2
    sta PF2
    lda #$1E
    sta COLUPF
    ldx #48                  ; lines 48..95
.band1
    sta WSYNC
    dex
    bne .band1
    ; ---- kernel line 96: blank
    lda #0
    sta PF1
    sta PF2
    ldx #16                  ; lines 96..111
.gap2
    sta WSYNC
    dex
    bne .gap2
    ; ---- kernel line 112: target band, writes done by cycle 21
    lda MASKT1
    sta PF1
    lda MASKT2
    sta PF2
    lda #$5E
    sta COLUPF
    ldx #48                  ; lines 112..159
.band2
    sta WSYNC
    dex
    bne .band2
    ; ---- kernel line 160: blank tail
    lda #0
    sta PF1
    sta PF2
    ldx #32                  ; lines 160..191
.tail
    sta WSYNC
    dex
    bne .tail
    ; ---- line 232: overscan with VBLANK on
    lda #2
    sta VBLANK
    ldx #29                  ; WSYNC at the end of lines 232..260
.os
    sta WSYNC
    dex
    bne .os
    rts                      ; line 261
    if . > PickTarget
        err
    endif
    ds PickTarget-.,$EA
    ; $F300 PickTarget: record the bank, step the LFSR, pick the next target
    lda $1FF7                ; 4
    sta PICKBANK             ; 3
    lda RNG                  ; 3
    lsr                      ; 2  bit 0 into carry
    bcc .nox                 ; 3/2
    eor #$B8                 ; 2  Galois tap mask
.nox
    sta RNG                  ; 3
    and #$07                 ; 2
    sec                      ; 2
    adc POS                  ; 3  POS + 1 + (RNG and 7)
    and #$0F                 ; 2
    sta TARGET               ; 3
    rts                      ; 6
    if . > Pf1Tab
        err
    endif
    ds Pf1Tab-.,$EA
    ; $F340 playfield PF1 mask per cell (cells 0-7 are bits 7 down to 0)
    .byte $80,$40,$20,$10,$08,$04,$02,$01
    .byte $00,$00,$00,$00,$00,$00,$00,$00
    ; $F350 playfield PF2 mask per cell (cells 8-15 are bits 0 up to 7)
    .byte $00,$00,$00,$00,$00,$00,$00,$00
    .byte $01,$02,$04,$08,$10,$20,$40,$80
    ds $FFF7-.,$EA
    .byte $B1                ; $FFF7 bank signature
    .byte $EA,$EA            ; $FFF8-$FFF9 filler
    .word Reset
    .word Reset
    .word Reset
