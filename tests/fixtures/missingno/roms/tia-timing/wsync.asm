; wsync — a scanline lasts 76 CPU cycles. WSYNC halts the CPU until the
; next scanline starts.
;
; Writing any value to WSYNC pulls the CPU's RDY pin low, freezing the
; program mid-stream. The TIA releases RDY when the beam reaches the start
; of the next scanline. A scanline is 228 TIA colour clocks, and the CPU
; clock is the TIA clock divided by 3. Consecutive scanline starts are
; therefore exactly 76 CPU cycles apart, on NTSC and PAL alike. The RIOT has
; no RDY pin, so its timer keeps counting while the CPU is frozen. TIM1T
; makes that timer tick once per CPU cycle. It is the one stopwatch in the
; machine that runs through a WSYNC.
;
; A frozen CPU cannot count cycles. A raw timer reading would include the
; setup instructions and the unknown phase where the CPU resumes. The test
; therefore measures twice. Measurement A starts the timer, waits through
; ONE WSYNC, and reads the timer. Measurement B repeats that with
; byte-identical setup but two WSYNCs. All overhead cancels in the
; difference, leaving exactly the one extra scanline, so A - B must be 76.
;
;   CODE $01 = A - B != 76: a scanline is not 76 CPU cycles — or the timer
;              froze with the CPU, or TIM1T isn't ticking once per cycle
;              (timer-divisors isolates the cadence if this is ambiguous)
;
; Self-test: verdict in RESULT ($80); region-independent.

        processor 6502
        include "vcs.h"
        include "macro.h"
        include "result.h"

        org $F000

Reset:
        CLEAN_START
        TEST_BEGIN

        ; Measurement A: how far does the timer fall across ONE scanline?
        sta WSYNC               ; wait for a fresh scanline
        lda #$FF
        sta TIM1T               ; timer = $FF, ticking once per CPU cycle
        sta WSYNC               ; freeze until the next scanline starts
        lda INTIM
        sta $90                 ; A = timer after one scanline

        ; Measurement B: identical setup, but across two scanlines
        sta WSYNC               ; wait for a fresh scanline
        lda #$FF
        sta TIM1T               ; timer = $FF again
        sta WSYNC               ; freeze until the next scanline starts...
        sta WSYNC               ; ...and freeze through one more
        lda INTIM
        sta $91                 ; B = timer after two scanlines

        lda $90                 ; A - B: the setup overhead cancels, leaving
        sec                     ; exactly one scanline's worth of timer ticks
        sbc $91
        sta $92
        ASSERT_EQ $92, 76, $01  ; assert (A - B) == 76

        PASS_TEST

        include "result_screen.asm"

        org $FFFC
        .word Reset
        .word Reset
