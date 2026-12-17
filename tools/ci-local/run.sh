#!/bin/bash
# Local mirror of the GitHub workflows. Needs Docker. Windows targets need Visual Studio 2022.
#   tools/ci-local/run.sh                 all targets
#   tools/ci-local/run.sh format unit     chosen targets
# Not covered: macOS and iOS (need a Mac). Windows x86 uses the default 32-bit
# toolset, CI uses v141_xp.
set -u
cd "$(dirname "$0")/../.." || exit 1
repo=$(pwd -W 2>/dev/null || pwd)
logs=out/ci-local
mkdir -p "$logs"
export MSYS_NO_PATHCONV=1

image() { # name dockerfile platform [build-arg]
    docker build --progress=plain --platform "$3" ${4:+--build-arg "$4"} -t "$1" -f "tools/ci-local/$2" tools/ci-local
}
in_container() { # image platform command
    docker run --rm --platform "$2" --security-opt seccomp=unconfined \
        -v "$repo:/src:ro" "$1" bash /src/tools/ci-local/in-container.sh "$3"
}
linux_build() { # preset
    echo "cmake --preset $1 && cmake --build --preset $1 -j\$(nproc)"
}

# Skips git_version.h: a local, ignored build output that CI does not have.
# This image has no git, so it cannot use in-container.sh.
format() {
    docker run --rm -v "$repo:/src:ro" -w /src silkeh/clang:18 bash -c \
        'find src -type f \( -name "*.cc" -o -name "*.h" \) ! -name git_version.h -exec clang-format --dry-run --Werror {} +'
}
unit() { image f2ce-linux Dockerfile.linux linux/amd64 && in_container f2ce-linux linux/amd64 'bash tools/ci-local/unit-tests.sh'; }
cppcheck() {
    # Same as CI: reports findings, never fails on them.
    image f2ce-linux Dockerfile.linux linux/amd64 && in_container f2ce-linux linux/amd64 \
        'apt-get update -qq && apt-get install -y -qq cppcheck >/dev/null && cppcheck --std=c++17 --quiet src/'
}
linux-x64() {
    image f2ce-linux Dockerfile.linux linux/amd64 && in_container f2ce-linux linux/amd64 \
        "$(linux_build linux-x64-release) && out/build/linux-x64-release/ce-dat-tool create files/ce.dat /tmp/ce.dat"
}
linux-x86() { image f2ce-linux-x86 Dockerfile.linux linux/amd64 ARCH=x86 && in_container f2ce-linux-x86 linux/amd64 "$(linux_build linux-x86-release)"; }
linux-arm64() { image f2ce-linux-arm64 Dockerfile.linux linux/arm64 && in_container f2ce-linux-arm64 linux/arm64 "$(linux_build linux-arm64-release)"; }
linux-armhf() { image f2ce-linux-armhf Dockerfile.linux linux/arm/v7 && in_container f2ce-linux-armhf linux/arm/v7 "$(linux_build linux-armhf-release)"; }
wasm() {
    in_container emscripten/emsdk:4.0.4 linux/amd64 \
        'emcmake cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain/Emscripten.cmake -DCMAKE_BUILD_TYPE=Release && cmake --build build -j$(nproc)'
}
android() {
    image f2ce-android Dockerfile.android linux/amd64 && docker run --rm \
        -v "$repo:/src:ro" -v f2ce-cache-android:/root f2ce-android bash /src/tools/ci-local/in-container.sh \
        'cd os/android && sed -i "s/\r$//" gradlew && bash gradlew assembleDebug -PnativeBuildType=RelWithDebInfo --no-daemon'
}
windows-x64() { cmake --preset windows-x64 && cmake --build --preset windows-x64-release --parallel; }
# The CI preset, with the installed toolset in place of v141_xp.
windows-x86() {
    cmake --preset windows-x86 -B out/build/windows-x86-local -DCMAKE_GENERATOR_TOOLSET=v143 \
        && cmake --build out/build/windows-x86-local --config RelWithDebInfo --parallel
}

targets=("$@")
[ $# -eq 0 ] && targets=(format unit linux-x64 linux-x86 linux-arm64 linux-armhf wasm android windows-x64 windows-x86)
failed=0
for t in "${targets[@]}"; do
    if "$t" >"$logs/$t.log" 2>&1; then
        echo "PASS $t"
    else
        echo "FAIL $t ($logs/$t.log)"; failed=1
    fi
done
exit $failed
