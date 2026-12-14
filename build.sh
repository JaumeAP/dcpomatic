#!/bin/bash
# Builds, next to this script (macOS, deployment target 11.0, ad hoc signed), each tool that is missing or older than
# its source, and prints the path of build/bcast_to_loopback.dylib:
# - build/bcast_to_loopback.dylib;
# - build/ffcmp, linked to the FFmpeg of PREFIX (default: the osx-environment prefix of this Mac) against the SDK
#   of SDK (default: the 11.0 SDK of this Mac); the tests run it
#   from PATH.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
prefix=${PREFIX:-/Users/Claude/osx-environment/arm64/11.0}
sdk=${SDK:-/Users/Claude/SDK/MacOSX11.0.sdk}
mkdir -p "$here/build"

out=$here/build/bcast_to_loopback.dylib
if [ ! -f "$out" ] || [ "$here/bcast_to_loopback.c" -nt "$out" ]; then
	/usr/bin/clang -dynamiclib -O2 -Wall -mmacosx-version-min=11.0 -o "$out" "$here/bcast_to_loopback.c"
	codesign -f -s - "$out" 2>/dev/null
fi

ffcmp=$here/build/ffcmp
if [ ! -f "$ffcmp" ] || [ "$here/ffcmp.cc" -nt "$ffcmp" ]; then
	/usr/bin/clang++ -std=c++17 -O2 -Wall -Wextra -mmacosx-version-min=11.0 -isysroot "$sdk" -I"$prefix/include" -o "$ffcmp" \
		"$here/ffcmp.cc" -L"$prefix/lib" -lavformat -lavcodec -lavutil >&2
	codesign -f -s - "$ffcmp" 2>/dev/null
fi

echo "$out"
