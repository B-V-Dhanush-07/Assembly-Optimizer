# Shared helpers for tests/random (source this file; bash).
#
# kites_result <prog.s>
#   Runs <prog.s> on Kites (single-cycle VM, --vm rvss) and prints the same 18 lines as
#   build/random/refsim:  "a0 0x%016x", "a1 0x%016x", "m0 0x%016x" .. "m15 0x%016x"
#   where m<i> is the 64-bit little-endian value at 0x10000000 + 8*i.
#   Kites binary: $KITES (default: kites-cli on PATH). Timeout: $KITES_TIMEOUT s (default 10).
#   Returns 0 on success; on failure prints "ERROR <reason>" to stderr and returns 3.
#
# Kites' memory_dump.json (from --mem-dump 0x10000000 16) is one JSON object with 16 rows
#   "0x0000000010000000": "0x0000000500000003",
# keyed by the row address (8-byte step); the value is the 8 bytes at that address read as a
# little-endian 64-bit number (byte at addr+7 printed first). So .word 3, 5 -> 0x0000000500000003.
# registers_dump.json has "gp_registers": { "x0" : "0x...", ... } (x2/sp starts at 0x7ffffff0).
#
# All Kites runs share one state folder, so never run two kites_result calls at the same time.

# Where Kites writes its dumps: macOS -> Application Support; Linux / Windows -> a "vm_state"
# folder in the directory kites-cli is run from. On Linux we run it from our own work folder
# (KITES_WORK) so the dumps land in a known place and never in the user's current folder.
KITES_WORK="${KITES_WORK:-${TMPDIR:-/tmp}/asmopt-kites-$$}"
kites_state_dir() {
  case "$(uname -s)" in
    Darwin) echo "$HOME/Library/Application Support/Kites/vm_state" ;;
    *)      echo "$KITES_WORK/vm_state" ;;
  esac
}

kites_result() {
  local prog kites="${KITES:-kites-cli}" tmo="${KITES_TIMEOUT:-10}"
  prog="$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"            # absolute: we cd below
  case "$kites" in */*) kites="$(cd "$(dirname "$kites")" && pwd)/$(basename "$kites")" ;; esac
  local dir; dir="$(kites_state_dir)"
  local regs="$dir/registers_dump.json" memf="$dir/memory_dump.json" errf="$dir/errors_dump.json"
  rm -f "$regs" "$memf" "$errf"
  local log rc
  # perl alarm = portable timeout (macOS has no coreutils `timeout`)
  mkdir -p "$KITES_WORK"
  log="$(cd "$KITES_WORK" && perl -e 'alarm shift; exec @ARGV or exit 127' "$tmo" \
           "$kites" "$prog" --vm rvss --mem-dump 0x10000000 16 2>&1)"
  rc=$?
  if [ $rc -eq 142 ]; then echo "ERROR kites timeout (${tmo}s)" >&2; return 3; fi
  if [ $rc -ne 0 ]; then
    echo "ERROR kites exit $rc: $(printf '%s' "$log" | tail -n 3 | tr '\n' ' ')" >&2; return 3
  fi
  if [ -f "$errf" ] && ! grep -q '"errorCode": *0' "$errf"; then
    echo "ERROR kites assembler: $(tr -s ' \n' ' ' < "$errf" | cut -c1-400)" >&2; return 3
  fi
  if [ ! -s "$regs" ] || [ ! -s "$memf" ]; then
    echo "ERROR kites wrote no dump: $(printf '%s' "$log" | tail -n 3 | tr '\n' ' ')" >&2; return 3
  fi
  local a0 a1
  a0="$(sed -n 's/^ *"x10" *: *"\(0x[0-9a-fA-F]*\)".*/\1/p' "$regs")"
  a1="$(sed -n 's/^ *"x11" *: *"\(0x[0-9a-fA-F]*\)".*/\1/p' "$regs")"
  [ -n "$a0" ] && [ -n "$a1" ] || { echo "ERROR cannot parse $regs" >&2; return 3; }
  echo "a0 $(echo "$a0" | tr 'A-F' 'a-f')"
  echo "a1 $(echo "$a1" | tr 'A-F' 'a-f')"
  local rows
  rows="$(sed -n 's/^ *"\(0x[0-9a-fA-F]*\)" *: *"\(0x[0-9a-fA-F]*\)".*/\1 \2/p' "$memf" \
          | awk 'BEGIN{n=0} { if ($1 != sprintf("0x%016x", 268435456 + 8*n)) bad=1;
                              printf "m%d %s\n", n, tolower($2); n++ }
                 END{ if (n != 16 || bad) exit 1 }')" \
    || { echo "ERROR unexpected memory dump layout in $memf" >&2; return 3; }
  echo "$rows"
}
