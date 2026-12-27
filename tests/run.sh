#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
# Checks that need no Surface: tests/run.sh [--upstream]
# --upstream also downloads the base driver and proves that
# driver/src is exactly that source plus patches/.
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
BASE_URL=https://github.com/paicheck/surfacepro7-camera-ir
BASE=92bfe68f0cfcda016318aab9260d74ad27952d7e
PORT=driver/src/intel-ipu4/drivers/media/pci/intel/ipu4/ipu4p-css/lib2600/port/src
scripts=(prepare.sh sp7cam boot/sp7-camera-load boot/sp7-camera-access boot/verify-microsoft tests/run.sh)
out=$(mktemp -d)
trap 'rm -rf "${out:?}"' EXIT

echo "== scripts"
for f in "${scripts[@]}"; do bash -n "$f"; done
if command -v shellcheck >/dev/null; then shellcheck -S warning "${scripts[@]}"
else echo "shellcheck not installed, skipped"; fi

echo "== hostile queue indices (AddressSanitizer)"
for x in recv send; do grep -v '^#include' "$PORT/${x}_port.c" > "$out/$x.inc"; done
gcc -g -O1 -w -fsanitize=address,undefined -fno-sanitize=signed-integer-overflow \
	-I"$out" -o "$out/fuzz" tests/queue-fuzz.c
ASAN_OPTIONS=detect_leaks=0 "$out/fuzz"

echo "== Microsoft root certificates"
awk -v o="$out" '/BEGIN CERT/{f=1; n++} f{print > (o "/c" n ".pem")} /END CERT/{f=0}' \
	certs/microsoft-roots.pem
fp=$(for c in "$out"/c*.pem; do
	openssl x509 -in "$c" -noout -fingerprint -sha256 | sed 's/.*=//; s/://g'
done | sort | tr '\n' ' ')
[ "$fp" = "847DF6A78497943F27FC72EB93F9A637320A02B561D0A91B09E87A7807ED7C61 DF545BF919A2439C36983B54CDFC903DFA4F37D3996D8D84B4C31EEC6F3C163E " ] ||
	{ echo "unexpected certificates: $fp" >&2; exit 1; }
echo "ok"

echo "== nothing that must not be published"
if git rev-parse --git-dir >/dev/null 2>&1; then
	if git ls-files | grep -E '\.(bin|msi|ko|der|key)$'; then exit 1; fi
fi
echo "ok"

if [ "${1:-}" = --upstream ]; then
	echo "== driver/src is the upstream source plus patches/"
	git clone -q "$BASE_URL" "$out/base"
	git -C "$out/base" -c advice.detachedHead=false checkout -q "$BASE"
	for p in patches/*.patch; do
		patch -s -p1 --no-backup-if-mismatch -d "$out/base" < "$p"
	done
	diff -r "$out/base/src" driver/src
	echo "ok"
fi
echo "All checks passed."
