#!/usr/bin/env bash
# Self-check for tests/random/gen.cpp: generate programs across the sizes, run each
# through the optimizer (all passes) and, if built, the reference interpreter.
# Usage: tests/random/check_gen.sh [N_PER_SIZE=20]
set -u
cd "$(dirname "$0")/../.."
N=${1:-20}
mkdir -p build/random
c++ -std=c++20 -O2 tests/random/gen.cpp -o build/random/gen || exit 1
[ -x dist/asmopt-cli ] || make cli >/dev/null || exit 1
if [ -f tests/random/refsim.cpp ] && [ ! -x build/random/refsim -o tests/random/refsim.cpp -nt build/random/refsim ]; then
    c++ -std=c++20 -O2 tests/random/refsim.cpp -o build/random/refsim || echo "refsim build failed"
fi
REFSIM=""
[ -x build/random/refsim ] && REFSIM=build/random/refsim

W=$(mktemp -d)
opt_fail=0; sim_fail=0; total=0; nondet=0; outsim_fail=0; mismatch=0
for size in small medium large; do
    sum_i=0; min_i=999999; max_i=0; loops=0; nested=0; calls=0; dia=0; unr=0
    for ((s = 1; s <= N; s++)); do
        total=$((total + 1))
        st=$(build/random/gen --seed "$s" --size "$size" --stats 2>&1 >"$W/in.s")
        build/random/gen --seed "$s" --size "$size" | cmp -s - "$W/in.s" || nondet=$((nondet + 1))
        eval "$(echo "$st" | tr ' ' '\n' | sed 's/^/st_/')"
        sum_i=$((sum_i + st_instrs)); loops=$((loops + st_loops)); nested=$((nested + st_nested))
        calls=$((calls + st_calls)); dia=$((dia + st_diamonds)); unr=$((unr + st_unreach))
        ((st_instrs < min_i)) && min_i=$st_instrs; ((st_instrs > max_i)) && max_i=$st_instrs
        if ! ./dist/asmopt-cli "$W/in.s" "$W/out.s" all >"$W/opt.log" 2>&1 || grep -qi 'error' "$W/opt.log"; then
            opt_fail=$((opt_fail + 1))
            cp "$W/in.s" "$W/fail_opt_${size}_$s.s"; cp "$W/opt.log" "$W/fail_opt_${size}_$s.log"
            echo "OPT FAIL $size seed $s: $(head -c 300 "$W/opt.log" | tr '\n' ' ')"
        fi
        if [ -n "$REFSIM" ]; then
            if ! "$REFSIM" "$W/in.s" >"$W/sim.txt" 2>"$W/sim.err"; then
                sim_fail=$((sim_fail + 1)); cp "$W/in.s" "$W/fail_sim_${size}_$s.s"
                echo "SIM FAIL $size seed $s: $(head -c 300 "$W/sim.err" | tr '\n' ' ')"
            elif ! "$REFSIM" "$W/out.s" >"$W/sim2.txt" 2>"$W/sim2.err"; then
                # informational only: optimizer output may leave the SPEC subset
                outsim_fail=$((outsim_fail + 1))
                echo "refsim rejects optimized output $size seed $s: $(grep -h -o 'ERROR.*' "$W/sim2.out" "$W/sim2.txt" "$W/sim2.err" 2>/dev/null | head -1)"
            elif ! cmp -s "$W/sim.txt" "$W/sim2.txt"; then
                mismatch=$((mismatch + 1)); cp "$W/in.s" "$W/mismatch_${size}_$s.s"; cp "$W/out.s" "$W/mismatch_${size}_$s.opt.s"
                echo "refsim MISMATCH original vs optimized $size seed $s"
            fi
        fi
    done
    echo "$size: n=$N instrs avg=$((sum_i / N)) min=$min_i max=$max_i loops=$loops (nested $nested) calls=$calls diamonds=$dia unreach_jumps=$unr"
done
echo "total=$total optimizer_failures=$opt_fail refsim_failures=$sim_fail nondeterministic=$nondet refsim=${REFSIM:-not built}"
echo "info: refsim rejected optimized output=$outsim_fail, original-vs-optimized refsim mismatches=$mismatch"
echo "workdir: $W"
[ $opt_fail -eq 0 ] && [ $sim_fail -eq 0 ] && [ $nondet -eq 0 ]
