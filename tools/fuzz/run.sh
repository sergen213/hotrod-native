#!/usr/bin/env bash
# -fork mode crashes in clang 23 libFuzzer (secondsSinceProcessStartUp), hence -jobs/-workers.
# Builds the libFuzzer harnesses in an ASan+UBSan+fuzzer build and runs them in parallel.
#   tools/fuzz/run.sh [seconds-per-fuzzer=600] [build-dir=build-fuzz] [fuzzer...]
# Corpora: analysis/fuzz/<name>/ (gitignored; seeded from the original game files by seed.sh).
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
secs=${1:-600}; build=${2:-build-fuzz}; shift $(( $# > 2 ? 2 : $# )) || true
all=(zip ini image cmx level menumap db font save net session sound)
list=("${@:-${all[@]}}")
san="-fsanitize=fuzzer-no-link,address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer -g"
cmake -S "$root" -B "$root/$build" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_C_COMPILER=clang \
    -DCMAKE_CXX_COMPILER=clang++ -DHR_FUZZ=ON -DHR_BUILD_TESTS=OFF "-DCMAKE_C_FLAGS=$san" "-DCMAKE_CXX_FLAGS=$san" >/dev/null
cmake --build "$root/$build" --target "${list[@]/#/fuzz_}"
"$root/tools/fuzz/seed.sh"
jobs=$(( $(nproc) / ${#list[@]} )); (( jobs < 1 )) && jobs=1
export UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ASAN_OPTIONS=detect_leaks=1
for f in "${list[@]}"; do
    out="$root/analysis/fuzz/out/$f"; mkdir -p "$out" "$root/analysis/fuzz/$f"
    ( cd "$out" && "$root/$build/tools/fuzz/fuzz_$f" -max_total_time="$secs" -jobs="$jobs" -workers="$jobs" \
        -rss_limit_mb=2048 -malloc_limit_mb=1024 -timeout=30 -max_len=$([[ $f == level ]] && echo 4194304 || echo 1048576) \
        "$root/analysis/fuzz/$f" >/dev/null 2>&1 ) & # per-worker logs: fuzz-N.log
done
wait
for f in "${list[@]}"; do
    n=$(ls "$root/analysis/fuzz/out/$f" | grep -cE '^(crash|leak|timeout|oom)-' || true)
    echo "fuzz_$f: $n findings, corpus $(ls "$root/analysis/fuzz/$f" | wc -l)"
done
