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
run() { local n=$1; shift; perl -e 'alarm 60; exec @ARGV' "$@" > "$T/$n.out" 2>&1 & names+=("$n"); ids+=($!); }
for n in voice plane quiet route wheel decoder bluetooth names dns full fourth choice home boot live car cluster night; do run $n "$T/$n"; done
run voice-lent "$T/voice" lent
run voice-media "$T/voice" media
run voice-notice "$T/voice" notice
run voice-nav "$T/voice" nav
run voice-cleanup "$T/voice" cleanup
run voice-parallel-mix "$T/voice" parallel-mix
for way in programs service yes no silent lost send-timeout; do run receiver-$way "$T/receiver" $way; done
run phone "$P" tests/phone.py "$T/host" "$T"
run preview "$P" preview.py --test
run qml51 "$P" tests/qml51.py
run paint "$P" tests/paint.py
bad=0
finish() {
for i in "${!ids[@]}"; do if wait "${ids[$i]}"; then echo "ok   ${names[$i]}"; else echo "BAD  ${names[$i]}: $T/${names[$i]}.out"; bad=1; fi; done
names=(); ids=()
}
finish
# Over IPv4, as through the hotspot. One after the other: on this computer they would share the ports.
run receiver-air "$T/receiver" air
finish
# Migrating the old layout and changing live zoom use a separate set of saved settings.
mkdir -p "$T/zoom"; cp -R "$T/data" "$T/zoom/"; rm -f "$T/zoom/data/stop"
run phone-zoom env CLUSTER_ZOOM=1 "$P" tests/phone.py "$T/host" "$T/zoom"
finish
for scenario in four timeout geometry silent early; do
    mkdir -p "$T/$scenario"; cp -R "$T/data" "$T/$scenario/"; rm -f "$T/$scenario/data/stop"
    run phone-$scenario env FOUR=1 LIVE_TILE=$scenario "$P" tests/phone.py "$T/host" "$T/$scenario"
    finish
done
exit $bad
