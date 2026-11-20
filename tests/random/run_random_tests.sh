#!/usr/bin/env bash
# Random correctness tests for the optimizer.
#
#   tests/random/run_random_tests.sh [-n CASES] [-s SEED] [-z small|medium|large|mix]
#                                    [-p] [-k path/to/kites-cli] [-o OUTDIR]
#
# For every case:
#   1. build/random/gen writes a random RISC-V program (seed = SEED + case number)
#   2. build/random/refsim works out its CORRECT result on its own (a0, a1 and the 128-byte
#      data area): the reference answer
#   3. the original program is run on Kites (single-cycle): it must give the reference answer,
#      otherwise Kites and the reference disagree and the case is skipped (not the optimizer's fault)
#   4. the program is optimized with all passes for both target processors (fwd, nofwd) and the
#      result is run on Kites: it must give the reference answer -> PASS, else WRONG
#   5. the optimizer's own equivalence check (--verify) must agree with that verdict
#   6. with -p, every pass is also run on its own and checked the same way
# A WRONG case is re-run with --verify-each to name the pass that broke it, and everything is
# saved under OUTDIR/failures/ so it can be replayed.
#
# Needs: dist/asmopt-cli (make cli), a C++20 compiler, kites-cli. Only the single-cycle VM is used.

set -u
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
HERE="$ROOT/tests/random"
CASES=100 SEED=1 SIZE=mix SINGLE=0 OUT="$ROOT/build/random/run"
KITES="${ASMOPT_KITES:-}"
while getopts "n:s:z:pk:o:h" opt; do
  case $opt in
    n) CASES=$OPTARG ;; s) SEED=$OPTARG ;; z) SIZE=$OPTARG ;; p) SINGLE=1 ;;
    k) KITES=$OPTARG ;; o) OUT=$OPTARG ;;
    *) sed -n '2,20p' "$0"; exit 1 ;;
  esac
done
CLI="$ROOT/dist/asmopt-cli"
CXX="${CXX:-c++}"
PASSES="unreach cpf cp ecs po dce licm lu sched schedx"

[ -x "$CLI" ] || { echo "dist/asmopt-cli not found: run 'make cli' first"; exit 2; }
[ -n "$KITES" ] && [ -x "$KITES" ] || { echo "kites-cli not found: pass -k path/to/kites-cli or set ASMOPT_KITES"; exit 2; }
export KITES

# ---- build the two tools when their source is newer than the binary
mkdir -p "$ROOT/build/random"
for tool in gen refsim; do
  src="$HERE/$tool.cpp" bin="$ROOT/build/random/$tool"
  if [ ! -x "$bin" ] || [ "$src" -nt "$bin" ]; then
    "$CXX" -std=c++20 -O2 "$src" -o "$bin" || { echo "could not build $tool"; exit 2; }
  fi
done
GEN="$ROOT/build/random/gen" REFSIM="$ROOT/build/random/refsim"
# shellcheck source=lib.sh
. "$HERE/lib.sh"          # kites_result <prog.s>: Kites' a0, a1, m0..m15 (same format as refsim)

rm -rf "$OUT"; mkdir -p "$OUT/failures"
LOG="$OUT/results.txt"; : > "$LOG"
pass=0 wrong=0 opterr=0 refmis=0 generr=0 agree=0 disagree=0 checks=0
TALLY="$OUT/tally.txt"; : > "$TALLY"     # "culprit <pass>" / "single <pass> ok|bad" lines (bash 3.2: no maps)

size_for() {   # case number -> size
  if [ "$SIZE" = mix ]; then case $(( $1 % 3 )) in 0) echo small ;; 1) echo medium ;; *) echo large ;; esac
  else echo "$SIZE"; fi
}

save_failure() {   # dir-name, files...
  local d="$OUT/failures/$1"; shift; mkdir -p "$d"; cp "$@" "$d/" 2>/dev/null
  echo "$d"
}

# check <case-dir> <label> <passes> <cpu>: optimize, run on Kites, compare with the reference
check() {
  local dir=$1 label=$2 passes=$3 cpu=$4
  local opt="$dir/opt-$label.s"
  checks=$((checks + 1))
  if ! "$CLI" "$dir/prog.s" "$opt" "$passes" --cpu "$cpu" > "$dir/log-$label.txt" 2>&1; then
    opterr=$((opterr + 1)); echo "$seed $label OPTIMIZER-ERROR" >> "$LOG"
    save_failure "seed$seed-$label" "$dir/prog.s" "$dir/log-$label.txt" > /dev/null
    return 2
  fi
  kites_result "$opt" > "$dir/kites-$label.txt" 2> "$dir/kites-$label.err"
  if cmp -s "$dir/kites-$label.txt" "$dir/expected.txt"; then return 0; fi
  # wrong: find the pass that broke it, save everything
  "$CLI" "$dir/prog.s" "$dir/each-$label.s" "$passes" --cpu "$cpu" --verify-each --kites "$KITES" \
        > "$dir/verify-each-$label.txt" 2>&1
  local key
  key=$(sed -n "s/^NOT equivalent after pass .\([a-z]*\). in round \([0-9]*\).*/\1 (round \2)/p" "$dir/verify-each-$label.txt" | head -1)
  key=${key:-not found by --verify-each}
  echo "culprit $key" >> "$TALLY"
  local saved
  saved=$(save_failure "seed$seed-$label" "$dir/prog.s" "$opt" "$dir/expected.txt" "$dir/kites-$label.txt" \
          "$dir/log-$label.txt" "$dir/verify-each-$label.txt")
  diff "$dir/expected.txt" "$dir/kites-$label.txt" > "$saved/diff.txt"
  echo "$seed $label WRONG  [$key]  -> $saved" >> "$LOG"
  return 1
}

start=$(date +%s)
for ((i = 0; i < CASES; i++)); do
  seed=$((SEED + i)); size=$(size_for "$i")
  dir="$OUT/cases/$seed"; mkdir -p "$dir"
  "$GEN" --seed "$seed" --size "$size" > "$dir/prog.s" 2> "$dir/gen.err" || { generr=$((generr + 1)); continue; }
  if ! "$REFSIM" "$dir/prog.s" > "$dir/expected.txt" 2> "$dir/refsim.err"; then
    generr=$((generr + 1)); echo "$seed reference interpreter failed: $(head -1 "$dir/refsim.err")" >> "$LOG"; continue
  fi
  kites_result "$dir/prog.s" > "$dir/kites-orig.txt" 2> "$dir/kites-orig.err"
  if ! cmp -s "$dir/kites-orig.txt" "$dir/expected.txt"; then
    refmis=$((refmis + 1))
    saved=$(save_failure "seed$seed-kites-vs-reference" "$dir/prog.s" "$dir/expected.txt" "$dir/kites-orig.txt" "$dir/kites-orig.err")
    echo "$seed ORIGINAL: Kites and the reference disagree (skipped) -> $saved" >> "$LOG"
    continue
  fi

  for cpu in fwd nofwd; do
    check "$dir" "all-$cpu" all "$cpu"; r=$?
    case $r in 0) pass=$((pass + 1)) ;; 1) wrong=$((wrong + 1)) ;; esac
    # the optimizer's own Kites check must give the same verdict
    if [ $r -ne 2 ]; then
      "$CLI" "$dir/prog.s" "$dir/v-$cpu.s" all --cpu "$cpu" --verify --kites "$KITES" > "$dir/verify-$cpu.txt" 2>&1
      v=$?
      if { [ $r -eq 0 ] && [ $v -eq 0 ]; } || { [ $r -eq 1 ] && [ $v -eq 2 ]; }; then agree=$((agree + 1))
      else disagree=$((disagree + 1)); echo "$seed all-$cpu checker says exit $v, reference says $([ $r -eq 0 ] && echo correct || echo wrong)" >> "$LOG"
      fi
    fi
  done
  if [ "$SINGLE" = 1 ]; then
    for p in $PASSES; do
      if check "$dir" "$p" "$p" fwd; then echo "single $p ok" >> "$TALLY"
      else echo "single $p bad" >> "$TALLY"; fi
    done
  fi
  [ $((i % 10)) -eq 9 ] && printf '  %d/%d cases  (pass %d, wrong %d)\n' $((i + 1)) "$CASES" "$pass" "$wrong"
done
secs=$(( $(date +%s) - start ))

{
echo "=== Random correctness tests ==="
echo "cases: $CASES (seeds $SEED..$((SEED + CASES - 1)), size $SIZE)   time: ${secs}s   Kites VM: single-cycle"
echo "optimized runs checked against the reference answer: $checks"
echo
printf '  %-46s %6d\n' "all passes, correct (fwd + nofwd)" "$pass"
printf '  %-46s %6d\n' "all passes, WRONG result" "$wrong"
printf '  %-46s %6d\n' "optimizer error" "$opterr"
printf '  %-46s %6d\n' "optimizer's --verify agrees with reference" "$agree"
printf '  %-46s %6d\n' "optimizer's --verify disagrees" "$disagree"
printf '  %-46s %6d\n' "skipped: Kites != reference on the ORIGINAL" "$refmis"
printf '  %-46s %6d\n' "skipped: generator / reference error" "$generr"
if [ "$SINGLE" = 1 ]; then
  echo; echo "  each pass on its own (fwd):"
  for p in $PASSES; do
    printf "    %-8s correct %5d   wrong %5d\n" "$p" "$(grep -c "^single $p ok$" "$TALLY")" "$(grep -c "^single $p bad$" "$TALLY")"
  done
fi
if grep -q "^culprit " "$TALLY"; then
  echo; echo "  first failing pass (from --verify-each):"
  sed -n "s/^culprit //p" "$TALLY" | sed "s/ (round.*//" | sort | uniq -c | sort -rn | sed "s/^/  /"
fi
echo; echo "details: $LOG   failures: $OUT/failures/"
} | tee "$OUT/summary.txt"

[ "$wrong" -eq 0 ] && [ "$opterr" -eq 0 ] && [ "$disagree" -eq 0 ]
