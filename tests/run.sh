#!/bin/bash
# Builds everything for this computer and runs all tests, the independent ones at the same time.
# usage: tests/run.sh [work folder]     PYTHON: another Python, with PySide6 and cryptography
set -e
cd "$(dirname "$0")/.."
T="${1:-out/test}"; mkdir -p "$T/data"; T="$(cd "$T" && pwd)"
P="${PYTHON:-python3}"
# A throwaway key plays the car's chip.
if [ ! -f "$T/data/cert.p7b" ]; then
    openssl genrsa -out "$T/data/key.pem" 1024 2>/dev/null
    openssl req -new -x509 -key "$T/data/key.pem" -subj /CN=test -days 3650 -out "$T/data/cert.pem"
    openssl crl2pkcs7 -nocrl -certfile "$T/data/cert.pem" -outform DER -out "$T/data/cert.p7b"
fi
bash tests/build-host.sh "$T"
rm -f "$T/data/stop"
names=(); ids=()
run() {
    local n=$1 limit=60
    shift
    # The end-to-end audio route test takes about 57 seconds even when run alone.
    # Allow for scheduler delays during parallel regression, retaining a deadline.
    if [ "$n" = voice-nav ]; then limit=120; fi
    perl -e 'alarm shift @ARGV; exec @ARGV' "$limit" "$@" > "$T/$n.out" 2>&1 & names+=("$n"); ids+=($!)
}
for n in voice plane quiet route wheel media-keys decoder bluetooth names dns full fourth choice home boot live car carlife cluster night title under; do run $n "$T/$n"; done
run thumb "$P" tests/thumb.py "$T/thumb" "$T"
run voice-lent "$T/voice" lent
run voice-media "$T/voice" media
run voice-notice "$T/voice" notice
run voice-nav "$T/voice" nav
run voice-nav-tail "$T/voice" nav-tail
run voice-media-directions "$T/voice" media-directions
run voice-cleanup "$T/voice" cleanup
run voice-parallel-mix "$T/voice" parallel-mix
run voice-handoff "$T/voice" handoff
run voice-format "$T/voice" format
run voice-microphone "$T/voice" microphone
run voice-audio-loans "$T/voice" audio-loans
run voice-audio-stop "$T/voice" audio-stop
run decoder-map-frame "$T/decoder" map-frame
run session-layout-failure "$T/host" --layout-failure
run session-video-recovery "$T/host" --video-recovery
run session-review-streams "$T/host" --review-streams
run session-map-watchdog "$T/host" --map-watchdog
run session-review-replies "$T/host" --review-replies
mkdir -p "$T/review-settings"
run session-review-resolution "$T/host" --review-resolution "$T/review-settings"
for way in programs service send-timeout identity startup-stop startup-stop-drain; do run receiver-$way "$T/receiver" $way; done
run preview "$P" preview.py --test
run qml51 "$P" tests/qml51.py
run paint "$P" tests/paint.py
run icons "$P" tests/icons.py
run identity "$P" tests/identity.py
run release-metadata "$P" tools/release.py check
run release-bundle "$P" tests/release_bundle.py
bad=0
finish() {
for i in "${!ids[@]}"; do if wait "${ids[$i]}"; then echo "ok   ${names[$i]}"; else echo "BAD  ${names[$i]}: $T/${names[$i]}.out"; bad=1; fi; done
names=(); ids=()
}
finish
# The receiver scenarios and simulated phones use the same listening and source port ranges.
# Run them sequentially so a parallel test cannot consume another test's ports or timing budget.
for way in yes no silent lost air shutdown; do
    run receiver-$way "$T/receiver" $way
    finish
done
run phone "$P" tests/phone.py "$T/host" "$T"
finish
# Migrating the old layout and changing live zoom use a separate set of saved settings.
mkdir -p "$T/zoom"; cp -R "$T/data" "$T/zoom/"; rm -f "$T/zoom/data/stop"
run phone-zoom env CLUSTER_ZOOM=1 "$P" tests/phone.py "$T/host" "$T/zoom"
finish
mkdir -p "$T/recovery"; cp -R "$T/data" "$T/recovery/"; rm -f "$T/recovery/data/stop"
run phone-recovery env RECOVER_EVENTS=1 "$P" tests/phone.py "$T/host" "$T/recovery"
finish
for scenario in four timeout geometry silent early render no-frame; do
    mkdir -p "$T/$scenario"; cp -R "$T/data" "$T/$scenario/"; rm -f "$T/$scenario/data/stop"
    run phone-$scenario env FOUR=1 LIVE_TILE=$scenario "$P" tests/phone.py "$T/host" "$T/$scenario"
    finish
done
exit $bad
