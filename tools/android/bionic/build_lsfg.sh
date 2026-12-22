#!/usr/bin/env bash
# Lossless Scaling frame generation (lsfg-vk v1.0.0, MIT) cross-compiled for Android Bionic
# (aarch64-linux-android) with the repo's KGSL/Turnip sync-fd patches.
#
# Output: out/bionic/lsfg/{liblsfg-vk.so,VkLayer_LS_frame_generation.json,LICENSE.md}
# Lossless Scaling's shaders come from the player's own Lossless.dll at run time, never the APK.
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
build=$PWD/out/bionic/lsfg-build
out=$PWD/out/bionic/lsfg

if [[ ! -d $src/.git ]]; then
    mkdir -p "$(dirname "$src")"
    git clone -q -c advice.detachedHead=false --depth 1 --branch "$LSFG_TAG" --recurse-submodules \
        --shallow-submodules https://github.com/PancakeTAS/lsfg-vk.git "$src"
fi
[[ $(git -C "$src" rev-parse --short=7 HEAD) == "$LSFG_COMMIT" ]] ||
    die "$src is not at $LSFG_TAG ($LSFG_COMMIT)"

# Always start from pinned upstream source + repo patches.
git -C "$src" checkout -q -- . && git -C "$src" clean -qfd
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
# Keep implicit layer path relative so the Vulkan loader loads beside the JSON manifest.
sed 's|"library_path": "liblsfg-vk.so"|"library_path": "./liblsfg-vk.so"|' \
    "$src/VkLayer_LS_frame_generation.json" > "$out/VkLayer_LS_frame_generation.json"
grep -q '"./liblsfg-vk.so"' "$out/VkLayer_LS_frame_generation.json" ||
    die 'unexpected layer manifest format'
cp "$src/LICENSE.md" "$out/LICENSE.md"
cp "${patches[@]}" "$out/"

[[ -s $out/liblsfg-vk.so ]] || die "missing $out/liblsfg-vk.so"
[[ -s $out/VkLayer_LS_frame_generation.json ]] || die "missing $out/VkLayer_LS_frame_generation.json"
echo "Bionic lsfg-vk $LSFG_TAG ($LSFG_COMMIT) ready: $out"
