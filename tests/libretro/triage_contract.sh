#!/bin/sh
# Deck repro triage record contract.
#
# Usage:
#   sh tests/libretro/triage_contract.sh <doc> \
#       --mapper <mapper.c> --cartridge <cartridge_4k.c> \
#       --audio-frame <audio_frame.c> --av-info <libretro.c> \
#       --tia <tia.c> --video-h <video.h> [--control <case>]
#
# Positive mode fails closed unless the record exists and is non-empty, carries
# every required section heading (including the owner Deck human-check), names
# all three evidence classes, places the section-scoped mapper token in the
# right section, keeps each title's `Evidence needed` bullet, cites the
# canonical cartridge list and the Stella Programmer's Guide, contains no
# private machine path, planning-directory locator or copied cartridge byte
# run, and agrees with the live
# adapter and core: the mapper source holds all nine explicit values and no
# `auto`, the cartridge source holds the exact board-to-extent rows, the
# record's per-title extent claims match those rows, the record's wrong-mapper
# refusal quotes match the adapter's emitted message format, and the video
# header holds the bounded chunk constants.
#
# The positive mode also fails closed unless the section-scoped "Measured
# libretro pacing" table carries the exact frame-rate, sample-rate, chunk,
# sample-count and nominal-mean literals, and unless the audio-frame harness and
# the adapter av_info still hold those exact source literals, so a rounded or
# stale value in the record cannot drift from the measurement.
#
# The control mode mutates a temporary copy of the record and passes only when
# the mutated contract run is rejected with the named diagnostic. The mutation
# runs in a subshell so only that run fails; the wrapper itself exits 0 after
# printing its own uppercase PASS marker. A control never passes for another
# case's mutation.
#
# Every missing tool, malformed argument or unexpected result is a hard failure,
# never a skip.
set -eu
LC_ALL=C
export LC_ALL

usage() {
    echo "usage: $0 <doc> --mapper <mapper.c> --cartridge <cartridge_4k.c> --audio-frame <audio_frame.c> --av-info <libretro.c> --tia <tia.c> --video-h <video.h> [--control <case>]" >&2
}

fail() {
    echo "LIBRETRO_TRIAGE_FAIL: $*" >&2
    exit 1
}

doc=
mapper=
cartridge=
audio_frame=
av_info=
tia=
video_h=
control=

while [ "$#" -gt 0 ]; do
    case "$1" in
        --mapper)
            [ "$#" -ge 2 ] || { usage; exit 2; }
            mapper=$2
            shift 2
            ;;
        --cartridge)
            [ "$#" -ge 2 ] || { usage; exit 2; }
            cartridge=$2
            shift 2
            ;;
        --audio-frame)
            [ "$#" -ge 2 ] || { usage; exit 2; }
            audio_frame=$2
            shift 2
            ;;
        --av-info)
            [ "$#" -ge 2 ] || { usage; exit 2; }
            av_info=$2
            shift 2
            ;;
        --tia)
            [ "$#" -ge 2 ] || { usage; exit 2; }
            tia=$2
            shift 2
            ;;
        --video-h)
            [ "$#" -ge 2 ] || { usage; exit 2; }
            video_h=$2
            shift 2
            ;;
        --control)
            [ "$#" -ge 2 ] || { usage; exit 2; }
            control=$2
            shift 2
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        -*)
            echo "unknown argument: $1" >&2
            usage
            exit 2
            ;;
        *)
            if [ -z "$doc" ]; then
                doc=$1
            else
                echo "unexpected argument: $1" >&2
                usage
                exit 2
            fi
            shift
            ;;
    esac
done

[ -n "$doc" ] || { usage; exit 2; }
[ -n "$mapper" ] || { usage; exit 2; }
[ -n "$cartridge" ] || { usage; exit 2; }
[ -n "$audio_frame" ] || { usage; exit 2; }
[ -n "$av_info" ] || { usage; exit 2; }
[ -n "$tia" ] || { usage; exit 2; }
[ -n "$video_h" ] || { usage; exit 2; }

for tool in grep sed awk mktemp tr; do
    command -v "$tool" >/dev/null 2>&1 || fail "missing required tool: $tool"
done

work=$(mktemp -d) || fail "mktemp failed"
trap 'rm -rf "$work"' EXIT

# section <heading>: print the heading line and the body of that section, from
# the heading up to (but excluding) the next "## " heading.
section() {
    awk -v want="$1" '
        $0 == want { inside = 1; print; next }
        inside && /^## / { exit }
        inside { print }
    ' "$doc"
}

# section_in <file> <heading>: like section, but reads an explicit file so a
# control can inspect its mutated copy without disturbing the positive-mode
# global.
section_in() {
    awk -v want="$2" '
        $0 == want { inside = 1; print; next }
        inside && /^## / { exit }
        inside { print }
    ' "$1"
}

# check_positive <doc> <mapper> <cartridge> <audio-frame> <av-info> <tia> <video-h>
# Runs the full contract. Invoked in a subshell by the controls so a deliberate
# failure exits only that subshell.
check_positive() {
    doc=$1
    mapper=$2
    cartridge=$3
    audio_frame=$4
    av_info=$5
    tia=$6
    video_h=$7

    [ -f "$doc" ] || fail "record missing: $doc"
    [ -s "$doc" ] || fail "record empty: $doc"
    for source_file in "$mapper" "$cartridge" "$audio_frame" "$av_info" "$tia" "$video_h"; do
        [ -f "$source_file" ] || fail "source missing: $source_file"
    done

    # Required section headings, each on its own line.
    for heading in \
        "## Evidence classes" \
        "## Owner Deck human-check" \
        "## Beamrider" \
        "## Space Invaders" \
        "## Ms. Pac-Man" \
        "## Missile Command" \
        "## Phase 41 title outcomes" \
        "## Evidence limits"
    do
        grep -qxF -- "$heading" "$doc" || fail "missing heading: $heading"
    done

    # The owner human-check section must still carry the mapper token and all
    # four title rows, so deleting the section body fails closed as well.
    section "## Owner Deck human-check" | grep -qF -- "twx_mapper" \
        || fail "section ## Owner Deck human-check lacks twx_mapper"
    for title in Beamrider "Space Invaders" "Ms. Pac-Man" "Missile Command"; do
        section "## Owner Deck human-check" | grep -qF -- "| $title |" \
            || fail "section ## Owner Deck human-check lacks row: $title"
    done

    # Each title must keep its Evidence needed bullet so the owner acceptance
    # condition cannot be silently dropped.
    for title in Beamrider "Space Invaders" "Ms. Pac-Man" "Missile Command"; do
        section "## $title" | grep -qF -- "Evidence needed" \
            || fail "section ## $title lacks Evidence needed"
    done

    # The three evidence classes must all be named.
    for class in owner-observed measured derived; do
        grep -qF -- "$class" "$doc" || fail "missing evidence class: $class"
    done

    # The mapper token must appear in the correct section, so a token in another
    # section cannot satisfy the check.
    section "## Beamrider" | grep -qF -- '- Classification: `f8-8k`' \
        || fail "section ## Beamrider lacks classification f8-8k"
    section "## Space Invaders" | grep -qF -- '- Classification: `unbanked-4k`' \
        || fail "section ## Space Invaders lacks classification unbanked-4k"
    section "## Ms. Pac-Man" | grep -qF -- '- Required load mapper: `f8-8k`' \
        || fail "section ## Ms. Pac-Man lacks required load mapper f8-8k"
    section "## Missile Command" | grep -qF -- '- Required load mapper: `unbanked-4k`' \
        || fail "section ## Missile Command lacks required load mapper unbanked-4k"

    # The record must cite its public sources.
    grep -qF -- "canonical cartridge list" "$doc" \
        || fail "missing citation: canonical cartridge list"
    grep -qF -- "Stella Programmer's Guide" "$doc" \
        || fail "missing citation: Stella Programmer's Guide"

    # The mapper source must hold all nine explicit values and no size guess.
    for value in unbanked-4k unbanked-2k f8-8k f6-16k f4-32k f8sc-8k f6sc-16k f4sc-32k e0-8k; do
        grep -qF -- "\"$value\"" "$mapper" \
            || fail "mapper source lacks value: $value"
    done
    if grep -qF -- "auto" "$mapper"; then
        fail "mapper source contains auto"
    fi

    # The board-to-extent association the record relies on must hold in the
    # core: the exact table rows, not just the presence of both literals. A
    # swapped extent therefore fails closed.
    grep -qF -- '| Beamrider | `f8-8k` |' "$doc" \
        || fail "owner human-check row lacks Beamrider f8-8k"
    grep -qF -- '| Space Invaders | `unbanked-4k` |' "$doc" \
        || fail "owner human-check row lacks Space Invaders unbanked-4k"
    grep -qF -- '| Ms. Pac-Man | `f8-8k` |' "$doc" \
        || fail "owner human-check row lacks Ms. Pac-Man f8-8k"
    grep -qF -- '| Missile Command | `unbanked-4k` |' "$doc" \
        || fail "owner human-check row lacks Missile Command unbanked-4k"
    grep -qF -- '{TWX_CART_UNBANKED_2K, "unbanked-2k", 2048u' "$cartridge" \
        || fail "cartridge source lacks row: unbanked-2k 2048u"
    grep -qF -- '{TWX_CART_UNBANKED_4K, "unbanked-4k", 4096u' "$cartridge" \
        || fail "cartridge source lacks row: unbanked-4k 4096u"
    grep -qF -- 'F_ROW(TWX_CART_BANKED_F8_8K, "f8-8k", 8192u,' "$cartridge" \
        || fail "cartridge source lacks row: f8-8k 8192u"

    # The record's own per-title extent claims must match that association, so
    # an 8 KiB claim under a 4 KiB board fails closed. The checks are
    # section-scoped so a token in another section cannot satisfy them.
    section "## Beamrider" | grep -qF -- "8192-byte standard dump" \
        || fail "section ## Beamrider lacks extent claim: 8192-byte standard dump"
    section "## Space Invaders" | grep -qF -- "4096-byte standard dump" \
        || fail "section ## Space Invaders lacks extent claim: 4096-byte standard dump"
    section "## Ms. Pac-Man" | grep -qF -- "8192-byte standard dump" \
        || fail "section ## Ms. Pac-Man lacks extent claim: 8192-byte standard dump"
    section "## Missile Command" | grep -qF -- "4096-byte standard dump" \
        || fail "section ## Missile Command lacks extent claim: 4096-byte standard dump"

    # The record's wrong-mapper refusal quotes must match the adapter's emitted
    # message format, so the quoted text cannot drift from libretro.c.
    grep -qF -- 'expects %zu bytes; received %zu bytes' "$av_info" \
        || fail "av-info source lacks refusal message format"
    section "## Beamrider" | grep -qF -- "expects 4096 bytes; received 8192 bytes" \
        || fail "section ## Beamrider lacks refusal message"
    section "## Space Invaders" | grep -qF -- "expects 2048 bytes; received 4096 bytes" \
        || fail "section ## Space Invaders lacks refusal message"

    # The bounded adapter chunk constants the record will cite must hold.
    grep -qF -- "TWX_LIBRETRO_CHUNK 228u" "$video_h" \
        || fail "video header lacks TWX_LIBRETRO_CHUNK 228u"
    grep -qF -- "TWX_LIBRETRO_MAX_CHUNKS 353u" "$video_h" \
        || fail "video header lacks TWX_LIBRETRO_MAX_CHUNKS 353u"

    # The measured pacing table must carry the exact harness and av_info
    # literals, scoped to that section so a stray digit elsewhere cannot satisfy
    # the check. Each token is exact, so a rounded value fails closed.
    for pacing in 59.922743 48000 768 824 801.031314 228 353; do
        section "## Measured libretro pacing" | grep -qF -- "$pacing" \
            || fail "section ## Measured libretro pacing lacks pacing literal: $pacing"
    done

    # Each measured value is attributed to its real harness identifier, scoped
    # to the pacing section, so the attribution cannot drift to a name that does
    # not exist.
    for pacing_id in TWX_AUDIO_MIN_CALL TWX_AUDIO_MAX_CALL \
        TWX_AUDIO_NOMINAL_MEAN; do
        section "## Measured libretro pacing" | grep -qF -- "$pacing_id" \
            || fail "section ## Measured libretro pacing lacks source identifier: $pacing_id"
    done

    # The audio-frame harness must still hold the exact sample-count literals
    # and their identifier names, so the record's measured values and their
    # attribution cannot drift from the harness.
    for token in 801.031314 768u 824u TWX_AUDIO_MIN_CALL TWX_AUDIO_MAX_CALL \
        TWX_AUDIO_NOMINAL_MEAN; do
        grep -qF -- "$token" "$audio_frame" \
            || fail "audio-frame source lacks pacing literal or identifier: $token"
    done

    # The adapter av_info must declare the exact rational frame rate and sample
    # rate the record cites. The published decimal 59.922743 is documentation
    # derived from the rational, so the adapter source must carry the rational
    # fields rather than a rounded literal. Since 60-05 the rate is row-driven,
    # so the assertion names the presentation-row fields the adapter reads.
    grep -qF -- "row->frame_rate_num" "$av_info" \
        || fail "av-info source lacks the rational frame-rate declaration"
    grep -qF -- "row->frame_rate_den" "$av_info" \
        || fail "av-info source lacks the rational frame-rate declaration"
    grep -qF -- "48000.0" "$av_info" \
        || fail "av-info source lacks pacing literal: 48000.0"

    # The retired $0D candidate must not return as a live candidate.
    if grep -qF -- 'stays a labeled candidate' "$doc"; then
        fail "record reintroduces the retired AUDC candidate"
    fi

    # The Ms. Pac-Man AUDC classification tokens must be present, so the audio
    # classification cannot be dropped. The list mirrors the corrected
    # scripts/check.cmake required-field list: the retired four-mode labels are
    # replaced by the documented 16-control model and the retired audio stop.
    for token in \
        "AUDC" \
        "documented 16-control" \
        "audio-domain stop is retired" \
        "control=5" \
        "volume=0" \
        "zero volume mutes" \
        "TWX_DIAG_DOMAIN_AUDIO" \
        "src/tia.c"
    do
        grep -qF -- "$token" "$doc" \
            || fail "record lacks AUDC token: $token"
    done

    # The TIA source must still hold the documented 16-control generator and
    # must not reintroduce the retired four-mode audio-domain stop, so a doc
    # claim cannot outrun the core.
    for token in \
        "TIA_AUDC0" \
        "TIA_AUDV0" \
        "audio_gate" \
        "audio_phase_a"
    do
        grep -qF -- "$token" "$tia" \
            || fail "tia source lacks token: $token"
    done
    if grep -qF -- "AUDIO_MODE_SILENT" "$tia"; then
        fail "tia source reintroduced the retired four-mode generator"
    fi

    # The record is public: no private machine path and no planning locator.
    if grep -Eq '/Users/|/private/|/home/[^ /]+' "$doc"; then
        fail "private machine path in record"
    fi
    if grep -qF -- ".planning/" "$doc"; then
        fail "planning locator in record"
    fi

    # The record is public: no copied cartridge byte run. Six or more hex pairs
    # separated by whitespace or commas, in either case and with optional 0x
    # prefixes, are the shapes a copied excerpt takes. A single derived value
    # such as $F65A, $85 or control=5 does not match, so the rule rejects
    # content without rejecting a diagnostic token.
    if grep -Eqi '(0x)?[0-9a-f]{2}([[:space:],]+(0x)?[0-9a-f]{2}){5,}' "$doc"; then
        fail "cartridge byte run in record"
    fi

    printf 'LIBRETRO_TRIAGE_PASS: sections=8 evidence_classes=3 mappers=f8-8k,unbanked-4k\n'
}

if [ -z "$control" ]; then
    check_positive "$doc" "$mapper" "$cartridge" "$audio_frame" "$av_info" "$tia" "$video_h"
    exit 0
fi

[ -f "$doc" ] || fail "record missing: $doc"

# expect_fail <case> <reason-substring> <command...>
# Passes only when the command exits non-zero and prints
# "LIBRETRO_TRIAGE_FAIL: <reason-substring>".
expect_fail() {
    case_name=$1
    reason=$2
    shift 2
    if output=$("$@" 2>&1); then
        fail "control $case_name accepted a wrong fixture"
    fi
    case "$output" in
        *"LIBRETRO_TRIAGE_FAIL: $reason"*) ;;
        *)
            fail "control $case_name produced an unexpected diagnostic: $output"
            ;;
    esac
    upper=$(printf '%s' "$case_name" | tr 'a-z' 'A-Z')
    echo "LIBRETRO_TRIAGE_CONTROL_${upper}_PASS"
}

case "$control" in
    missing_field)
        grep -qxF -- "## Missile Command" "$doc" \
            || fail "control missing_field precondition: source lacks the heading"
        sed '/^## Missile Command$/d' "$doc" > "$work/missing_field.md" \
            || fail "control missing_field fixture mutation failed"
        # The mutation must remove the one heading and leave the others, or the
        # control would pass for a fixture that never exercised the check.
        grep -qxF -- "## Missile Command" "$work/missing_field.md" \
            && fail "control missing_field mutation left the heading in place"
        grep -qxF -- "## Space Invaders" "$work/missing_field.md" \
            || fail "control missing_field mutation removed the wrong heading"
        expect_fail missing_field "missing heading: ## Missile Command" \
            check_positive "$work/missing_field.md" "$mapper" "$cartridge" \
                "$audio_frame" "$av_info" "$tia" "$video_h"
        ;;
    private_path)
        grep -qF -- "/Users/example/private" "$doc" \
            && fail "control private_path precondition: source already has the marker"
        cp "$doc" "$work/private_path.md" \
            || fail "control private_path fixture copy failed"
        printf '\n/Users/example/private/rom.a26\n' >> "$work/private_path.md" \
            || fail "control private_path fixture mutation failed"
        grep -qF -- "/Users/example/private" "$work/private_path.md" \
            || fail "control private_path mutation did not append the path"
        expect_fail private_path "private machine path in record" \
            check_positive "$work/private_path.md" "$mapper" "$cartridge" \
                "$audio_frame" "$av_info" "$tia" "$video_h"
        ;;
    content_byte)
        grep -qF -- "A9 00 85 02" "$doc" \
            && fail "control content_byte precondition: source already has the byte run"
        cp "$doc" "$work/content_byte.md" \
            || fail "control content_byte fixture copy failed"
        printf '\nA9 00 85 02 8D 00 02\n' >> "$work/content_byte.md" \
            || fail "control content_byte fixture mutation failed"
        grep -qF -- "A9 00 85 02 8D 00 02" "$work/content_byte.md" \
            || fail "control content_byte mutation did not append the byte run"
        expect_fail content_byte "cartridge byte run in record" \
            check_positive "$work/content_byte.md" "$mapper" "$cartridge" \
                "$audio_frame" "$av_info" "$tia" "$video_h"
        # The same excerpt in lowercase is a second common shape; the broadened
        # rule must reject it too, or the gate only enforces one hexdump form.
        grep -qF -- "a9 00 85 02" "$doc" \
            && fail "control content_byte precondition: source already has a lowercase run"
        cp "$doc" "$work/content_byte_lower.md" \
            || fail "control content_byte lowercase fixture copy failed"
        printf '\na9 00 85 02 8d 00 02\n' >> "$work/content_byte_lower.md" \
            || fail "control content_byte lowercase mutation failed"
        grep -qF -- "a9 00 85 02 8d 00 02" "$work/content_byte_lower.md" \
            || fail "control content_byte lowercase mutation did not append the run"
        expect_fail content_byte "cartridge byte run in record" \
            check_positive "$work/content_byte_lower.md" "$mapper" "$cartridge" \
                "$audio_frame" "$av_info" "$tia" "$video_h"
        ;;
    wrong_mapper)
        section_in "$doc" "## Beamrider" | grep -qF -- "f8-8k" \
            || fail "control wrong_mapper precondition: Beamrider lacks the token"
        awk '
            $0 == "## Beamrider" { in_section = 1; print; next }
            in_section && /^## / { in_section = 0 }
            in_section { gsub(/f8-8k/, "unbanked-4k") }
            { print }
        ' "$doc" > "$work/wrong_mapper.md" \
            || fail "control wrong_mapper fixture mutation failed"
        # Only the Beamrider token is replaced; the other sections' tokens stay,
        # so the control cannot pass by disturbing the whole record.
        section_in "$work/wrong_mapper.md" "## Beamrider" | grep -qF -- "f8-8k" \
            && fail "control wrong_mapper mutation left the Beamrider token"
        section_in "$work/wrong_mapper.md" "## Ms. Pac-Man" | grep -qF -- "f8-8k" \
            || fail "control wrong_mapper mutation disturbed the Ms. Pac-Man token"
        expect_fail wrong_mapper "section ## Beamrider lacks classification f8-8k" \
            check_positive "$work/wrong_mapper.md" "$mapper" "$cartridge" \
                "$audio_frame" "$av_info" "$tia" "$video_h"
        ;;
    missing_evidence_class)
        grep -qF -- "derived" "$doc" \
            || fail "control missing_evidence_class precondition: source lacks the class"
        sed 's/derived//g' "$doc" > "$work/missing_evidence_class.md" \
            || fail "control missing_evidence_class fixture mutation failed"
        grep -qF -- "derived" "$work/missing_evidence_class.md" \
            && fail "control missing_evidence_class mutation left the class token"
        grep -qF -- "measured" "$work/missing_evidence_class.md" \
            || fail "control missing_evidence_class mutation removed another class"
        grep -qF -- "owner-observed" "$work/missing_evidence_class.md" \
            || fail "control missing_evidence_class mutation removed another class"
        expect_fail missing_evidence_class "missing evidence class: derived" \
            check_positive "$work/missing_evidence_class.md" "$mapper" \
                "$cartridge" "$audio_frame" "$av_info" "$tia" "$video_h"
        ;;
    missing_citation)
        grep -qF -- "canonical cartridge list" "$doc" \
            || fail "control missing_citation precondition: source lacks the citation"
        sed 's/canonical cartridge list//g' "$doc" \
            > "$work/missing_citation.md" \
            || fail "control missing_citation fixture mutation failed"
        grep -qF -- "canonical cartridge list" "$work/missing_citation.md" \
            && fail "control missing_citation mutation left the citation"
        grep -qF -- "Stella Programmer's Guide" "$work/missing_citation.md" \
            || fail "control missing_citation mutation removed another citation"
        expect_fail missing_citation "missing citation: canonical cartridge list" \
            check_positive "$work/missing_citation.md" "$mapper" "$cartridge" \
                "$audio_frame" "$av_info" "$tia" "$video_h"
        ;;
    record_extent)
        section_in "$doc" "## Space Invaders" | grep -qF -- "4096-byte standard dump" \
            || fail "control record_extent precondition: Space Invaders lacks the 4096 extent"
        section_in "$doc" "## Missile Command" | grep -qF -- "4096-byte standard dump" \
            || fail "control record_extent precondition: Missile Command lacks the 4096 extent"
        awk '
            /^## / { in_scope = ($0 == "## Space Invaders" || $0 == "## Missile Command") }
            in_scope { gsub(/4096-byte standard dump/, "8192-byte standard dump") }
            { print }
        ' "$doc" > "$work/record_extent.md" \
            || fail "control record_extent fixture mutation failed"
        # Both mutated extents must be gone, and the untouched Beamrider extent
        # must remain, so the control cannot pass for a fixture that never
        # exercised the record-extent check.
        section_in "$work/record_extent.md" "## Space Invaders" \
            | grep -qF -- "4096-byte standard dump" \
            && fail "control record_extent mutation left the Space Invaders extent"
        section_in "$work/record_extent.md" "## Missile Command" \
            | grep -qF -- "4096-byte standard dump" \
            && fail "control record_extent mutation left the Missile Command extent"
        section_in "$work/record_extent.md" "## Beamrider" \
            | grep -qF -- "8192-byte standard dump" \
            || fail "control record_extent mutation disturbed the Beamrider extent"
        expect_fail record_extent \
            "section ## Space Invaders lacks extent claim: 4096-byte standard dump" \
            check_positive "$work/record_extent.md" "$mapper" "$cartridge" \
                "$audio_frame" "$av_info" "$tia" "$video_h"
        ;;
    stale_pacing)
        section_in "$doc" "## Measured libretro pacing" | grep -qF -- "801.031314" \
            || fail "control stale_pacing precondition: source lacks the nominal mean"
        sed 's/801\.031314/801.0/g' "$doc" > "$work/stale_pacing.md" \
            || fail "control stale_pacing fixture mutation failed"
        # The rounded value must be gone and the other pacing literals must
        # remain, so the control cannot pass for a fixture that never exercised
        # the exact-literal check.
        section_in "$work/stale_pacing.md" "## Measured libretro pacing" \
            | grep -qF -- "801.031314" \
            && fail "control stale_pacing mutation left the nominal mean"
        section_in "$work/stale_pacing.md" "## Measured libretro pacing" \
            | grep -qF -- "801.0" \
            || fail "control stale_pacing mutation did not write the rounded value"
        section_in "$work/stale_pacing.md" "## Measured libretro pacing" \
            | grep -qF -- "768" \
            || fail "control stale_pacing mutation disturbed another pacing literal"
        expect_fail stale_pacing \
            "section ## Measured libretro pacing lacks pacing literal: 801.031314" \
            check_positive "$work/stale_pacing.md" "$mapper" "$cartridge" \
                "$audio_frame" "$av_info" "$tia" "$video_h"
        ;;
    *)
        fail "unknown control case: $control"
        ;;
esac
