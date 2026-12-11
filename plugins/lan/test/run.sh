#!/usr/bin/env bash
# 1) Comprueba que el envoltorio LanPlugin compila contra firmas de Capacitor 8 (stubs, sin SDK).
# 2) Compila el núcleo Java puro y ejecuta la prueba en 127.0.0.1 (TCP + baliza UDP).
set -uo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
src="$here/../android/src/main/java/com/inesselene/arenavector/lan"
out="$(mktemp -d)"; out2="$(mktemp -d)"
trap 'rm -rf "$out" "$out2"' EXIT
filter() { grep -v "^Picked up" || true; }
javac -encoding UTF-8 -d "$out2" $(find "$here/stubs" -name '*.java') $(find "$here/../android/src" -name '*.java') 2>&1 | filter
if [ -z "$(ls -A "$out2")" ]; then echo "FAIL LanPlugin no compila contra los stubs"; exit 1; fi
echo "OK   LanPlugin (envoltorio Capacitor) compila contra las firmas de la API (stubs)"
javac -encoding UTF-8 -d "$out" $(find "$src/core" -name '*.java') "$here/LanCoreTest.java" 2>&1 | filter
java -Dfile.encoding=UTF-8 -Dstdout.encoding=UTF-8 -cp "$out" LanCoreTest 2>&1 | filter
exit "${PIPESTATUS[0]}"
