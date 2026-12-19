#!/system/bin/sh
# Experimental Android/Bionic runtime. No Debian, X server or Linux loader.
set -eu
files=${FXD_FILES:?FXD_FILES must identify the app private files directory}
base="$files/gow3port"
runtime="$base/arm64"
python="$runtime/python/bin/python3.13"
export HOME="$files/home/gow3port" TMPDIR="$base/tmp" XDG_RUNTIME_DIR="$base/tmp"
export PATH=/system/bin
export LD_LIBRARY_PATH="$runtime/lib:$runtime/python/lib"
export PYTHONHOME="$runtime/python" PYTHONPATH="$base/scripts" PYTHONUTF8=1
export FEX_APP_CONFIG_LOCATION="$HOME/.fex-emu/" FEX_APP_DATA_LOCATION="$HOME/.fex-emu/" FEX_APP_CACHE_LOCATION="$HOME/.cache/fex-emu/"
export GOW3_BIONIC_RUNNER="$base/run-bionic.sh"
export GOW3_CONFIG="$base/gow3.ini"
mkdir -p "$TMPDIR" "$HOME/.fex-emu" "$HOME/.cache/fex-emu" "$base/user" "$base/logs"
[ -f "$GOW3_CONFIG" ] || cp "$base/gow3.default.ini" "$GOW3_CONFIG"
setting() { sed -n "s/^$1=//p" "$GOW3_CONFIG" | tail -n 1; }
chip=$("$runtime/bin/kgsl-chip-id" 2>/dev/null || true)
turnip=${GOW3_BIONIC_DRIVER:-auto}
case "$turnip" in
 auto) case "$chip" in 0x44??????) turnip=gen8 ;; 0x07??????|0x43020[01]00|0x43030b00|0x43050a01|0x43050b00|0x43051401) turnip=adreno7xx ;; *) turnip=system ;; esac ;;
 gen8|adreno7xx|system|custom) ;;
 *) echo "Invalid Bionic driver selection: $turnip" >&2; exit 2 ;;
esac
unset VK_DRIVER_FILES VK_ICD_FILENAMES VK_LAYER_PATH GOW3_LSFG LSFG_CONFIG GOW3_LSFG_STATE_FILE GOW3_LSFG_LIB
if [ "$turnip" = gen8 ] || [ "$turnip" = adreno7xx ]; then
 export GOW3_VULKAN_DRIVER="$runtime/drivers/$turnip/libvulkan_freedreno.so"
 [ -f "$GOW3_VULKAN_DRIVER" ] || { echo "Bundled $turnip driver is missing" >&2; exit 2; }
elif [ "$turnip" = custom ]; then
 custom=${GOW3_CUSTOM_VULKAN_DRIVER:-}
 case "$custom" in "$files"/gpu-drivers/*/*.so) ;; *) echo 'Invalid custom driver path' >&2; exit 2 ;; esac
 [ -f "$custom" ] || { echo 'Selected custom driver is missing; select a driver on Home' >&2; exit 2; }
 export GOW3_VULKAN_DRIVER="$custom"
 # Companion libraries supplied in the package resolve beside the selected driver.
 export LD_LIBRARY_PATH="$LD_LIBRARY_PATH:${custom%/*}"
else unset GOW3_VULKAN_DRIVER; fi
echo "Bionic Vulkan selection: $turnip${GOW3_VULKAN_DRIVER:+ ($GOW3_VULKAN_DRIVER)}"
# Keep cache recovery separate from game data, saves and readback selection.
# Only run before the game, never on the launcher's Vulkan capability probe.
if [ "${1:-game}" = game ] && [ "$turnip" = custom ]; then
    driver_dir=${custom%/*}
    driver_key=${driver_dir##*/}
    case "$driver_key" in
        ''|*[!0-9a-fA-F]*) driver_key= ;;
    esac
    if [ "${#driver_key}" = 64 ]; then
        previous="$files/diagnostics/logs/previous-game.log"
        gpu_root="$files/gpu-recovery/$driver_key"
        level=0
        if [ -f "$gpu_root/isolated" ]; then level=1; fi
        if [ -f "$gpu_root/cold" ]; then level=2; fi
        if [ -r "$previous" ] &&
           grep -Fq "Host fault (signal 11) in $custom+" "$previous" &&
           grep -Fq "Exit 139" "$previous" &&
           ! grep -Fq 'GOW2018 buffers:' "$previous"; then
            mkdir -p "$gpu_root"
            if grep -Fq "GOW2018 GPU recovery: level=1 driver=$driver_key" "$previous"; then
                : > "$gpu_root/cold"
                level=2
            elif [ "$level" = 0 ]; then
                : > "$gpu_root/isolated"
                level=1
            fi
        fi
        case "$(setting gow2018_cold_boot)" in
            1) level=2 ;;
            0) if [ "$level" = 2 ]; then level=1; fi ;;
        esac
        if [ "$level" != 0 ]; then
            export GOW3_GPU_USER_DIR="$gpu_root/runtime" MESA_SHADER_CACHE_DIR="$gpu_root/mesa"
            mkdir -p "$GOW3_GPU_USER_DIR" "$MESA_SHADER_CACHE_DIR"
        fi
        if [ "$level" = 2 ]; then
            export GOW3_DRIVER_CACHE=0 GOW3_PIPELINE_CACHE=0 MESA_SHADER_CACHE_DISABLE=true
            export GOW3_GPU_COMPILER_WORKERS=1
        fi
        echo "GOW2018 GPU recovery: level=$level driver=$driver_key pipeline=${GOW3_PIPELINE_CACHE:-1} driverCache=${GOW3_DRIVER_CACHE:-1} workers=${GOW3_GPU_COMPILER_WORKERS:-2}"
    fi
fi
export GOW3_ANDROID_INPUT=1 GOW3_PAD_FILE="$base/android-pad.state" GOW3_PAD_QUIET=1
export GOW3_IME_FILE="$base/ime.request" GOW3_AUDIO_FIFO="$base/audio.fifo"
export GOW3_PRESENT_SOCKET="$base/present.sock"
export GOW2018_SHADER_TABLES=1
export GOW3_BACKGROUND_WARMUP=0 GOW3_PARALLEL_WARMUP=0
echo 'GOW2018 stability: serial pipeline warmup before gameplay'
export GOW2018_FILTER_ALPHA=1 GOW2018_FILTER_ADD=1
if [ "$(setting gow2018_filter_alpha)" = 0 ]; then export GOW2018_FILTER_ALPHA=0; fi
if [ "$(setting gow2018_filter_add)" = 0 ]; then export GOW2018_FILTER_ADD=0; fi
export GOW2018_BATCH_BUFFERS=1
export GOW3_READBACK_LINEAR=1 GOW3_READBACKS=1 GOW2018_ASYNC_FAULT=0 GOW2018_BALANCED=0 GOW2018_LIGHT_MASK=0
export GOW2018_HDR_PIPELINE=0
case "$(setting gow2018_readback_mode)" in
    0) export GOW3_READBACKS=0 ;;
    5) export GOW3_READBACKS=0
       mask=$(setting gow2018_light_mask)
       case "$mask" in
           [0-9]|1[0-5]) export GOW2018_LIGHT_MASK="$mask" ;;
           *) export GOW2018_LIGHT_MASK=3 ;;
       esac
       if [ "$(setting gow2018_hdr_pipeline)" = async ]; then
           export GOW2018_HDR_PIPELINE=1 GOW2018_LIGHT_MASK=1
       fi ;;
    2) export GOW3_READBACKS=2 ;;
    3) export GOW2018_BALANCED=1 ;;
esac
if [ "$(setting gow2018_linear_images)" = 0 ]; then export GOW3_READBACK_LINEAR=0; fi
if [ "$GOW3_READBACKS" != 0 ] && [ "$(setting gow2018_async_fault)" = 1 ]; then
    export GOW2018_ASYNC_FAULT=1
fi
export GOW2018_INLINE_CONSTANTS=1
if [ "$(setting gow2018_inline_constants)" = 0 ]; then export GOW2018_INLINE_CONSTANTS=0; fi
export GOW2018_PREFETCH=1 GOW3_DRAW_PIPE=0
if [ "$(setting gow2018_prefetch)" = 0 ]; then export GOW2018_PREFETCH=0; fi
# Ignore the older combined switch. Each experiment requires an explicit opt-in.
export GOW2018_CONST1K=0
if [ "$(setting gow2018_test_const1k)" = 1 ]; then export GOW2018_CONST1K=1; fi
export GOW2018_UPLOAD=0
if [ "$(setting gow2018_test_upload)" = 1 ]; then export GOW2018_UPLOAD=1; fi
export GOW2018_BATCH4=0
if [ "$(setting gow2018_test_batch4)" = 1 ]; then export GOW2018_BATCH4=1; fi
export GOW3_DRAW_PIPE=0
if [ "$(setting gow2018_test_pipe)" = 1 ]; then export GOW3_DRAW_PIPE=1; fi
export GOW2018_LABELS=0
if [ "$(setting gow2018_test_labels)" = 1 ]; then export GOW2018_LABELS=1; fi
export GOW2018_IB=0
if [ "$(setting gow2018_test_ib)" = 1 ]; then export GOW2018_IB=1; fi
export GOW2018_URGENT=0
if [ "$(setting gow2018_test_urgent)" = 1 ]; then export GOW2018_URGENT=1; fi
if [ "$GOW3_DRAW_PIPE" = 0 ]; then export GOW2018_LABELS=0 GOW2018_IB=0 GOW2018_URGENT=0; fi
if [ "$GOW3_READBACKS" != 1 ]; then export GOW2018_PREFETCH=0; fi
if [ "$GOW2018_PREFETCH" = 0 ]; then export GOW2018_BATCH4=0 GOW2018_URGENT=0; fi
renderer=R26
if [ "$GOW2018_CONST1K$GOW2018_UPLOAD$GOW2018_BATCH4$GOW3_DRAW_PIPE$GOW2018_ASYNC_FAULT$GOW2018_BALANCED" != 000000 ] || [ "$GOW2018_LIGHT_MASK" != 0 ]; then
    [ -r "$runtime/parallel/libgow3gpu.so" ] || { echo 'Missing experimental renderer' >&2; exit 2; }
    export LD_LIBRARY_PATH="$runtime/parallel:$LD_LIBRARY_PATH"
    renderer=R26+tests
fi
echo "GOW2018 readback: mode=$GOW3_READBACKS linearImages=$GOW3_READBACK_LINEAR asyncFault=$GOW2018_ASYNC_FAULT prefetch=$GOW2018_PREFETCH balanced=$GOW2018_BALANCED lightMask=$GOW2018_LIGHT_MASK hdrPipeline=$GOW2018_HDR_PIPELINE"
echo "GOW2018 buffers policy: prefetch=$GOW2018_PREFETCH parallel=$GOW3_DRAW_PIPE extraKiB=192 inline=$GOW2018_INLINE_CONSTANTS renderer=$renderer"
echo "GOW2018 tests: const1k=$GOW2018_CONST1K upload=$GOW2018_UPLOAD batch4=$GOW2018_BATCH4 pipe=$GOW3_DRAW_PIPE labels=$GOW2018_LABELS ib=$GOW2018_IB urgent=$GOW2018_URGENT"
export GOW2018_FILTER_GEOMETRY=1 GOW3_DEFERRED_READBACK=1 GOW2018_WAIT_SITES=1
if [ "$(setting gow2018_filter_geometry)" = 0 ]; then export GOW2018_FILTER_GEOMETRY=0; fi
if [ "$(setting gow2018_defer)" = 0 ]; then export GOW3_DEFERRED_READBACK=0; fi
echo "GOW2018 effects: filterAlpha=$GOW2018_FILTER_ALPHA filterAdd=$GOW2018_FILTER_ADD geometry=$GOW2018_FILTER_GEOMETRY deferred=$GOW3_DEFERRED_READBACK"
if [ "$(setting gow2018_shader_tables)" = 0 ]; then export GOW2018_SHADER_TABLES=0; fi
case "$turnip" in
 gen8|adreno7xx) use_tu=1 ;;
 custom) case "$custom" in *libvulkan_freedreno*.so|*turnip*.so) use_tu=1 ;; *) use_tu=0 ;; esac ;;
 *) use_tu=0 ;;
esac
if [ "$use_tu" = 1 ] && [ "$(setting gow2018_depth_fix)" != 0 ]; then
 case ",${TU_DEBUG:-}," in
  *,nolrz,*) ;;
  *) export TU_DEBUG="${TU_DEBUG:+$TU_DEBUG,}nolrz" ;;
 esac
fi
echo "GOW2018 profile: turnip=$use_tu shaderTables=$GOW2018_SHADER_TABLES readbacks=$GOW3_READBACKS TU_DEBUG=${TU_DEBUG:-unset} orderedSplit=0"
export GOW3_DIRECT_MEMORY_ACCESS="$(setting gow2018_dma)"
export GOW3_DIRECT_MEMORY_ACCESS="${GOW3_DIRECT_MEMORY_ACCESS:-1}"
export GOW3_COPY_GPU_BUFFERS=1
export GOW2018_CAPTURE_DIR="${GOW2018_CAPTURE_DIR:-$files/diagnostics/logs/gpu-capture}"
rm -f "$GOW2018_CAPTURE_DIR/request"
probe="$runtime/bin/gow3-probe"
case ${1:-game} in vulkan) exec "$probe" --vulkan-only ;; esac
out="$base/out"
mkdir -p "$out"
# GOW3_GAME_DIR: the game's folder (eboot.bin, sce_module, sce_sys). Default: gow3port/game.
game=${GOW3_GAME_DIR:-$base/game}
[ -f "$game/eboot.bin" ] || { echo "Game missing: $game (no eboot.bin)" >&2; exit 2; }

# GOW3_PATCH_DIR: an update folder (eboot.bin, sce_sys) laid over the game at start. The merged
# read-only view (scripts/game_update.py) is what prepare/patches/probe use; both dumps stay intact.
update_view=
if [ -n "${GOW3_PATCH_DIR:-}" ]; then
    [ -f "$GOW3_PATCH_DIR/eboot.bin" ] || { echo "Update missing: $GOW3_PATCH_DIR (no eboot.bin)" >&2; exit 2; }
    if ! update_view=$("$python" "$base/scripts/game_update.py" view "$game" "$GOW3_PATCH_DIR" "$out"); then
        echo "Game update: cannot combine the game and its update (see above)" >&2
        exit 2
    fi
    game=$update_view
    echo "Game and update combined from $GOW3_PATCH_DIR" >&2
    trap 'if [ -n "${update_view:-}" ]; then "$python" "$base/scripts/game_update.py" remove "$update_view" 2>/dev/null || true; fi' EXIT
fi


echo 'GOW 2018 | Checking Vulkan'
"$probe" --vulkan-only || { echo 'Bionic Vulkan driver initialization failed' >&2; exit 4; }
echo 'GOW 2018 | Linking game modules'
"$runtime/bin/gow3-prepare" "$game" "$out"
echo 'GOW 2018 | Checking eboot and patch locations'
fps=$(setting fps_limit)
resolution=$(setting render_resolution)
low=$(setting gow2018_low)
fog=$(setting gow2018_fog_off)
shadows=$(setting gow2018_shadows)
"$python" "$base/scripts/gow2018.py" "$game" "$out" "${fps:-60}" "${resolution:-720p}" "${low:-0}" "${fog:-1}" "${shadows:-sun}"
export GOW3_ANDROID_PORT=1 GOW3_UPSCALER=none GOW3_FSR1=0 GOW3_RCAS=0
export GOW3_DMEM_MB=5056 GOW3_VBLANK_HZ=60 GOW3_ENGINE_FPS=60 GOW3_FPS_LIMIT="${fps:-60}"
export GOW2018_IMPORT_LOG=1 GOW3_PRESENT_THREAD=1 GOW3_STALE_READBACK=0 GOW3_FRAME_STATS=1
cd "$base"
echo "Bionic: driver=$turnip chip=$chip; starting God of War (2018)"
# Only retry an incompatible virtual address layout before starting guest code.
attempt=1
while :; do
    status=0
    "$probe" "$out/boot-linked.bin" --content-profile "$out/content.bin" --patches "$out/patches.bin" \
 --app0 "$game" --user "$base/user" --timeout "${GOW3_TIMEOUT:-0}" || status=$?
    if [ "$status" -ne 86 ]; then exit "$status"; fi
    if [ "$attempt" -ge 16 ]; then
        echo 'GOW2018: PRT guard unavailable after 16 layouts' >&2
        exit 86
    fi
    attempt=$((attempt+1))
    echo "GOW2018: PRT guard retry $attempt/16"
done
