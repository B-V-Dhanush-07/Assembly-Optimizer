#!/usr/bin/env bash
# Calibrate build/random/refsim against Kites (single-cycle VM, rvss).
#
#   tests/random/calibrate_kites.sh [-k kites-cli] [-o OUTDIR] [-r RANDOM_PROGS] [-f FILTER] [-s STRIDE]
#
#   -s STRIDE runs only every STRIDE-th program of each per-instruction family (the first of
#   each family always runs), e.g. `-s 8 -r 5` is a quick ~1-minute check; default runs all.
#
# Writes small edge-case programs covering every instruction of SPEC.md (R/I ops on edge
# operands, every branch on edge pairs, li/la/mv/neg/nop/j/jal/ret, lw/sw/ld/sd, loops,
# .word in decimal/unsigned/hex) plus some random straight-line+branchy programs.
# Each program is run on Kites (kites_result, one run at a time) and on refsim; both print
# 18 lines (a0, a1, m0..m15) into OUTDIR/<name>.{kites,ref}.txt, which are diffed.
# Each program is laid out to make all 18 lines meaningful: operands are loaded from the
# data area into s1..s8 first, then each result is stored back over the data area
# (16 dwords) and the last two go to a0/a1.
# Exit 0 iff every program matches.

set -u
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
HERE="$ROOT/tests/random"
KITES="${ASMOPT_KITES:-${KITES:-}}"
OUT="$ROOT/build/random/calibrate"
NRANDOM=150
STRIDE=1
FILTER=""
while getopts "k:o:r:f:s:h" opt; do
  case $opt in
    k) KITES=$OPTARG ;; o) OUT=$OPTARG ;; r) NRANDOM=$OPTARG ;; f) FILTER=$OPTARG ;; s) STRIDE=$OPTARG ;;
    *) sed -n '2,15p' "$0"; exit 1 ;;
  esac
done
[ -n "$KITES" ] && [ -x "$KITES" ] || { echo "kites-cli not found: pass -k or set ASMOPT_KITES"; exit 2; }
export KITES
. "$HERE/lib.sh"

REFSIM="$ROOT/build/random/refsim"
mkdir -p "$(dirname "$REFSIM")" "$OUT"
"${CXX:-c++}" -std=c++20 -O2 "$HERE/refsim.cpp" -o "$REFSIM" || exit 2
rm -f "$OUT"/*.s "$OUT"/*.txt

I64MIN=$(( -9223372036854775807 - 1 ))
I64MAX=9223372036854775807
I32MIN=-2147483648
I32MAX=2147483647
E64=(0 1 -1 2 7 -7 31 32 63 64 $I32MAX $I32MIN 0xFFFFFFFF 0x80000000 $I64MAX $I64MIN
     0x123456789ABCDEF0 -0x123456789ABCDEF)
IMM12=(0 1 -1 2 7 -7 2047 -2048 0x555 -0x556)   # emitted in decimal
SHAMT=(0 1 31 32 33 63)
LI32=(0 1 -1 2047 -2048 2048 -2049 4095 4096 0x800 0xFFF 0x1000 0x12345 0x7FFFF800 0x7FFFF7FF
      0x7FFFFFFF $I32MIN $(( I32MIN + 1 )) -0x801 0x12345678 -0x12345678 0x7FFFFFFE 0x40000000
      -0x40000000 0x00FFF800 0x0ABCD000 -0x1000 -0x7FFFF800 0x7FFFF000 -0x7FFFF801 0x80000 1365)
R_OPS=(add sub and or xor sll srl sra slt sltu mul div rem)
I_OPS=(addi andi ori xori slti sltiu)
SH_OPS=(slli srli srai)
BR_OPS=(beq bne blt bge bltu bgeu)
OPND=(s1 s2 s3 s4 s5 s6 s7 s8)
RD=(t0 t1 t2 t3 t4 t5 t6 a2 a3 a4 a5 a6 a7 s9)
VREGS=(t0 t1 t2 t3 t4 t5 t6 a0 a1 a2 a3 a4 a5 a6 a7 s1 s2 s3 s4 s5 s6 s7 s8 s9)
FMTS=(signed unsigned hex)

# ---- program builders ---------------------------------------------------------------------
# data_line FMT v0..v7  -> ".word" line holding the 64-bit values as (lo, hi) words, 32 words
data_line() {
  local fmt=$1; shift
  local words=() v w i
  for v in "$@"; do
    for w in $(( v & 0xFFFFFFFF )) $(( (v >> 32) & 0xFFFFFFFF )); do
      case $fmt in
        hex)      words+=("$(printf '0x%x' "$w")") ;;
        signed)   (( w >= 0x80000000 )) && w=$(( w - 0x100000000 )); words+=("$w") ;;
        *)        words+=("$w") ;;
      esac
    done
  done
  for (( i = ${#words[@]}; i < 32; i++ )); do words+=(0); done
  local IFS=,
  echo "arr: .word ${words[*]}"
}

# begin_prog FMT v0..v7 : start $P with data + prologue (s1..s8 = the 8 values)
begin_prog() {
  local fmt=$1; shift
  local vals=("$@") i
  while (( ${#vals[@]} < 8 )); do vals+=(0); done
  P=".data
$(data_line "$fmt" "${vals[@]}")
.text
    la   s0, arr"
  for i in 0 1 2 3 4 5 6 7; do P+="
    ld   ${OPND[$i]}, $(( 8 * i ))(s0)"; done
  NRES=0
}
emit() { P+="
    $*"; }
# result_of "op args" : compute a result; results 0..15 go to the data area, 16 -> a0, 17 -> a1
result_of() {   # $1 = mnemonic, $2 = operands after rd
  local rd
  if (( NRES < 16 )); then
    rd=${RD[$(( NRES % ${#RD[@]} ))]}
    emit "$1 $rd, $2"
    emit "sd   $rd, $(( 8 * NRES ))(s0)"
  elif (( NRES == 16 )); then emit "$1 a0, $2"
  else emit "$1 a1, $2"
  fi
  NRES=$(( NRES + 1 ))
}

NPROG=0 NRUN=0 NBAD=0 NKERR=0
declare -a BADLIST=()
finish_prog() {   # $1 = description
  local name; name=$(printf 'p%04d' "$NPROG")
  NPROG=$(( NPROG + 1 ))
  if [ -n "$FILTER" ] && [[ "$1" != *"$FILTER"* ]]; then return; fi
  if [ -n "${2:-}" ] && (( $2 % STRIDE != 0 )); then return; fi
  NRUN=$(( NRUN + 1 ))
  local f="$OUT/$name.s"
  printf '# %s\n%s\n' "$1" "$P" > "$f"
  "$REFSIM" "$f" > "$OUT/$name.ref.txt" 2> "$OUT/$name.ref.err"
  local rr=$?
  kites_result "$f" > "$OUT/$name.kites.txt" 2> "$OUT/$name.kites.err"
  local kr=$?
  if (( rr != 0 || kr != 0 )); then
    NBAD=$(( NBAD + 1 )); NKERR=$(( NKERR + (kr != 0) ))
    BADLIST+=("$name")
    echo "ERROR $name [$1]: refsim rc=$rr $(cat "$OUT/$name.ref.err") | kites rc=$kr $(cat "$OUT/$name.kites.err")"
    return
  fi
  if ! diff -q "$OUT/$name.ref.txt" "$OUT/$name.kites.txt" > /dev/null; then
    NBAD=$(( NBAD + 1 )); BADLIST+=("$name")
    echo "MISMATCH $name [$1]"
    diff "$OUT/$name.ref.txt" "$OUT/$name.kites.txt" | sed -n 's/^</    refsim:/p; s/^>/    kites: /p'
  fi
}

# ---- R-type: every ordered pair of E64, 4x4 operand blocks per program --------------------
NE=${#E64[@]}
for op in "${R_OPS[@]}"; do
  OPIDX=0
  for (( ga = 0; ga < NE; ga += 4 )); do
    for (( gb = 0; gb < NE; gb += 4 )); do
      A=("${E64[@]:ga:4}") B=("${E64[@]:gb:4}")
      begin_prog "${FMTS[$(( (ga + gb) / 4 % 3 ))]}" "${A[@]}" "${B[@]}"
      for (( i = 0; i < ${#A[@]}; i++ )); do
        for (( j = 0; j < ${#B[@]}; j++ )); do
          result_of "$op" "${OPND[$i]}, ${OPND[$(( 4 + j ))]}"
        done
      done
      result_of "$op" "${OPND[0]}, ${OPND[0]}"   # a0: rs1 == rs2
      result_of "$op" "zero, ${OPND[1]}"          # a1: x0 operand
      finish_prog "$op A=${A[*]} B=${B[*]}" $(( OPIDX++ ))
    done
  done
done

# ---- I-type with edge immediates; shifts with 0/1/31/32/33/63 ------------------------------
for op in "${I_OPS[@]}" "${SH_OPS[@]}"; do
  OPIDX=0
  case " ${SH_OPS[*]} " in *" $op "*) IMMS=("${SHAMT[@]}") ;; *) IMMS=("${IMM12[@]}") ;; esac
  for (( ga = 0; ga < NE; ga += 8 )); do
    A=("${E64[@]:ga:8}")
    for (( gi = 0; gi < ${#IMMS[@]}; gi += 2 )); do
      begin_prog signed "${A[@]}"
      for imm in "${IMMS[@]:gi:2}"; do
        for (( i = 0; i < ${#A[@]}; i++ )); do result_of "$op" "${OPND[$i]}, $(( imm ))"; done
      done
      result_of "$op" "zero, $(( ${IMMS[$gi]} ))"
      result_of "$op" "${OPND[0]}, $(( ${IMMS[$(( ${#IMMS[@]} - 1 ))]} ))"
      finish_prog "$op A=${A[*]} imm=${IMMS[*]:gi:2}" $(( OPIDX++ ))
    done
  done
done

# ---- branches: taken flag for every ordered pair ------------------------------------------
LBL=0
branch_flag() {   # $1 = branch text with label placeholder @
  local rd=${RD[$(( NRES % ${#RD[@]} ))]}
  (( NRES == 16 )) && rd=a0
  (( NRES == 17 )) && rd=a1
  LBL=$(( LBL + 1 ))
  emit "li   $rd, 0"
  emit "${1//@/B$LBL}"
  emit "li   $rd, 1"
  P+="
B$LBL:"
  (( NRES < 16 )) && emit "sd   $rd, $(( 8 * NRES ))(s0)"
  NRES=$(( NRES + 1 ))
}
for op in "${BR_OPS[@]}"; do
  OPIDX=0
  for (( ga = 0; ga < NE; ga += 4 )); do
    for (( gb = 0; gb < NE; gb += 4 )); do
      A=("${E64[@]:ga:4}") B=("${E64[@]:gb:4}")
      begin_prog hex "${A[@]}" "${B[@]}"
      for (( i = 0; i < ${#A[@]}; i++ )); do
        for (( j = 0; j < ${#B[@]}; j++ )); do
          branch_flag "$op ${OPND[$i]}, ${OPND[$(( 4 + j ))]}, @"
        done
      done
      branch_flag "$op ${OPND[0]}, ${OPND[0]}, @"
      branch_flag "$op zero, ${OPND[1]}, @"
      finish_prog "$op A=${A[*]} B=${B[*]}" $(( OPIDX++ ))
    done
  done
done
for op in beqz bnez; do
  OPIDX=0
  for (( ga = 0; ga < NE; ga += 8 )); do
    A=("${E64[@]:ga:8}")
    begin_prog signed "${A[@]}"
    for (( i = 0; i < ${#A[@]}; i++ )); do branch_flag "$op ${OPND[$i]}, @"; done
    branch_flag "$op zero, @"
    finish_prog "$op A=${A[*]}" $(( OPIDX++ ))
  done
done

# ---- li: decimal and hex, values around every lui/addi(w) boundary -------------------------
for (( g = 0; g < ${#LI32[@]}; g += 18 )); do
  for form in dec hex; do
    begin_prog signed
    for v in "${LI32[@]:g:18}"; do
      v=$(( v ))
      if [ $form = hex ]; then
        if (( v < 0 )); then t=$(printf -- '-0x%x' $(( -v ))); else t=$(printf '0x%x' "$v"); fi
      else t=$v; fi
      result_of li "$t"
    done
    finish_prog "li $form ${LI32[*]:g:18}"
  done
done

# ---- mv / neg / nop / writes to x0 ---------------------------------------------------------
for (( ga = 0; ga < NE; ga += 8 )); do
  A=("${E64[@]:ga:8}")
  begin_prog unsigned "${A[@]}"
  for (( i = 0; i < ${#A[@]}; i++ )); do result_of neg "${OPND[$i]}"; done
  for (( i = 0; i < ${#A[@]}; i++ )); do result_of mv "${OPND[$i]}"; emit nop; done
  result_of neg zero
  result_of mv zero
  finish_prog "neg/mv/nop A=${A[*]}"
done
begin_prog signed -1 $I64MIN 5 7
emit "addi zero, s1, 5"; emit "add x0, s1, s2"; emit "li zero, 1234"; emit "mv x0, s3"
emit "ld zero, 0(s0)"; emit "lw zero, 0(s0)"; emit "neg zero, s1"; emit "sub zero, s1, s2"
emit "slli zero, s1, 3"; emit "jal zero, X0"; emit "li t0, 99"
P+="
X0:"
emit "j X1"; emit "li t0, 98"
P+="
X1:"
result_of add "zero, x0"
result_of addi "x0, -1"
result_of sub "zero, s1"
result_of or "x0, s3"
result_of mv "x0"
finish_prog "writes to x0, jal zero"

# ---- memory: lw sign extension, sw truncation, sd/ld round trip, every slot ----------------
MV=($I64MIN $I64MAX -1 0x80000000 0x7FFFFFFF 0x123456789ABCDEF0 0xFFFFFFFF00000001 0x8000000180000001)
for fmt in "${FMTS[@]}"; do
  begin_prog "$fmt" "${MV[@]}"
  # all 16 words of the 8 dwords: words 0..13 -> RD regs, 14/15 -> a0/a1; then store back
  for (( k = 0; k < 14; k++ )); do emit "lw   ${RD[$k]}, $(( 4 * k ))(s0)"; done
  emit "lw   a0, 56(s0)"; emit "lw   a1, 60(s0)"
  for (( k = 0; k < 14; k++ )); do emit "sd   ${RD[$k]}, $(( 8 * k ))(s0)"; done
  NRES=18
  finish_prog "lw sign extension fmt=$fmt"
done
begin_prog signed "${MV[@]}"
for (( k = 0; k < 8; k++ )); do emit "sw   ${OPND[$k]}, $(( 64 + 4 * k ))(s0)"; done
for (( k = 0; k < 4; k++ )); do emit "sd   ${OPND[$(( k + 4 ))]}, $(( 96 + 8 * k ))(s0)"; done
emit "sw   s1, 100(s0)"
emit "ld   a0, 64(s0)"; emit "lw   a1, 100(s0)"
NRES=18
finish_prog "sw truncation / sd / mixed overwrite"
begin_prog hex "${MV[@]}"
for (( k = 0; k < 32; k++ )); do emit "sw   ${OPND[$(( k % 8 ))]}, $(( 4 * k ))(s0)"; done
emit "ld   a0, 120(s0)"; emit "lw   a1, 124(s0)"
finish_prog "sw every word slot"
begin_prog unsigned "${MV[@]}"
for (( k = 0; k < 16; k++ )); do emit "sd   ${OPND[$(( (k * 3) % 8 ))]}, $(( 8 * k ))(s0)"; done
emit "lw   a0, 4(s0)"; emit "ld   a1, 112(s0)"
finish_prog "sd every dword slot"

# ---- control flow: jal/ret, j, nested loops, computed loop count, ra after expanded pseudos -
begin_prog signed 5 3 -2 100 0 1 7 9
P+="
    jal  ra, fn0
    sd   a0, 0(s0)
    jal  ra, fn1
    sd   a0, 8(s0)
    sd   a1, 16(s0)
    sd   ra, 24(s0)
    li   s10, 6
    li   t4, 0
L1:
    add  t4, t4, s10
    li   s11, 3
L2: addi t5, t5, 1
    addi s11, s11, -1
    bnez s11, L2
    addi s10, s10, -1
    bnez s10, L1
    sd   t4, 32(s0)
    sd   t5, 40(s0)
    andi s10, s3, 7
    addi s10, s10, 1
L3: addi t6, t6, 2
    addi s10, s10, -1
    bnez s10, L3
    sd   t6, 48(s0)
    j    L4
    li   t6, 999
L4: sd   t6, 56(s0)
    li   t0, 0x12345678
    beq  s1, s1, M1
    li   t0, 0x7ffff7ff
    li   t1, 5
M1: jal  ra, g
    sd   ra, 64(s0)
    li   t3, -0x12345
    jal  ra, g
    sd   ra, 72(s0)
    la   t5, arr
    jal  ra, g
    sd   ra, 80(s0)
    sd   t0, 88(s0)
    sd   t5, 96(s0)
    li   a0, 0
    li   s10, 4
L5: jal  ra, g
    addi s10, s10, -1
    bnez s10, L5
    mv   a1, ra
    j    done
fn0: add  a0, s1, s2
    slli a0, a0, 3
    ret
fn1: sub  a0, s1, s2
    li   a1, -77
    beqz a0, F1x
    neg  a1, a1
F1x:
    ret
g:  addi a0, a0, 1
    ret
done:"
NRES=18
finish_prog "jal/ret/j/loops/ra values"

# ---- random straight-line + forward-branch programs ----------------------------------------
RANDOM=12345
rnd64() { echo $(( (RANDOM << 49) ^ (RANDOM << 34) ^ (RANDOM << 19) ^ (RANDOM << 4) ^ (RANDOM & 15) )); }
pick() {   # pick ARRAYNAME -> random element (bash 3.2: no namerefs)
  local n; eval "n=\${#$1[@]}"
  eval "echo \"\${$1[$(( RANDOM % n ))]}\""
}
ALLOPS=("${R_OPS[@]}" "${I_OPS[@]}" "${SH_OPS[@]}" li mv neg lw ld sw sd nop br br)
for (( p = 0; p < NRANDOM; p++ )); do
  vals=()
  for k in 0 1 2 3 4 5 6 7; do
    case $(( RANDOM % 3 )) in
      0) vals+=("$(pick E64)") ;; 1) vals+=("$(rnd64)") ;; *) vals+=($(( RANDOM % 201 - 100 ))) ;;
    esac
  done
  begin_prog "${FMTS[$(( p % 3 ))]}" "${vals[@]}"
  n=$(( 10 + RANDOM % 31 ))
  for (( s = 0; s < n; s++ )); do
    op=$(pick ALLOPS); rd=$(pick VREGS); r1=$(pick VREGS); r2=$(pick VREGS)
    (( RANDOM % 8 == 0 )) && r1=zero
    case " ${R_OPS[*]} " in *" $op "*) emit "$op $rd, $r1, $r2"; continue ;; esac
    case " ${SH_OPS[*]} " in *" $op "*) emit "$op $rd, $r1, $(( RANDOM % 64 ))"; continue ;; esac
    case " ${I_OPS[*]} " in *" $op "*) emit "$op $rd, $r1, $(( RANDOM % 4096 - 2048 ))"; continue ;; esac
    case $op in
      li) if (( RANDOM % 2 )); then emit "li $rd, $(( $(pick LI32) ))"
          else emit "li $rd, $(( ((RANDOM << 17) ^ (RANDOM << 2)) - 2147483648 ))"; fi ;;
      mv|neg) emit "$op $rd, $r1" ;;
      nop) emit nop ;;
      lw|sw) emit "$op $rd, $(( 4 * (RANDOM % 32) ))(s0)" ;;
      ld|sd) emit "$op $rd, $(( 8 * (RANDOM % 16) ))(s0)" ;;
      br)
        LBL=$(( LBL + 1 ))
        b=$(pick BR_OPS)
        if (( RANDOM % 4 == 0 )); then emit "$( (( RANDOM % 2 )) && echo beqz || echo bnez ) $r1, R$LBL"
        else emit "$b $r1, $r2, R$LBL"; fi
        for (( q = 0; q <= RANDOM % 3; q++ )); do
          emit "addi $(pick VREGS), $(pick VREGS), $(( RANDOM % 101 - 50 ))"
        done
        P+="
R$LBL:" ;;
    esac
  done
  # fold every value register into a0/a1 so all of them are observed
  emit "xor  a0, a0, t0"; emit "add  a1, a1, t1"
  for r in t2 t3 t4 t5 t6 a2 a3 a4 a5 a6 a7 s1 s2 s3 s4 s5 s6 s7 s8 s9; do
    emit "slli a0, a0, 1"; emit "xor  a0, a0, $r"; emit "mul  a1, a1, s0"; emit "add  a1, a1, $r"
  done
  NRES=18
  finish_prog "random #$p"
done

echo "programs run=$NRUN (of $NPROG)  line checks=$(( NRUN * 18 ))  failing programs=$NBAD (kites errors: $NKERR)"
echo "outputs in $OUT"
(( NBAD == 0 ))
