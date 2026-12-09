; Beacon Relay is an authored, deterministic Atari 2600 guest for explicit
; F6 (four-bank) and F4 (eight-bank) cartridges. Every bank contains the same
; executable image, plus its own target/signature data at $FF01/$FF00. The
; initial hotspot read chooses bank zero; later stage reads use the stage as X.
; In both boards the LDA at HotspotRead is followed by an identical RTS in
; every bank, so execution continues at the same CPU address after switching.
;
; Control contract: title/start, fresh direction edges, clamped 16-cell cursor,
; bank-owned target collection, six-frame AUDC0=4/AUDF0=0/AUDV0=8 cue, terminal
; completion, and immediate guest Reset. Audio state is driven by guest frames;
; the separate model indexes its expectation by color clock and does not imply
; one host PCM sample per color clock.
;
; Raster: 262 lines, 192 visible kernel lines, black field, secondary-color
; status/rail guides and distinct cursor/target bands. The simple authored
; bitmap data below documents the fixed alphabet independently of any host
; font. Coordinates use the Phase 15 160x192 software crop.

    processor 6502
    include "regs.h"

    IFNDEF BEACON_FAMILY
        ERR
    ENDIF
    IF BEACON_FAMILY = 6
BANK_COUNT = 4
HOTSPOT_BASE = $1FF6
    ELSE
    IF BEACON_FAMILY = 4
BANK_COUNT = 8
HOTSPOT_BASE = $1FF4
    ELSE
        ERR
    ENDIF
    ENDIF

; RIOT RAM byte addresses; guest code initializes every state cell.
MODE      = $80
POS       = $81
COLLECTED = $82
TARGET    = $83
MARKER    = $84
CUE       = $85
PREVIOUS  = $86
INPUTS    = $87
EDGES     = $88
MASKP1    = $89
MASKP2    = $8A
MASKT1    = $8B
MASKT2    = $8C
MASKM1    = $8D
MASKM2    = $8E
HUDP0     = $8F
HUDP1     = $94
TERM_TMP  = $99

Reset      = $F000
Frame      = $F040
InitGame   = $F080
SelectBank = $F0A0
HotspotRead = $F0A2
EnterStage = $F0B0
Logic      = $F100
Kernel     = $F200
CellPf1    = $F800
CellPf2    = $F810
MeterPf1   = $F820
ActiveNumeratorRows = $F840
ActiveDenominatorRows = $F868
BeaconGlyphs = ActiveNumeratorRows
CodeSpanStart = $F000
CodeSpanEnd = $F800
DataSpanStart = $F800
DataSpanEnd = $F86D
TerminalCodeStart = $F86D
TerminalCodeEnd = $F970
BankFillStart = $F970
BankFillEnd = $FF00
BankMarker = $FF00
BankTarget = $FF01
HotspotFillerStart = $FFF4
HotspotFillerEnd = $FFFC

; Emit the reset/frame/state/bank-entry code into every bank. The only
; bank-selecting indexed read is HotspotRead, whose X value is range-bounded by
; COLLECTED and whose index never crosses the operand's page.
    MAC COMMON
    sei
    cld
    ldx #$FF
    txs
    lda #0
    ldx #$7F
.clear
    sta $80,x
    dex
    bpl .clear
    jsr InitGame
    jmp Frame
    ds Frame-.,$EA
    jsr Kernel
    jmp Frame
    ds InitGame-.,$EA
    lda #0
    sta MODE
    sta POS
    sta COLLECTED
    sta MARKER
    sta CUE
    sta PREVIOUS
    sta INPUTS
    sta EDGES
    lda #$FF
    sta TARGET
    ldx #0
    jsr SelectBank
    rts
    ds SelectBank-.,$EA
    ldx COLLECTED
    lda HOTSPOT_BASE,x
    rts
    ds EnterStage-.,$EA
    jsr SelectBank
    lda BankMarker
    sta MARKER
    lda BankTarget
    sta TARGET
    rts
TerminalTextEmit
    sta RESP0
    sta GRP0
    stx RESP1
    stx GRP1
    sty RESP0
    sty GRP0
    sta RESP1
    ldy TERM_TMP
    sta RESP0
    sty GRP1
    sta RESP1
    rts
ClearTerminalPlayers
    lda #0
    sta GRP0
    sta GRP1
    sty ENAM0
    sty ENABL
    sty ENAM1
    jmp TerminalAfterText
    ds Logic-.,$EA
    ENDM

; One ordinary sample is taken per guest frame. SWCHA and INPT4 are active-low
; hardware inputs, converted to the route contract's Left=1, Right=2, Fire=4.
; PREVIOUS is updated even on title/terminal frames, so holds and repeat events
; cannot become new moves. Both directions together are intentionally inert.
    MAC GUEST_LOGIC
    lda #0
    sta INPUTS
    lda SWCHA
    and #$40
    bne .notleft
    lda INPUTS
    ora #$01
    sta INPUTS
.notleft
    lda SWCHA
    and #$80
    bne .notright
    lda INPUTS
    ora #$02
    sta INPUTS
.notright
    bit INPT4
    bmi .nofire
    lda INPUTS
    ora #$04
    sta INPUTS
.nofire
    lda SWCHB
    and #$01
    bne .noreset
    jsr InitGame
    lda INPUTS
    sta PREVIOUS
    rts
.noreset
    lda CUE
    beq .cuequiet
    dec CUE
.cuequiet
    lda PREVIOUS
    eor #$FF
    and INPUTS
    sta EDGES
    lda MODE
    bne .notitle
    lda EDGES
    and #$04
    beq .saveinput
    lda #1
    sta MODE
    jsr EnterStage
    jmp .saveinput
.notitle
    cmp #2
    beq .saveinput
    lda INPUTS
    and #$03
    cmp #$03
    beq .collectcheck
    lda EDGES
    and #$01
    beq .tryright
    ldx POS
    beq .collectcheck
    dex
    stx POS
    jmp .collectcheck
.tryright
    lda EDGES
    and #$02
    beq .collectcheck
    ldx POS
    cpx #15
    bcs .collectcheck
    inx
    stx POS
.collectcheck
    lda POS
    cmp TARGET
    bne .saveinput
    inc COLLECTED
    lda #6
    sta CUE
    lda COLLECTED
    cmp #BANK_COUNT
    beq .complete
    jsr EnterStage
    jmp .saveinput
.complete
    lda #2
    sta MODE
    lda #$FF
    sta TARGET
.saveinput
    lda INPUTS
    sta PREVIOUS
    jsr PrepareHudRows
    lda MODE
    cmp #2
    bne .terminalinitdone
    jsr TerminalInit
.terminalinitdone
    rts
    ENDM

; Set the terminal's text and meter hardware while VBLANK is still active.
; The active kernel leaves the playfield and objects blank on completion.
    MAC GUEST_TERMINAL_INIT
TerminalInit
    lda #$15
    sta NUSIZ0
    sta NUSIZ1
    lda #$11
    sta CTRLPF
    lda #$5E
    sta COLUP0
    sta COLUP1
    sta COLUPF
    lda #$F0
    sta HMM0
    sta HMM1
    sta HMBL
    IF BEACON_FAMILY = 6
    lda #$A0
    sta HMP0
    lda #$B0
    sta HMP1
    ELSE
    lda #$80
    sta HMP0
    lda #$F0
    sta HMP1
    ENDIF
    rts
    ENDM

; Prepare board-specific all-filled meter object phases during its blank band.
; A is zero on entry. Horizontal targets are replay-calibrated below.
    MAC GUEST_TERMINAL_METER_POSITION
TerminalMeterPosition
    IF BEACON_FAMILY = 6
    bit TERM_TMP
    bit TERM_TMP
    bit TERM_TMP
    bit TERM_TMP
    bit TERM_TMP
    bit TERM_TMP
    bit TERM_TMP
    bit TERM_TMP
    bit TERM_TMP
    bit TERM_TMP
    nop
    sta RESP0
    sta RESP1
    sta RESM0
    sta RESM1
    sta HMOVE
    ELSE
    nop
    nop
    nop
    nop
    bit TERM_TMP
    bit TERM_TMP
    bit TERM_TMP
    bit TERM_TMP
    bit TERM_TMP
    bit TERM_TMP
    sta RESP0
    nop
    sta RESP1
    bit TERM_TMP
    bit TERM_TMP
    nop
    sta RESM0
    nop
    sta RESM1
    sta HMOVE
    ENDIF
    jmp TerminalMeterOutput
    ENDM

; The frame loop always enters the banked kernel through an address shared by
; all banks. The timer bounds the VBLANK work without shifting the raster.
    MAC GUEST_KERNEL
    lda #2
    sta WSYNC
    sta VBLANK
    sta VSYNC
    sta WSYNC
    lda #0
    sta HMM1
    sta PF0
    sta WSYNC
    sta WSYNC
    sta VSYNC
    lda #44
    sta TIM64T
    jsr Logic
    lda #4
    sta AUDC0
    lda #0
    sta AUDF0
    lda CUE
    beq .silent
    lda #8
.silent
    sta AUDV0
    lda #0
    sta COLUBK
    ldx POS
    lda CellPf1,x
    sta MASKP1
    lda CellPf2,x
    sta MASKP2
    ldx TARGET
    cpx #16
    bcs .nomasktarget
    lda CellPf1,x
    sta MASKT1
    lda CellPf2,x
    sta MASKT2
    jmp .targetready
.nomasktarget
    lda #0
    sta MASKT1
    sta MASKT2
.targetready
    ldx COLLECTED
    lda MeterPf1,x
    sta MASKM1
    lda #0
    sta MASKM2
.waitblank
    lda INTIM
    bne .waitblank
    sta VBLANK
    sta WSYNC
    lda MODE
    bne .gameplaykernel
    jmp .titleprobe
.gameplaykernel
    jmp BeaconGameplayDispatch

BeaconTerminalStatus
    ; Position the three 2px correction objects on y=72, then enable them
    ; after their y=73 samples have passed. The first COMPLETE line is y=74.
    ldx #73
.terminaltopgap
    sta WSYNC
    dex
    bne .terminaltopgap
    lda #0
    sta ENABL
    ldx #0
    stx HMM0
    stx HMBL
    stx HMM1
    bit TERM_TMP
    bit TERM_TMP
    bit TERM_TMP
    bit TERM_TMP
    bit TERM_TMP
    sta RESM0
    bit TERM_TMP
    bit TERM_TMP
    bit TERM_TMP
    sta RESBL
    bit TERM_TMP
    bit TERM_TMP
    bit TERM_TMP
    sta RESM1
    sta HMOVE
    sta WSYNC
    ; y=73: late-enable the correction marks after their x=122 samples.
    lda #2
    ldx #11
.terminalenablewait
    dex
    bne .terminalenablewait
    bit TERM_TMP
    bit TERM_TMP
    sta ENAM0
    sta ENAM1
    sta WSYNC
    jmp TerminalRowsA
.titleprobe
    ; NUSIZ5 text objects use a 16-clock window; both missile strokes are 2 clocks.
    lda #$15
    sta NUSIZ0
    lda #$15
    sta NUSIZ1
    lda #$31
    sta CTRLPF
    lda #0
    sta PF1
    sta PF2
    lda #$8E
    sta COLUP0
    sta COLUP1
    sta COLUPF
    lda #0
    sta HMBL
    lda #$F1
    sta CTRLPF
    lda #$C0
    sta HMM0
    lda #$F0
    sta HMM1
    lda #0
    sta GRP0
    sta GRP1
    ; The first title glyph row uses a reflected PF base plus seven latched
    ; NUSIZ5 windows and one M0 correction.  The fixed waits place its
    ; preparation line at crop y=60 and its exact source-row0 raster at y=62.
    ; Preposition the title's ball and M1 while disabled.  The selected
    ; compositor recipe uses RESBL h183, RESM1 h192, HMOVE h201;
    ; this line plus the shortened wait preserves the approved y=62 raster.
    sta WSYNC
    sta HMP0
    sta HMP1
    bit $80
    bit $80
    bit $80
    bit $80
    bit $80
    bit $80
    bit $80
    bit $80
    bit $80
    bit $80
    bit $80
    bit $80
    bit $80
    bit $80
    bit $80
    bit $80
    nop
    nop
    sta RESBL
    sta RESM1
    sta HMOVE
    sta WSYNC
    ldx #60
.titlewait
    sta WSYNC
    dex
    bne .titlewait
    ; Dark P0/P1 phase resets on y=61, then preload each next object while
    ; staying within the measured 76-cycle visible-line budget.
    ldx #$F3
    bit $80
    bit $80
    bit $80
    nop
    nop
    nop
    nop
    sta RESP0
    bit $80
    sta RESP1
    bit $80
    stx GRP0
    ldy #$CE
    sty GRP1
    bit $80
    bit $80
    bit $80
    bit $80
    nop
    nop
    lda #0
    sta RESM0
    ldx #$93
    ldy #$1A
    lda #$51
    bit $80
    bit $80
    ; Source row 0 at y=62.  Seven player windows, three reflected PF
    ; cells and the two-clock M0 stroke implement the frozen glyph mask.
    sta HMOVE
    stx ENAM0
    lda #$20
    sta PF1
    lda #$09
    sta PF2
    lda #$51
    nop
    nop
    sta RESP0
    sta GRP0
    sta RESP1
    stx GRP1
    sta RESP0
    sty GRP0
    sta RESP1
    lda #$DA
    sta GRP1
    sta RESP0
    stx GRP0
    sta RESP1
    bit $80
    nop
    nop
    sta RESP0
    ldx #$9A
    nop
    nop
    sta WSYNC
    ; Row 63 repeats the source bitmap without another HMOVE or object reset:
    ; each visible counter advances one full 160-clock line, so the positioned
    ; objects return to the same horizontal phases.  Prime the next player
    ; latches during HBLANK, then repeat the cycle-exact visible schedule.
    bit $80
    lda #$F3
    sta GRP0
    lda #$CE
    sta GRP1
    lda #$51
    ldx #$93
    ldy #$1A
    bit $80
    sta RESP0
    sta GRP0
    sta RESP1
    stx GRP1
    sta RESP0
    sty GRP0
    sta RESP1
    lda #$DA
    sta GRP1
    sta RESP0
    stx GRP0
    sta RESP1
    lda #$20
    sta HMM0
    lda #0
    sta RESP0
    sta PF1
    sta PF2
    sta WSYNC
    ; The next source glyph row keeps the latched player positions and moves
    ; the already enabled M0 two clocks left from the preceding row's stroke.
    sta HMOVE
    lda #$9A
    sta GRP0
    lda #$13
    sta GRP1
    lda #$9A
    ldx #$DB
    ldy #$13
    bit $80
    sta RESP0
    sta GRP0
    sta RESP1
    stx GRP1
    sta RESP0
    sty GRP0
    sta RESP1
    lda #$82
    sta GRP1
    sta RESP0
    sty GRP0
    sta RESP1
    lda #$D3
    sta GRP0
    nop
    sta RESP0
    nop
    nop
    nop
    sta WSYNC
    ; Repeat that source glyph row with the same fixed positions on y=65.
    bit $80
    lda #$9A
    sta GRP0
    lda #$13
    sta GRP1
    lda #$9A
    ldx #$DB
    ldy #$13
    bit $80
    sta RESP0
    sta GRP0
    sta RESP1
    stx GRP1
    sta RESP0
    sty GRP0
    sta RESP1
    lda #$82
    sta GRP1
    sta RESP0
    sty GRP0
    sta RESP1
    lda #$D3
    sta GRP0
    nop
    sta RESP0
    nop
    nop
    nop
    sta WSYNC
    ; Source row 2 at y=66: the player windows carry the complete two-clock
    ; mask; the persistent M0 stroke supplies x129–130.
    bit $80
    lda #$9A
    sta GRP0
    lda #$13
    sta GRP1
    lda #$13
    ldx #$82
    ldy #$DF
    bit $80
    sta RESP0
    stx GRP0
    sta RESP1
    sty GRP1
    sta RESP0
    sta GRP0
    sta RESP1
    stx GRP1
    lda #$CE
    sta RESP0
    sta GRP0
    sta RESP1
    bit $80
    nop
    nop
    sta RESP0
    ldx #$9A
    nop
    nop
    sta WSYNC
    ; Repeat source row 2 on y=67; positions and M0 phase advance naturally.
    bit $80
    lda #$9A
    sta GRP0
    lda #$13
    sta GRP1
    lda #$13
    ldx #$82
    ldy #$DF
    bit $80
    sta RESP0
    stx GRP0
    sta RESP1
    sty GRP1
    sta RESP0
    sta GRP0
    sta RESP1
    stx GRP1
    lda #$CE
    sta RESP0
    sta GRP0
    sta RESP1
    bit $80
    nop
    nop
    sta RESP0
    lda #$1E
    ldy #$D7
    nop
    sta WSYNC
    ; Source row 3 at y=68: PF1/PF2 supply x24–27 and x131–134 while
    ; seven player windows and the carried M0 dot supply the remaining mask.
    lda #$F3
    sta GRP0
    lda #$9F
    sta GRP1
    lda #$20
    sta PF1
    lda #0
    sta PF2
    lda #$1E
    sta RESP0
    stx GRP0
    sta RESP1
    sty GRP1
    sta RESP0
    sta GRP0
    sta RESP1
    ldy #$F2
    sty GRP1
    sta RESP0
    stx ENAM1
    sta RESP1
    lda #$CC
    sta GRP0
    nop
    sta RESP0
    nop
    nop
    nop
    sta WSYNC
    ; Repeat source row 3 on y=69.
    lda #$F3
    sta GRP0
    lda #$9F
    sta GRP1
    lda #$1E
    ldx #$82
    ldy #$D7
    nop
    nop
    nop
    sta RESP0
    stx GRP0
    sta RESP1
    sty GRP1
    sta RESP0
    sta GRP0
    sta RESP1
    ldy #$F2
    sty GRP1
    sta RESP0
    bit $80
    sta RESP1
    lda #$CC
    sta GRP0
    lda #0
    sta RESP0
    sta PF1
    sta PF2
    sta WSYNC
    ; Source row 4 at y=70 and its repeat on y=71.
    lda #$9A
    sta GRP0
    lda #$13
    sta GRP1
    lda #$1C
    ldx #$82
    ldy #$D3
    sta ENAM1
    bit $80
    sta RESP0
    stx GRP0
    sta RESP1
    sty GRP1
    sta RESP0
    sta GRP0
    sta RESP1
    stx GRP1
    lda #$CC
    sta RESP0
    bit $80
    sta RESP1
    sta GRP0
    nop
    nop
    sta RESP0
    nop
    nop
    nop
    sta WSYNC
    lda #$9A
    sta GRP0
    lda #$13
    sta GRP1
    lda #$1C
    ldx #$82
    ldy #$D3
    bit $80
    bit $80
    sta RESP0
    stx GRP0
    sta RESP1
    sty GRP1
    sta RESP0
    sta GRP0
    sta RESP1
    stx GRP1
    lda #$CC
    sta RESP0
    bit $80
    sta RESP1
    sta GRP0
    ldx #$9A
    nop
    sta RESP0
    nop
    nop
    nop
    sta WSYNC
    ; Source row 5 at y=72 and its repeat on y=73.
    lda #$9A
    sta GRP0
    lda #$13
    sta GRP1
    ; Motion registers are prepared here and applied after the repeated row.
    lda #0
    sta HMM0
    lda #$40
    sta HMM1
    lda #$16
    sta RESP0
    stx GRP0
    sta RESP1
    sty GRP1
    sta RESP0
    sta GRP0
    sta RESP1
    ldx #$82
    stx GRP1
    sta RESP0
    bit $80
    sta RESP1
    lda #$CC
    sta GRP0
    ldx #$9A
    sta RESP0
    sty GRP1
    lda #$16
    sta WSYNC
    ; Repeat source row 5 on y=73. Prepare CTRLPF while the playfield is still
    ; blank, then keep the measured player reset sequence unchanged.
    lda #$9A
    sta GRP0
    lda #$13
    sta GRP1
    lda #$20
    sta CTRLPF
    lda #$16
    bit $80
    nop
    sta RESP0
    stx GRP0
    sta RESP1
    sty GRP1
    sta RESP0
    sta GRP0
    sta RESP1
    ldx #$82
    stx GRP1
    sta RESP0
    sta RESM1
    sta RESP1
    lda #$CC
    sta GRP0
    lda #$20
    sta RESP0
    sty GRP1
    sta PF1
    sta WSYNC
    ; Source row 6 uses the measured player-start cadence with each mask loaded
    ; before its own RESP event. The playfield fills x25 and x61; M1 fills x93.
    sty HMOVE
    sty ENAM1
    lda #$F3
    sta GRP0
    ldy #$08
    sty PF2
    ldy #$93
    lda #$71
    ldx #$DF
    sta RESP0
    sta GRP0
    sta $0011
    sty GRP1
    sta RESP0
    stx GRP0
    sta RESP1
    ldy #$FA
    ldx #$CC
    lda #$00
    sta COLUPF
    sta RESP0
    sty GRP1
    sta RESP1
    stx GRP0
    sta RESP0
    ldy #$D3
    lda #$8E
    sta WSYNC
    ; Repeat source row 6 at y=75 with the same fixed object phases.
    sta COLUPF
    sty ENAM1
    lda #$F3
    sta GRP0
    sty GRP1
    ldy #$93
    lda #$71
    ldx #$DF
    nop
    sta RESP0
    sta GRP0
    sta $0011
    sty GRP1
    sta RESP0
    stx GRP0
    sta RESP1
    ldy #$FA
    ldx #$CC
    lda #$00
    sta COLUPF
    sta RESP0
    sty GRP1
    sta RESP1
    stx GRP0
    sta RESP0
    ldy #$D3
    lda #0
    sta ENABL
    sta ENAM0
    sta ENAM1
    sta PF1
    sta PF2
    sta GRP0
    sta GRP1
    ; Restore the proven SPACE: START color and resume its y=107 kernel.
    ldy #$8E
    sty COLUP1
    sty COLUPF
    sta PF1
    sta PF2
    sta HMM1
    ldx #$10
    stx HMM0
    ldx #$01
    stx CTRLPF
    ldx #23
.titlegap
    sta WSYNC
    dex
    bne .titlegap
    ; The fixed title tail synchronizes the dark object-preposition line and
    ; emits all seven start-label source rows without moving this landing.
    jmp $F970
TerminalAfterText
    ; Row6's second line jumps here after clearing objects, then syncs y=88.
    sta WSYNC
    sty ENAM1
    lda #$8E
    sta COLUP0
    sta COLUP1
    IF BEACON_FAMILY = 6
    lda #$20
    sta NUSIZ0
    sta NUSIZ1
    lda #$D0
    sta HMM0
    lda #$E0
    sta HMM1
    ELSE
    lda #$23
    sta NUSIZ0
    sta NUSIZ1
    lda #$90
    sta HMM0
    lda #0
    sta HMM1
    ENDIF
    ; A=0 stays live through the 15-line blank and the meter reset scheduler.
    lda #0
    ldx #14
.terminalmeterprep
    sta WSYNC
    dex
    bne .terminalmeterprep
    jmp TerminalMeterPosition
TerminalMeterOutput
    ; Positioning completes on y=103; this sync starts the filled y=104 band.
    sta WSYNC
    lda #$F0
    sta GRP0
    sta GRP1
    lda #2
    sta ENAM0
    sta ENAM1
    ldx #8
.terminalmeterbar
    sta WSYNC
    dex
    bne .terminalmeterbar
    txa
    sta GRP0
    sta GRP1
    sta ENAM0
    sta ENAM1
    ldx #80
.terminalbottomgap
    sta WSYNC
    dex
    bne .terminalbottomgap
    jmp FrameEnd
    ds $F6CF-.,$EA
.title_row2_landing
    ; Source row2 at y=106 includes the entry JMP in its HBLANK preload.
    lda #$82
    sta GRP0
    ldy #$51
    sty GRP1
    ldx #$82
    lda #$04
    nop
    sta RESBL
    sta RESP0
    nop
    sta $0111
    stx GRP0
    sta RESP0
    sta GRP1
    sta RESP1
    lda #$22
    sta GRP0
    nop
    nop
    nop
    sta RESP0
    sty GRP1
    sta RESP1
    sta HMOVE
    ldx #0
    sta WSYNC
    ; Row 107 repeats row2; its second HMOVE advances the hidden ball.
    sta HMOVE
    lda #2
    sta ENAM0
    lda #$82
    sta GRP0
    ldy #$51
    sty GRP1
    ldx #$82
    lda #$04
    sta RESP0
    nop
    sta $0111
    stx GRP0
    sta RESP0
    sta GRP1
    sta RESP1
    lda #$22
    sta GRP0
    lda #$A0
    ; Move the late P1 mask load ahead of its second start.  This leaves h177
    ; for the M0 disable after its x93 dot, then h195 repositions M0 for row3.
    sty GRP1
    sta $0110
    sta ENAM0
    sta RESP1
    sta RESM0
    ; HMBL is consumed by row108 HMOVE; GRP0 already holds the row2 mask.
    lda #$A0
    sta HMBL
    lda #$A2
    sta WSYNC
    ; Row108 applies the final +6 ball motion and emits the row3 mask.
    sta HMOVE
    sta ENABL
    stx ENAM0
    lda #$73
    sta GRP0
    lda #$FA
    sta GRP1
    lda #$0E
    sta $0110
    ldx #$1E
    ldy #$FB
    sta $0111
    stx GRP0
    sta RESP0
    sta GRP1
    lda #$84
    sta GRP0
    sta $0111
    sta $0110
    sty GRP1
    sta RESP1
    sta GRP0
    sta RESP0
    lda #0
    sta HMBL
    ; Copy A ends at raw147 c0 so the repeated row starts on the next line.
    bit $0180
    ; Copy B at y=109 repeats the same row3 events and then enters row4.
    sta HMOVE
    sty ENABL
    stx ENAM0
    lda #$73
    sta GRP0
    lda #$FA
    sta GRP1
    lda #$0E
    sta $0110
    nop
    nop
    sta $0111
    stx GRP0
    sta RESP0
    sta GRP1
    lda #$84
    sta GRP0
    sta $0111
    sta $0110
    sty GRP1
    sta RESP1
    sta GRP0
    sta RESP0
    lda #0
    sta HMBL
    bit $80
    jmp $FB00
    nop
    lda #0
    sta COLUP0
    sta COLUP1
    sta PF1
    sta PF2
    sta CTRLPF
    ; Seven title-label raster lines replace the same number of blank lines.
    ldx #80
.titleblank
    sta WSYNC
    dex
    bne .titleblank
FrameEnd
    ; Finish the 192-line kernel, then hold VBLANK through line 261.
    lda #2
    sta VBLANK
    ; One line moved from overscan into the visible crop; keep the total frame
    ; at 262 lines so raw frame detection remains unchanged.
    ldx #28
.overscan
    sta WSYNC
    dex
    bne .overscan
    rts
    GUEST_TERMINAL_ROWS_D
    ENDM

; Fixed title rows are placed in the admitted bank fill region so the ordinary
; frame/game kernel remains within F000-F7FF.  Entry syncs the dark prep line;
; the final row1 line jumps to the in-kernel $F6CF row2 landing.
    MAC GUEST_TITLE_ROWS
    sta WSYNC
    ; Dark prep at y=100.  A=0 and HMM0=$10/HMM1=0 from the kernel prelude.
    ; Keep M1 enabled but black; restore its color after its dot.
    sta ENAM0
    bit $80
    sta ENABL
    sta GRP0
    sta GRP1
    ldx #$04
    ldy #$8E
    bit $80
    nop
    nop
    bit $80
    bit $80
    bit $80
    sta $0114
    nop
    bit $80
    bit $80
    bit $80
    sta RESM0
    nop
    bit $80
    bit $80
    nop
    sta RESM1
    sta $012A
    stx PF1
    sta HMM0
    sty ENAM1
    ; Source row0 at y=101.  The HBLANK loads P0/P1, enables BL, and preserves
    ; the exact adjacent RESP slots with absolute aliases where needed.
    lda #$7B
    sta GRP0
    lda #$F1
    sta GRP1
    ldx #$9F
    lda #2
    sta ENABL
    lda #$F8
    sta RESP0
    sta $0111
    sty GRP0
    sta RESP0
    sta GRP0
    sta RESP0
    ldy #$73
    lda #$0F
    sta GRP1
    sta RESP1
    sty GRP1
    sta RESP0
    sta $0111
    stx GRP0
    sta RESP0
    sta WSYNC
    ; Repeat source row0 at y=102 without moving BL/M0/M1.
    lda #$7B
    sta $011B
    lda #$F1
    sta GRP1
    ldx #$9F
    ldy #$8E
    lda #$F8
    nop
    bit $80
    sta RESP0
    sta $0111
    sty GRP0
    sta RESP0
    sta GRP0
    sta RESP0
    ldy #$73
    lda #$0F
    sta GRP1
    sta RESP1
    sty GRP1
    sta RESP0
    sta $0111
    stx GRP0
    sta RESP0
    sta WSYNC
    ; Final row0 copy sends M1 to x145 after its x133 dot.
    lda #$7B
    sta $011B
    lda #$F1
    sta GRP1
    ldx #$9F
    ldy #$8E
    lda #$F8
    nop
    bit $80
    sta RESP0
    sta $0111
    sty GRP0
    sta RESP0
    sta GRP0
    sta RESP0
    ldy #$73
    lda #$0F
    sta GRP1
    sta RESP1
    sty GRP1
    sta RESP0
    sta $0111
    stx GRP0
    sta RESP0
    sta RESM1
    lda #0
    sta WSYNC
    ; Source row1 at y=104: clear the title-only PF1 gate.
    sta PF1
    lda #2
    sta ENAM0
    lda #$82
    sta GRP0
    ldy #$51
    sty GRP1
    ldx #$8A
    lda #$04
    sta RESP0
    sta ENABL
    sta RESP1
    stx GRP0
    sta RESP0
    sta GRP1
    sta RESP1
    lda #$22
    sta GRP0
    nop
    nop
    nop
    sta RESP0
    sty GRP1
    sta RESP1
    lda #$80
    sta HMBL
    sta WSYNC
    ; Repeat row1 at y=105, then hand off to the existing row2 landing.
    sty ENABL
    lda #2
    sta ENAM0
    lda #$82
    sta GRP0
    ldy #$51
    sty GRP1
    ldx #$8A
    lda #$04
    sta RESP0
    nop
    sta $0111
    stx GRP0
    sta RESP0
    sta GRP1
    sta RESP1
    lda #$22
    sta GRP0
    nop
    nop
    nop
    sta RESP0
    sty GRP1
    sta RESP1
    lda #$21
    sta CTRLPF
    sta WSYNC
    jmp $F6CF
    ENDM
    MAC GUEST_GUIDELINE
    lda #$77
    sta GRP0
    lda #$EE
    sta GRP1
    ldx #2
    bit $80
    bit $80
    sta RESP0
    sta RESP1
    nop
    nop
    stx NUSIZ0
    stx NUSIZ1
    stx RESP0
    stx RESP1
    lda #3
    nop
    sta NUSIZ0
    sta NUSIZ1
    sta RESP0
    sta RESP1
    rts
    ENDM

; Each image bank is 4096 bytes, starts executing at $F000, and owns the two
; bytes copied by EnterStage. The entire F6/F4 hotspot range is $EA filler;
; F4 $FFFA-$FFFB are two of those hotspot bytes, while reset remains $FFFC.
; The terminal string is eight 10px-wide semibold glyphs across six 16px
; player windows. Each pair of scanlines shares its six literal masks.
    MAC TERM_FIRST
    lda #{1}
    sta GRP0
    lda #{2}
    sta GRP1
    lda #{6}
    sta TERM_TMP
    lda #{3}
    ldx #{4}
    ldy #{5}
    ENDM

    MAC TERM_REPEAT
    lda #{1}
    sta GRP0
    lda #{2}
    sta GRP1
    lda #{3}
    ldy #{5}
    ENDM

    MAC TERM_EMIT_INLINE
    sta RESP0
    sta GRP0
    stx RESP1
    stx GRP1
    sty RESP0
    sty GRP0
    sta RESP1
    ldy TERM_TMP
    sta RESP0
    sty GRP1
    sta RESP1
    ENDM

    MAC GUEST_TERMINAL_ROWS_A
TerminalRowsA
    TERM_FIRST $71,$93,$F2,$1F,$FB,$C0
    jsr TerminalTextEmit
    sta WSYNC
    TERM_REPEAT $71,$93,$F2,$1F,$FB,$C0
    nop
    nop
    bit TERM_TMP
    bit TERM_TMP
    bit TERM_TMP
    bit TERM_TMP
    TERM_EMIT_INLINE
    sty ENAM0
    sta WSYNC
    sty ENAM1

    TERM_FIRST $9A,$DF,$9A,$10,$62,$00
    jsr TerminalTextEmit
    sta WSYNC
    TERM_REPEAT $9A,$DF,$9A,$10,$62,$00
    bit TERM_TMP
    bit TERM_TMP
    nop
    nop
    jsr TerminalTextEmit
    sta WSYNC

    TERM_FIRST $82,$DF,$9A,$10,$62,$00
    bit TERM_TMP
    jsr TerminalTextEmit
    sta WSYNC
    TERM_REPEAT $82,$DF,$9A,$10,$62,$00
    bit TERM_TMP
    bit TERM_TMP
    nop
    nop
    jsr TerminalTextEmit
    sta WSYNC
    sta ENAM1

    TERM_FIRST $82,$DF,$F2,$1E,$63,$80
    jsr TerminalTextEmit
    sta WSYNC
    TERM_REPEAT $82,$DF,$F2,$1E,$63,$80
    bit TERM_TMP
    bit TERM_TMP
    nop
    nop
    bit TERM_TMP
    bit TERM_TMP
    TERM_EMIT_INLINE
    sty ENAM1
    bit $80
    sta WSYNC
    jmp TerminalRowsB
    ENDM

    MAC GUEST_TERMINAL_ROWS_B
TerminalRowsB
    TERM_FIRST $82,$D3,$82,$10,$62,$00
    jsr TerminalTextEmit
    sta WSYNC
    jmp TerminalRowsC
    ENDM

    MAC GUEST_TERMINAL_ROWS_C
TerminalRowsC
    TERM_REPEAT $82,$D3,$82,$10,$62,$00
    bit $0140
    bit TERM_TMP
    jsr TerminalTextEmit
    sta WSYNC

    TERM_FIRST $9A,$D3,$82,$10,$62,$00
    bit TERM_TMP
    jsr TerminalTextEmit
    sta WSYNC
    TERM_REPEAT $9A,$D3,$82,$10,$62,$00
    nop
    nop
    bit TERM_TMP
    bit TERM_TMP
    bit TERM_TMP
    bit TERM_TMP
    TERM_EMIT_INLINE
    sta ENAM0
    sta ENABL
    sta WSYNC
    sta ENAM1

    TERM_FIRST $71,$93,$83,$DF,$63,$C0
    jsr TerminalTextEmit
    sta WSYNC
    jmp TerminalRowsD
    ENDM

    MAC GUEST_TERMINAL_ROWS_D
TerminalRowsD
    TERM_REPEAT $71,$93,$83,$DF,$63,$C0
    nop
    nop
    bit TERM_TMP
    bit TERM_TMP
    bit TERM_TMP
    TERM_EMIT_INLINE
    jmp ClearTerminalPlayers
    ENDM

    MAC BANK
    org {1}
    rorg $F000
    COMMON
    ds $F100-.,$EA
    GUEST_LOGIC
    GUEST_TERMINAL_INIT
    GUEST_TERMINAL_METER_POSITION
    ds $F200-.,$EA
    GUEST_KERNEL
    ds $F800-.,$EA
    ; One-hot 4px playfield masks for 16 rail cells and a bounded meter count.
    .byte $80,$40,$20,$10,$08,$04,$02,$01
    .byte $00,$00,$00,$00,$00,$00,$00,$00
    ds $F810-.,$EA
    .byte $00,$00,$00,$00,$00,$00,$00,$00
    .byte $01,$02,$04,$08,$10,$20,$40,$80
    ds $F820-.,$EA
    ; Bounded collected-count masks, including the terminal F4 count of eight.
    .byte $00,$80,$C0,$E0,$F0,$F8,$FC,$FE,$FF
    ds ActiveNumeratorRows-.,$EA
    ; Player-ready high-three-bit masks for the active stages 1 through 8.
    ; They encode the approved independent 3x5 glyph table without host fonts.
    .byte $40,$C0,$40,$40,$E0 ; 1
    .byte $E0,$20,$E0,$80,$E0 ; 2
    .byte $E0,$20,$E0,$20,$E0 ; 3
    .byte $A0,$A0,$E0,$20,$20 ; 4
    .byte $E0,$80,$E0,$20,$E0 ; 5
    .byte $E0,$80,$E0,$A0,$E0 ; 6
    .byte $E0,$20,$40,$40,$40 ; 7
    .byte $E0,$A0,$E0,$A0,$E0 ; 8
    ds ActiveDenominatorRows-.,$EA
    IF BEACON_FAMILY = 6
    .byte $A0,$A0,$E0,$20,$20 ; 4
    ELSE
    .byte $E0,$A0,$E0,$A0,$E0 ; 8
    ENDIF
    ds DataSpanEnd-.,$EA
    GUEST_TERMINAL_ROWS_A
    ds TerminalCodeEnd-.,$EA
    GUEST_TITLE_ROWS
    ds $FAAE-.,$EA
    GUEST_GUIDELINE
    ds $FAD6-.,$EA
    GUEST_TERMINAL_ROWS_B
    ds $FB00-.,$EA
    ; Row4 at crop y=110. The kernel JMP reaches this entry at raw148 h6 with
    ; A=0, so ENABL commits at h12 without an extra WSYNC or immediate load.
    sta ENABL
    lda #$11
    sta CTRLPF
    lda #$0A
    sta GRP0
    lda #$11
    sta GRP1
    ldx #$8A
    sta RESP0
    lda #$82
    sta $0111
    sta GRP0
    sta RESP0
    stx ENABL
    nop
    sta $0114
    lda #$44
    sta GRP1
    sta $0111
    stx GRP0
    sta RESP0
    ldy #$E0
    sta RESM1
    sta $0112
    bit $80
    sta WSYNC
    ; Repeat row4 at y=111.
    lda #0
    sta ENABL
    lda #$11
    sta CTRLPF
    lda #$0A
    sta GRP0
    lda #$11
    sta GRP1
    ldx #$8A
    sta RESP0
    lda #$82
    sta $0111
    sta GRP0
    sta RESP0
    stx ENABL
    nop
    sta $0114
    lda #$44
    sta GRP1
    sta $0111
    stx GRP0
    sta RESP0
    nop
    sta RESM1
    sta $0112
    bit $80
    sta WSYNC
    ; Final row4 copy disables M0 immediately after its last visible dot.
    lda #0
    sta ENABL
    lda #$11
    sta CTRLPF
    lda #$0A
    sta GRP0
    lda #$11
    sta GRP1
    ldx #$8A
    sta RESP0
    lda #$82
    sta $0111
    sta GRP0
    sta RESP0
    stx ENABL
    stx GRP0
    sta RESBL
    lda #$44
    sta GRP1
    sta $0111
    sta RESBL
    sta RESP0
    nop
    sta RESM1
    sta $0112
    bit $80
    sta WSYNC
    ; Source row5 at crop y=113 and its repeated copy at y=114. RESP starts
    ; are deliberately kept in the row-local cycle stream; the independent
    ; raster probe checks their output against the frozen glyph mask.
    lda #$0A
    sta GRP0
    lda #$88
    sta GRP1
    ldx #$8A
    ; Correct M1 by two clocks in HBLANK after row4's last sample; keep the
    ; repeated row5 copy on that phase without applying HMOVE again.
    sty HMM1
    sty HMOVE
    bit $80
    sta $0110
    lda #$8A
    sta GRP0
    sta RESP1
    sta $0110
    ldy #$20
    sty GRP1
    sta RESP1
    lda #$44
    sta GRP0
    nop
    sta RESP0
    stx GRP0
    sta RESP0
    bit $80
    bit $80
    nop
    bit $80
    sta WSYNC
    ; Repeat source row5 on y=114.
    lda #$0A
    sta GRP0
    lda #$88
    sta GRP1
    ldx #$8A
    bit $80
    bit $80
    bit $80
    sta $0110
    lda #$8A
    sta GRP0
    sta RESP1
    sta $0110
    ldy #$20
    sty GRP1
    sta RESP1
    lda #$44
    sta GRP0
    lda #$F2
    sta RESP0
    stx GRP0
    sta RESP0
    sta GRP0
    ldy #$11
    sty GRP1
    bit $80
    sta WSYNC
    ; Source row6 at y=115. Each object reset is placed nine clocks apart.
    ldx #$F8
    ldy #$F0
    lda #$70
    sta $011E
    bit $80
    bit $80
    bit $80
    bit $80
    sta RESP0
    sta GRP0
    sta RESP1
    stx GRP1
    sta RESP0
    sta $0111
    sty GRP0
    lda #$88
    sta GRP1
    sta $0110
    sta GRP0
    ldy #$11
    sta RESP0
    sta $0111
    lda #$F2
    sta GRP0
    sty GRP1
    sta WSYNC
    ; Repeat source row6 at y=116, staging its successor at the same slots.
    ldx #$F8
    ldy #$F0
    lda #$70
    sta $011E
    bit $80
    bit $80
    bit $80
    bit $80
    sta RESP0
    sta GRP0
    sta RESP1
    stx GRP1
    sta RESP0
    sta $0111
    sty GRP0
    lda #$88
    sta GRP1
    sta $0110
    sta GRP0
    ldy #$11
    sta RESP0
    sta $0111
    lda #$F2
    sta GRP0
    sty GRP1
    sta WSYNC
    ; Return to the fixed blank interval after the complete title mask.
    lda #0
    sta ENABL
    sta ENAM0
    sta ENAM1
    sta GRP0
    sta GRP1
    ldx #75
.tailblank
    sta WSYNC
    dex
    bne .tailblank
    jmp $F7BE
PrepareHudRows
    lda MODE
    cmp #2
    beq .hudprepdone
    lda COLLECTED
    asl
    asl
    clc
    adc COLLECTED
    tax
    ldy #0
.hudnumrows
    lda ActiveNumeratorRows,x
    sta HUDP0,y
    inx
    iny
    cpy #5
    bne .hudnumrows
    ldy #0
.huddenrows
    lda ActiveDenominatorRows,y
    sta HUDP1,y
    iny
    cpy #5
    bne .huddenrows
.hudprepdone
    rts
BeaconGameplayDispatch
    lda MODE
    cmp #2
    bne .activekernel
    jmp BeaconTerminalStatus
.activekernel
    jmp ActiveHudKernel
ActiveHudKernel
    ; Active readout uses single-size players and a one-pixel ball. The 28-line
    ; top gap plus the seven-row reset/seed band places the five glyph rows at
    ; y35..39 while leaving y34 and y40 black.
    lda #0
    sta PF0
    sta PF1
    sta PF2
    sta GRP0
    sta GRP1
    sta ENABL
    sta ENAM0
    sta ENAM1
    sta VDELP0
    sta VDELP1
    lda #$70
    sta HMP0
    lda #$50
    sta HMP1
    lda #$70
    sta HMBL
    lda #0
    sta NUSIZ0
    sta NUSIZ1
    lda #$C0
    sta CTRLPF
    lda #$8E
    sta COLUP0
    sta COLUP1
    sta COLUPF
    ldx #28
.hudtopgap
    sta WSYNC
    dex
    bne .hudtopgap

    ; y28: P0 reset. The measured h153 seed is then moved 7+7+1 pixels left.
    ldx #5
    nop
    nop
.hudp0delay
    bit $80
    dex
    bne .hudp0delay
    sta RESP0
    sta WSYNC

    ; y29: P1 reset, followed by its five-pixel left correction.
    ldx #5
    nop
    bit $80
    nop
.hudp1delay
    bit $80
    dex
    bne .hudp1delay
    sta RESP1
    sta WSYNC

    ; y30: ball reset. Its measured seed receives seven plus four left steps.
    ldx #5
    nop
    nop
    nop
.hudballdelay
    bit $80
    dex
    bne .hudballdelay
    nop
    sta RESBL
    sta WSYNC

    ; y31 applies the first corrections; y32/y33 apply the remaining phases.
    sta HMOVE
    sta WSYNC
    lda #$70
    sta HMP0
    lda #0
    sta HMP1
    lda #$40
    sta HMBL
    sta HMOVE
    sta WSYNC
    lda #$20
    sta HMP0
    lda #0
    sta HMP1
    sta HMBL
    sta HMOVE
    sta WSYNC

    ; y34 clears motion and stages row 0 before its y35 WSYNC.
    lda #0
    sta HMP0
    sta HMP1
    sta HMBL
    sta HMOVE
    ldx HUDP0
    ldy HUDP1
    sta WSYNC

    ; Listing cycle ledger: CPU cycles from each visible line's first resumed
    ; instruction through its WSYNC store, including that store. Branch counts
    ; use taken=3/final-not-taken=2: y28 P0 reset=60; y29 P1 reset=60;
    ; y30 ball reset=60; y31 HMOVE=6; y32 position setup=21; y33 setup=19;
    ; y34 motion clear/row staging=23; y35 glyph 0 plus ENABL=28; y36 row 1=23;
    ; y37 row 2=21; y38 row 3=23; y39 row 4, twelve BIT waits and cleanup=62.
    ; Maximum is 62/76 cycles. Active-row TIA stores are 3 cycles apart; the
    ; delayed ENABL write is 5 cycles after GRP1. Only A/X/Y hold row values.
    ; Four TIA writes per glyph row are 3 CPU cycles apart (9CC), all before
    ; h44. A/X/Y stage the ball motion and both digit rows for each scanline.
    sta HMBL
    sta HMOVE
    stx GRP0
    sty GRP1
    lda #2
    sta ENABL
    ldx HUDP0+1
    ldy HUDP1+1
    lda #0
    sta WSYNC
    sta HMBL
    sta HMOVE
    stx GRP0
    sty GRP1
    ldx HUDP0+2
    ldy HUDP1+2
    lda #$10
    sta WSYNC
    sta HMBL
    sta HMOVE
    stx GRP0
    sty GRP1
    ldx HUDP0+3
    ldy HUDP1+3
    sta WSYNC
    sta HMBL
    sta HMOVE
    stx GRP0
    sty GRP1
    ldx HUDP0+4
    ldy HUDP1+4
    lda #0
    sta WSYNC
    sta HMBL
    sta HMOVE
    stx GRP0
    sty GRP1
    ; Twelve BIT waits place cleanup after denominator x84. Each line is below
    ; the 76-cycle budget; the final line clears before y40.
    lda #0
    bit $80
    bit $80
    bit $80
    bit $80
    bit $80
    bit $80
    bit $80
    bit $80
    bit $80
    bit $80
    bit $80
    bit $80
    sta GRP0
    sta GRP1
    sta ENABL
    sta WSYNC
    ldx #20
.hudlowergap
    sta WSYNC
    dex
    bne .hudlowergap
    jmp BeaconBoardBands
BeaconBoardBands
    ldx #20
.uppergap
    sta WSYNC
    dex
    bne .uppergap
    ; Cursor: sixteen 4px cells, mirrored by the TIA playfield halves.
    lda MASKP1
    sta PF1
    lda MASKP2
    sta PF2
    lda #$1E
    sta COLUPF
    ldx #6
.cursorlead
    sta WSYNC
    dex
    bne .cursorlead
    ; Seed mode 3 with blank graphics on y86, then start the guide kernel at
    ; h0 on y87.
    ldx #3
    stx NUSIZ0
    stx NUSIZ1
    sta WSYNC
    jsr $FAAE
    sta WSYNC
    jsr $FAAE
    sta WSYNC

    ; Clear player latches before their next phase wrap, then preserve the
    ; rest of the full-height cursor band.
    lda #0
    sta GRP0
    sta GRP1
    ldx #7
.cursortrail
    sta WSYNC
    dex
    bne .cursortrail
    lda #0
    sta PF1
    sta PF2
    lda #$8E
    sta COLUPF
    ldx #24
.middlegap
    sta WSYNC
    dex
    bne .middlegap
    ; Target uses a separate 16px-high band and the target color.
    lda MASKT1
    sta PF1
    lda MASKT2
    sta PF2
    lda #$5E
    sta COLUPF
    ldx #6
.targetlead
    sta WSYNC
    dex
    bne .targetlead
    sta WSYNC
    jsr $FAAE
    sta WSYNC
    jsr $FAAE
    sta WSYNC

    lda #0
    sta GRP0
    sta GRP1
    ldx #7
.targettrail
    sta WSYNC
    dex
    bne .targettrail
    lda #0
    sta PF1
    sta PF2
    lda #$8E
    sta COLUPF
    ldx #56
.lowergap
    sta WSYNC
    dex
    bne .lowergap
    jmp FrameEnd
    ds $FE69-.,$EA
    GUEST_TERMINAL_ROWS_C
    ds $FF00-.,$EA
    .byte {3}
    .byte {2}
    ds $FFFC-.,$EA
    .word Reset
    .word Reset
    ENDM

    IF BEACON_FAMILY = 6
    BANK 0,$03,$60
    BANK $1000,$01,$61
    BANK $2000,$09,$62
    BANK $3000,$0E,$63
    ELSE
    BANK 0,$02,$40
    BANK $1000,$01,$41
    BANK $2000,$06,$42
    BANK $3000,$04,$43
    BANK $4000,$0B,$44
    BANK $5000,$08,$45
    BANK $6000,$0D,$46
    BANK $7000,$07,$47
    ENDIF
