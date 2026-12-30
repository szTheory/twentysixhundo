# PAL profile record

This record is the project's public authority for the PAL television profile. It
establishes figures, evidence classes and decisions only. The profile is shipped:
every host offers the region surface `ntsc` and `pal`, and this record remains
the single figure authority for the values the core and the hosts use. Every
figure a later phase copies into code or a static assert appears here first, with
exactly one evidence class and a cited basis.

## Scope and evidence classes

This is a gate and plan record, not an advertisement. It states what is
established, what is rejected and what remains a named limit. It carries no
private machine path, no capture digest and no content inventory.

Every figure in this record carries exactly one class:

- **derived-from-standard** - reduced by integer arithmetic from the one color
  clock recorded below, using a documented television or TIA structure.
- **vendor-nominal** - a measured crystal designation or a vendor nominal value,
  not a value this project derived.
- **observed-in-admitted-fixture** - read from a fixture this project admits with
  recorded provenance and rights.
- **prior-art** - supported by another implementation or a published model. A
  figure whose strongest support is prior-art is recorded as a limit, never as a
  derivation.

A figure never carries two classes. Secondary support is prose in the cited
basis cell, not a second class token. A figure with no cited basis cannot be
entered at all; it becomes a named limit in the limits section instead.

## Evidence-class table

The color clock is the single root and its row precedes every derived row. The
rejected broadcast values sit next to the chosen ones so a reader cannot mistake
one for the other. Phase 58, 59 and 60 supply the static asserts named in the
last column; this record is their source.

| Figure | Exact value | Decimal or unit | Evidence class | Cited basis | Consumed by | Asserted at |
|---|---|---|---|---|---|---|
| Color clock | 3546894 | 3,546,894 Hz | vendor-nominal | the measured TIA crystal designation for a PAL console; the prior-art clock survey corroborates it | 57, 58, 59, 60 | this gate; Phase 58 static assert |
| Line rate | 591149/38 | 15,556.6 Hz | derived-from-standard | the color clock over 228 clocks documented per line, reduced by six | 58 | Phase 58 static assert |
| Frame | 45473/912 | 49.8607 Hz | derived-from-standard | the color clock over 312 lines of 228 clocks (the recommended layout), reduced by 78 | 58, 60 | exact frame rational; Phase 58 static assert |
| CPU clock | 1182298 | 1,182,298 Hz | derived-from-standard | the three-to-one color-clock divider | 57 | Phase 57 profile row |
| Pacing clock | 3546894 | 3,546,894 Hz | derived-from-standard | the same integer as the video root, not a second declared clock | 60 | Phase 60 pacing assert |
| Audio denominator | 39015834 | - | derived-from-standard | eleven times the color clock | 59 | per-profile resampler pair |
| Audio ratio | 8000/591149 | exactly 48000 Hz | derived-from-standard | the step over the denominator, reduced by 66; the denominator is exactly 66 times the ratio denominator and the clock is exactly six times it | 59 | Phase 59 static assert |
| Pitch | 3546894/3579545 | 0.990878 | derived-from-standard | the color clock over the NTSC color clock | 59 | Phase 59 measured lane |
| No-sync bound | 80256 | 80,256 clocks, 352 lines | prior-art | the adopted 352-line policy sits above the surveyed 284-342 line range | 58 | presentation descriptor row and refusal lane |
| Crop | 160x228 | 228 rows | observed-in-admitted-fixture | the guest draws 228 rows; its measured nominal structure is 3/44/228/38, while 160 pixels follow from 228 clocks less 68 HBLANK | 58, 62 | descriptor row and timing lane |
| Display aspect | 4/3 | pixel aspect 19/10 | derived-from-standard | 4:3 is the published display aspect for both television standards; the 160-wide picture at pixel aspect 19/10 over 228 rows reduces to exactly 4/3, and 19/10 is this project's presentation choice | 58, 60 | descriptor and static assert |
| Rejected clock | 3562500 | - | derived-from-standard | the broadcast line rate paired with 228 clocks per line; recorded only and never used | record only | doc gate |
| Rejected frame rate | 50.08 | 50.08 Hz, 0.44 percent fast | derived-from-standard | the broadcast line rate over a 312-line field; recorded only and never used | record only | doc gate |
| PAL TIA revision | CO11903 / CO12296 | ambiguous, with v8 quirks | prior-art | the available sources identify a generic PAL TIA and name CO11903; CO12296 is unsourced and is retained only as an open question | record only | named limit |
| Palette | model fit, approximately 104 colours | approx. 104 colours | prior-art | Eric Ball's 2003 stella-list hue-phase formula; the fixture's hardware-confirmed colour names calibrate it, and the confirmed-name count is itself an open question (the admitted fixture pins one name, the survey lists six) | 58 | Phase 58 table and doc gate |

## Timing derivation

One integer is the root: the PAL TIA color clock `3546894`, stated in hertz and
tagged vendor-nominal. Every other timing figure is an integer reduction of that
one number. No figure is derived from fifty hertz and no figure is derived from
the broadcast line rate.

- Line rate: the clock over the 228 clocks documented for one line,
  `3546894 / 228`, reduced by the common factor six to `591149/38`, documented
  as 15,556.6 Hz.
- Frame: the clock over 312 lines of 228 clocks, `3546894 / 71136`, reduced by
  78 to `45473/912`, documented as 49.8607 Hz. The 312-line layout is the
  recommended layout, not a universal one.
- CPU clock: the clock divided by three, `1182298`, an exact integer.
- Audio denominator: eleven times the same clock, `39015834`.
- Pacing clock: the same integer as the video root, `3546894`.

The one-numerator rule is absolute. The video rational and the audio denominator
use the same numerator. The audio ratio `8000/591149` reduces by 66 from
`528000/39015834`, and `591149 * 6 = 3546894`, so the ratio is exactly 48000 Hz
under the clock. A second numerator for the audio denominator is the
mixed-master defect this record forbids.

The crystal is stated as 3,546,894 Hz. Its nominal designation is 3.546894 MHz,
which is one hertz below the exact decimal product of the standard's nominal
multiple; that one-hertz truncation is named here rather than hidden. The
894/895 difference between candidate masters is unmeasurable in this project and
is recorded as unmeasurable, not resolved.

### The rejected fork

The broadcast PAL line rate is 15,625 Hz. It is rejected as this record's root
because it is a standard's line rate rather than the measured color clock, and
because its clock and its frame value do not reduce from the same integer. Over
a 312-line field the broadcast line rate gives 15,625 divided by 312, documented
as 50.08 Hz, which is 0.44 percent fast against the chosen 49.8607 Hz. The clock
that pairs with the broadcast line rate is 3,562,500 Hz. Both rejected values are recorded by value only: no accepted literal in this
record, and none in a later phase, may be derived from fifty hertz or from the
broadcast line rate. The two rejected literals above are themselves the
broadcast-derived quantities, and they exist only to be named and refused. The
arithmetic lane recomputes the relation between these stated values from the
integers themselves rather than trusting prose, and a record that swaps the
rejected clock and the rejected frame rate fails that lane.

## Audio-resampler decision

The audio stage keeps the NTSC mechanism and changes only its numbers. The step
is 528000 output samples per resampler unit, the denominator is eleven times the
color clock, `11 x 3546894` = 39015834, and the ratio is 8000/591149. Under the
clock that ratio is exactly 48000 Hz: the denominator is sixty-six times the
ratio denominator, and the clock is exactly six times it. The Kaiser-beta8
kernel, the sixteen-tap ring and the Q30 DC-blocker pole are unchanged; only the
step, denominator and phase bound differ per profile.

The pitch ratio is 3546894/3579545, documented as 0.990878, so a 1,000 Hz input
renders at 990.878 Hz. That is a property of the two color clocks, not a
correction applied to the resampler.

Per-frame output samples follow the frame length. The table gives the rounded-up
count for each documented frame length:

| Frame lines | Samples per frame (rounded up) |
|---|---|
| 262 | 809 |
| 284 | 877 |
| 312 | 963 |
| 336 | 1037 |
| 342 | 1056 |
| 352 | 1087 |

The shipped stop-silence literal is not the rounded-up per-frame count. It is
the nominal 262-line per-frame count truncated to whole samples: 801 for NTSC
(262 x 228 clocks at 528000/39375000) and 808 for PAL (262 x 228 clocks at
8000/591149). `hosts/libretro/audio.h` ships both values and the adapter selects
one by the loaded region, so a stop submits the nominal 262-line silence.

That choice is a documented limit. The conservative ceiling for the PAL
262-line count is 809 samples, one above the shipped 808; a 312-line frame would
need 963. A PAL machine that stops after a 262-line frame can therefore submit
one sample fewer than a strict ceiling would, because the shipped value is the
truncation of the nominal count and not a claim that it covers every frame. The
reopening trigger is an observed PAL stop-silence underrun in a frontend, or a
change to the PAL 262-line layout or the audio ratio; either re-opens this limit
and the shipped literal together.

The per-call scratch count at the 65536-clock advance cap is 887 samples. The
libretro accumulator must be sized for the widest frame with a floor of at least
1,152 samples; Phase 59 owns the constant, the profile pair and their static
asserts, and must re-measure rather than copy this table.

Two alternatives are rejected with their costs. Reusing the NTSC denominator
would produce a wrong output rate for the PAL clock, because the ratio is a
property of the numerator and denominator together. A fixed per-frame sample
count would drift, because the ratio is rational and the per-frame product is
not an integer for any frame length.

## Snapshot-format decision

Phase 59 chose B-prime: NTSC wrote version 6 byte-identically and PAL wrote
version 7 at 562 bytes. This historical decision avoided a duplicate timing
byte and preserved the then-current NTSC wire. Its legacy domain remains in
force: 6 accepts profile wires 0/1 and 7 accepts wire 2. Versions 1–5 retain
their original profile semantics. The historical `TWX_SNAPSHOT_FORMAT_VERSION_PAL`
selected version 7. The historical field layout and the
byte-identical 6/7 payload projection remain regression references, with
version and header differences checked explicitly.

Phase 65 extends the decision: all nine boards now write 692-byte version 8
for NTSC wires 0/1 and version 9 for PAL wire 2. Both use a 64-byte header and
628-byte payload. The version and profile together select the timing domain;
a disagreement is `TWX_INVALID_SNAPSHOT` before identity comparison or payload
decoding. A refused restore preserves the live machine and input buffer. The
SDL3 host reports cross-region refusal with a fixed path-free line. See the
[current wire contract](snapshot-format.md#current-formats-and-historical-records)
for the complete version table, identity and cartridge state.

## Presentation decision

The crop is 160x228: 160 picture clocks per line and 228 visible rows, not the
NTSC row count. The display aspect is 4/3 with pixel aspect 19/10, derived
against this crop. That basis is consistent with the NTSC row, which declares
the crop, not the full field, as the picture: the 160-wide picture at pixel
aspect 19/10 over 228 rows reduces to 4/3.

Two alternatives are rejected with their costs. A 104/57 display aspect treats
the full 312-line field as the 4:3 frame and the crop as 228/312 of its height;
that declares a picture narrower than the profile actually presents, so the
crop would be stretched horizontally against the crop-is-picture basis. A
416/285 display aspect adopts a measured 52:25 pixel aspect that this project
has not measured and cannot cite, and it disagrees with the crop-is-picture
basis by roughly nine percent. Both remain recorded so a later phase cannot
adopt one silently.

The publication rule is partial-write with blank fill. A frame shorter than the
crop publishes with the rows the kernel never drew left blank. The NTSC profile
keeps its exact-publish rule unchanged. A 262-line NTSC-authored kernel on a PAL
machine therefore still displays, with blank rows where the frame ends, and the
diagnostic's 228-row structure remains visible. Blank fill is implemented and
gated: the presentation clears at a frame boundary so an unwritten row presents
blank rather than stale pixels.

The no-sync bound is profile-derived: 228 clocks per line times 352 lines equals
80256 clocks, with a refusal lane that fires at the bound. Before the first frame
boundary, and again after a restore, the bound is 632 lines (144,096 clocks), the
same 280-line extension NTSC applies to reach 600 lines. The shipped crop top is 45,
so the first drawn line 48 sits at the top of the published window; the
window still admits a 262-line NTSC-authored picture without clipping. The SDL3
aspect static assert is per-profile, so the logical area follows the selected
region's 4:3 crop rather than a single hard-coded area.

The recommended 312-line field and the admitted guest's frozen table values
are reference geometry, not the emitted field length. Late-line raw samples
and consecutive VSYNC rises measure `variant + width - 2` lines: nominal
width 3 and variant 312 emit 3/44/228/38, or 313 lines. At width 4 the four
variants emit 286/314/338/344 lines, requiring 883/969/1043/1062 samples at
48 kHz. The table's 877/963/1037/1056 values describe the intended
three-line-VSYNC reference lengths. The 45-line crop is relative to VSYNC fall;
it does not mean the guest emits 45 complete top-blank lines. The timing and
negative-control lanes measure all 16 combinations and reject fixed lengths and
incorrect blank splits; the guest's natural schedule covers only four pairs.

No new public geometry accessor is added. The shared presentation descriptor in
`hosts/sdl3/presentation.h` is the single declaration site for width, height,
crop height, display aspect and frame lines, and Phases 57-60 extended that
descriptor rather than adding a parallel accessor.

## VSYNC boundary rule

The machine frame boundary becomes edge-based on the VSYNC signal for every
VSYNC width, so a one-line, two-line, three-line and four-line VSYNC each
complete exactly one boundary. The current tree instead requires three complete lines before it
counts a boundary; that is a presentation heuristic, not a sync rule, and it is
the rule this decision replaces. Colour loss on a short or odd VSYNC is a
separate documented limit and is never a reason to refuse the boundary. A
zero-value VSYNC write is a deassert, not a sync.

Phase 58 implements the rule together with the publication rule. Phase 57 stays
behaviour-neutral and changes no boundary behaviour.

## Region vocabulary

`region` is the host-facing word, with exactly the values `ntsc` and `pal` and a
default of `ntsc`. `profile` stays internal to the core. No `auto`, `secam` or
`pal-m` value exists on any host surface. A refused region prints one fixed
path-free line and exits before any window is created.

## Limits

SECAM is a documented limit. Its clock appears in this record only as the
rejected derivation, and `secam` is never a selector value on any host surface.

Colour loss is a documented limit. If it is ever modelled it is presentation
only, driven by an authored even-odd control, and never treated as a hardware
oracle.

The palette is a palette model fit, never exact and never hardware-derived. The
seven hardware-confirmed colour names are the calibration oracle, and a failed
name forces a palette limit rather than a table adjustment.

The PAL TIA revision is ambiguous between CO11903 and CO12296 with v8 quirks.
The available sources identify a generic PAL TIA only, so the revision is
recorded as a named limit.

The 65536-clock advance cap stays, and a PAL frame needs at least two advance
calls; the asymmetry is documented rather than hidden by raising the cap.

The authored PAL diagnostic's RIOT schedule is a documented limit. Its guest
detects the first divide-by-64 underflow once per kernel line (76 CPU clocks),
so the second interval's underflow can land at or past the 23712-clock frame
boundary and be cancelled by the next frame's first timer write. The frozen
23681-clock ideal and the 370-interval sum are arithmetic identities, not a
claim that the chain expires inside one frame.

The 352-line no-sync bound is a policy with prior-art support, not a hardware
claim. It sits above the surveyed 284-342 line range by design, so a real
342-line frame is admitted with margin; the bound is a refusal threshold, not a
measured device limit. The longer startup bound is project policy for software
that waits on a timer before its first VSYNC. The surveyed line range does not
cover startup, and it is not a hardware claim either.

A PAL build of the pinned missingno fixture is not admitted in this phase. Its
assembly from the pinned source, with its digest and provenance recorded, is
named as the next action. The headless-RetroArch lane stays deferred.

## Obligations for later phases

Phases 57-60 are complete. Phase 57 delivered profile identity and the
capability predicate while staying behaviour-neutral. Phase 58 delivered the
palette, the crop, the display aspect, the top row offset and the no-sync bound,
together with the geometry and 128-colour behaviour lanes for the authored
diagnostic. Phase 59 delivered the audio pair and the snapshot version rule,
together with the audio, snapshot and refusal lanes. Phase 60 delivered the
hosts, the region option and the per-profile presentation row. Phase 61 owns the
phrase-list rewrite, the public documents and the qualification rows.

The behaviour lanes for the authored diagnostic are registered by Phases 58, 59
and 61; a lane that could not pass before PAL behaviour existed was deferred
until the behaviour landed, so the tree never went red.
