#!/usr/bin/env bash
set -Eeuo pipefail
trap 'printf "Bionic lsfg-vk build failed at line %s: %s\n" "$LINENO" "$BASH_COMMAND" >&2' ERR
cd -- "$(dirname -- "$0")/../../.."

die() { echo "build_lsfg (bionic): $*" >&2; exit 1; }

ndk=${GOW3_NDK:-${ANDROID_NDK_HOME:-}}
: "${ndk:?Set GOW3_NDK or ANDROID_NDK_HOME}"
api=${GOW3_BIONIC_API:-30}
llvm=$ndk/toolchains/llvm/prebuilt/linux-x86_64
toolchain=$ndk/build/cmake/android.toolchain.cmake
[[ -f $toolchain ]] || die "missing NDK CMake toolchain: $toolchain"

for tool in git cmake ninja; do
    command -v "$tool" >/dev/null || die "$tool is required"
done
strip_bin=$llvm/bin/llvm-strip
[[ -x $strip_bin ]] || strip_bin=$(command -v llvm-strip || true)
[[ -n $strip_bin ]] || die "llvm-strip is required"

shopt -s nullglob
patches=(tools/android/lsfg-patches/*.patch)
[[ ${#patches[@]} -gt 0 ]] || die 'no LSFG patches under tools/android/lsfg-patches'

LSFG_TAG=v1.0.0
LSFG_COMMIT=7113d7d
src=$PWD/.local-deps/android/src/lsfg-vk-bionic-$LSFG_TAG
dxbc_vendor=$PWD/.local-deps/android/src/lsfg-vk-android-legacy
build=$PWD/out/bionic/lsfg-build
out=$PWD/out/bionic/lsfg

if [[ ! -d $src/.git ]]; then
    mkdir -p "$(dirname "$src")"
    git clone -q -c advice.detachedHead=false --depth 1 --branch "$LSFG_TAG" \
        https://github.com/PancakeTAS/lsfg-vk.git "$src"
fi
[[ $(git -C "$src" rev-parse --short=7 HEAD) == "$LSFG_COMMIT" ]] ||
    die "$src is not at $LSFG_TAG ($LSFG_COMMIT)"

# Initialize surviving submodules, skip deleted PancakeTAS/dxbc.
for sm in $(git -C "$src" config --file .gitmodules --get-regexp path | awk '{print $2}'); do
    [[ $sm == thirdparty/dxbc ]] && continue
    git -C "$src" submodule update --init --depth 1 -- "$sm"
done

# Supply vendored thirdparty/dxbc from AlkaidLab/lsfg-vk-android-legacy.
if [[ ! -f $src/thirdparty/dxbc/CMakeLists.txt ]]; then
    rm -rf "$dxbc_vendor"
    git clone -q --depth 1 https://github.com/AlkaidLab/lsfg-vk-android-legacy.git "$dxbc_vendor"
    rm -rf "$src/thirdparty/dxbc"
    cp -a "$dxbc_vendor/thirdparty/dxbc" "$src/thirdparty/dxbc"
fi
[[ -f $src/thirdparty/dxbc/CMakeLists.txt ]] || die "missing vendored thirdparty/dxbc"

# Always start from pinned upstream source + repo patches (preserve thirdparty/).
git -C "$src" checkout -q -- .
for patch in "${patches[@]}"; do
    git -C "$src" apply --check --whitespace=nowarn "$PWD/$patch" ||
        die "patch does not apply: $patch"
    git -C "$src" apply --whitespace=nowarn "$PWD/$patch"
done

rm -rf "$build" "$out"
cmake -S "$src" -B "$build" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$toolchain" \
    -DANDROID_ABI=arm64-v8a \
    -DANDROID_PLATFORM="android-$api" \
    -DANDROID_STL=c++_shared \
    -DCMAKE_BUILD_TYPE=Release > "$build.log" 2>&1 || { tail -40 "$build.log" >&2; exit 1; }
ninja -C "$build" lsfg-vk >> "$build.log" 2>&1 || { grep -v '^\[' "$build.log" | tail -40 >&2; exit 1; }

mkdir -p "$out"
"$strip_bin" --strip-debug -o "$out/liblsfg-vk.so" "$build/liblsfg-vk.so"
sed 's|"library_path": "liblsfg-vk.so"|"library_path": "./liblsfg-vk.so"|' \
    "$src/VkLayer_LS_frame_generation.json" > "$out/VkLayer_LS_frame_generation.json"
grep -q '"./liblsfg-vk.so"' "$out/VkLayer_LS_frame_generation.json" ||
    die 'unexpected layer manifest format'
cp "$src/LICENSE.md" "$out/LICENSE.md"
cp "${patches[@]}" "$out/"

[[ -s $out/liblsfg-vk.so ]] || die "missing $out/liblsfg-vk.so"
[[ -s $out/VkLayer_LS_frame_generation.json ]] || die "missing $out/VkLayer_LS_frame_generation.json"
echo "Bionic lsfg-vk $LSFG_TAG ($LSFG_COMMIT) ready: $out"
