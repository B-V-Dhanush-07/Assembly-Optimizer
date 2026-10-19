#!/usr/bin/env bash
# 1.sh - Build a RISC-V assembly file into an executable, optionally run it.
#
# Usage: ./1.sh [flags] file.s
#
# Flags:
#   -r        Run the executable after building (uses qemu-riscv64)
#   -b        Also create a raw binary file (.bin)
#   -d        Print the disassembly
#   -o NAME   Output executable name (default: input name without extension)
#   -e LABEL  Entry point label (default: auto-detect from .global labels)
#   -D ADDR   Data section address (default: 0x10000000)
#   -t ADDR   Text section address (default: linker default)
#   -h        Help

set -euo pipefail

PREFIX="riscv64-linux-gnu-"
RUN=0; BIN=0; DIS=0
OUT=""; TEXT=""; ENTRY=""; DATA="0x10000000"

#fn outputs the flag's usage as in lines commented at start
usage() {
    sed -n '2,14p' "$0" | sed 's/^# \{0,1\}//'
    exit "${1:-0}"
}

#set variables based on flag
while getopts "rbdo:t:e:D:h" opt; do
    case "$opt" in
        r) RUN=1 ;;
        b) BIN=1 ;;
        d) DIS=1 ;;
        o) OUT="$OPTARG" ;;
        t) TEXT="$OPTARG" ;;
        e) ENTRY="$OPTARG" ;;
        D) DATA="$OPTARG" ;;
        h) usage 0 ;;
        *) usage 1 ;;
    esac
done


#check for any errors
shift $((OPTIND - 1))

[[ $# -eq 1 ]] || { echo "Error: give exactly one .s file." >&2; usage 1; }
SRC="$1"
[[ -f "$SRC" ]] || { echo "Error: '$SRC' not found." >&2; exit 1; }
[[ -n "$OUT" ]] || OUT="$(basename "${SRC%.*}")"

# Check for existense of tools
for tool in as ld nm objcopy objdump; do
    command -v "${PREFIX}${tool}" >/dev/null 2>&1 || {
        echo "Error: ${PREFIX}${tool} not found. Run: sudo apt install gcc-riscv64-linux-gnu" >&2
        exit 1
    }
done

OBJ="${OUT}.o"

# 1. Assemble
echo "Assembling $SRC"
#here bydeafult kept rv64imac we can change later
"${PREFIX}as" -march=rv64imac -mabi=lp64 "$SRC" -o "$OBJ"
#echo "${PREFIX}as" -march=rv64imac -mabi=lp64 "$SRC" -o "$OBJ"

# Detect entry point if not given with -e
#if entry is "" then into globs array adding all the labels
if [[ -z "$ENTRY" ]]; then
    GLOBS=()
    while IFS= read -r sym; do
        [[ -n "$sym" ]] && GLOBS+=("$sym")
    done < <("${PREFIX}nm" "$OBJ" | awk '$2=="T"{print $3}')

    #here for .glbal mai then for label mai it gives column 2 as T rather than t so it goes into globs array

    if [[ ${#GLOBS[@]} -gt 0 ]]; then
        #if array has _start then make entry that start
        if printf '%s\n' "${GLOBS[@]}" | grep -qx "_start"; then
            ENTRY="_start"
        #if array has only 1 element then entry equals the first one else entry=""
        elif [[ ${#GLOBS[@]} -eq 1 ]]; then
            ENTRY="${GLOBS[0]}"
        fi
    fi
fi
 


# 2. Link -> gives the executable file
echo "[2] Linking -> $OUT"
LDFLAGS=(-Tdata="$DATA")
#if text is non-empty then 
[[ -n "$TEXT" ]]  && LDFLAGS+=(-Ttext="$TEXT")
[[ -n "$ENTRY" ]] && LDFLAGS+=(-e "$ENTRY")
"${PREFIX}ld" "${LDFLAGS[@]}" "$OBJ" -o "$OUT"
# echo "${PREFIX}ld" "${LDFLAGS[@]}" "$OBJ" -o "$OUT"
# rm -f "$OBJ"




# 3. Optional raw binary
if [[ $BIN -eq 1 ]]; then
    echo "[3] Creating raw binaries -> ${OUT}.bin (code), ${OUT}.data.bin (data)"
    "${PREFIX}objcopy" -O binary -j .text "$OUT" "${OUT}.bin"
    "${PREFIX}objcopy" -O binary -j .data "$OUT" "${OUT}.data.bin" 2>/dev/null || true
fi

# 4. Optional disassembly
if [[ $DIS -eq 1 ]]; then
    echo "[4] Disassembly:"
    "${PREFIX}objdump" -d "$OUT"
fi

echo "Build OK: ./$OUT"

# 5. Optional run
if [[ $RUN -eq 1 ]]; then
    if ! command -v qemu-riscv64 >/dev/null 2>&1; then
        echo "Error: qemu-riscv64 not found. Run: sudo apt install qemu-user" >&2
        exit 1
    fi
    echo "--- Running ---"
    set +e
    qemu-riscv64 "./$OUT"
    STATUS=$?
    echo "--- Exit status: $STATUS ---"
    exit "$STATUS"
fi