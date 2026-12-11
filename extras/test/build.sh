#!/bin/sh
# Build the HAP frame decryption regression test.
#
# The two implementations under test are extracted from the real source
# file so the test always exercises the code that ships:
#
#   decrypt_old / client_process_old : src/arduino_homekit_server.cpp @ HEAD
#   decrypt_new / client_process_new : src/arduino_homekit_server.cpp (working tree)
#
# Each implementation runs in its own process because the old one may
# crash (NULL dereference after a size_t underflow).
#
# Usage: ./build.sh && ./decrypt_test
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../.." && pwd)
SRC="$REPO/src/arduino_homekit_server.cpp"

extract() {
	# $1 = source file, $2 = decrypt destination, $3 = client_process destination,
	# $4 = new decrypt name, $5 = new client_process name
	sed -n '/^int client_decrypt_/,/^}/p' "$1" \
		| sed "s/client_decrypt_/$4/g" > "$2"
	sed -n '/^void homekit_client_process(client_context_t \*context) {/,/^}/p' "$1" \
		| sed "s/homekit_client_process/$5/g; s/client_decrypt_/$4/g" > "$3"
}

extract "$SRC" "$HERE/decrypt_new.inc" "$HERE/client_process_new.inc" \
	decrypt_new client_process_new
git -C "$REPO" show HEAD:src/arduino_homekit_server.cpp > "$HERE/head_server.cpp"
extract "$HERE/head_server.cpp" "$HERE/decrypt_old.inc" "$HERE/client_process_old.inc" \
	decrypt_old client_process_old
rm -f "$HERE/head_server.cpp"

CXX=${CXX:-c++}
"$CXX" -O1 -Wall -o "$HERE/decrypt_test" "$HERE/decrypt_test.cpp"
echo "built: decrypt_test"
