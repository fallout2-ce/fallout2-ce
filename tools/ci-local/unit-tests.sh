#!/bin/bash
# Builds and runs every test in tests/. Linux, clang. No game data needed.
# The .cc file headers show macOS commands; this is the Linux equivalent.
out=$(mktemp -d)
fail=0
for f in tests/*_test.cc; do
    n=$(basename "$f" .cc)
    extra=$(sed -n '1,8{s/^\/\/ *//p}' "$f" | grep -oE '(src|third_party)/[a-z0-9_/]+\.cc' | tr '\n' ' ')
    if clang++ -std=c++17 -ffunction-sections -fdata-sections -Isrc -I/usr/include/SDL2 -Ithird_party/lodepng \
        "$f" $extra -Wl,--gc-sections -o "$out/$n" >"$out/$n.log" 2>&1 && "$out/$n" >>"$out/$n.log" 2>&1; then
        echo "PASS $n"
    else
        echo "FAIL $n"; grep -m8 -E "error|undefined|Assert" "$out/$n.log"; fail=1
    fi
done
# setarch -R: clang 14 sanitizers segfault at random with high-entropy ASLR.
for f in tests/*_test.py; do
    if CXX=clang++ setarch "$(uname -m)" -R python3 "$f" >"$out/py.log" 2>&1; then
        echo "PASS $f"
    else
        echo "FAIL $f"; tail -15 "$out/py.log"; fail=1
    fi
done
exit $fail
