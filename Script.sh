#!/bin/bash

# Script to convert .s to executable
set -o pipefail

if [[ $# -gt 1 ]]; then
    echo "Usage: $0 [assembly-file]" >&2
    exit 2
elif [[ $# -eq 1 ]]; then
    file_path=$1
else
    read -r -p "Enter file path: " file_path
fi

# Check that the tools needed by the build and run steps are available.
for tool in riscv64-linux-gnu-as riscv64-linux-gnu-ld ./timmer; do
    if [[ "$tool" == ./* ]]; then
        [[ -x "$tool" ]] || {
            echo "Error: Required executable '$tool' was not found or is not executable" >&2
            exit 1
        }
    elif ! command -v "$tool" >/dev/null 2>&1; then
        echo "Error: Required tool '$tool' was not found in PATH" >&2
        exit 1
    fi
done

# Validate input
if [[ ! -e "$file_path" ]]; then
    echo "Error: File does not exist"
    exit 1
elif [[ ! -f "$file_path" ]]; then
    echo "Error: Path is not a regular file"
    exit 1
elif [[ ! -r "$file_path" ]]; then
    echo "Error: File is not readable"
    exit 1
elif [[ ! "$file_path" =~ \.(s|S|asm)$ ]]; then
    echo "Error: Not an assembly file"
    exit 1
fi

echo "Valid assembly file"

# Extract source filename
source_file=$(basename "$file_path")

# Remove extension
file_name="${source_file%.*}"

# Create names
object_file="${file_name}.o"
executable_file="$file_name"
dir_name="${file_name}_dir"

# Get directory containing source file
source_dir=$(dirname "$file_path")

# Full path of working directory
work_dir="${source_dir}/${dir_name}"

# Do not overwrite output from an earlier build.
if [[ -e "$work_dir" ]]; then
    echo "Error: Output directory already exists: $work_dir" >&2
    exit 1
fi

# Create working directory
if ! mkdir "$work_dir"; then
    echo "Error: Could not create output directory: $work_dir" >&2
    exit 1
fi

# Copy source file into working directory
if ! cp "$file_path" "$work_dir/"; then
    echo "Error: Could not copy source file to: $work_dir" >&2
    exit 1
fi

# Assemble
if ! riscv64-linux-gnu-as -o "${work_dir}/${object_file}" "${work_dir}/${source_file}"; then
    echo "Assembly failed" >&2
    exit 1
fi

# Link
if ! riscv64-linux-gnu-ld -o "${work_dir}/${executable_file}" "${work_dir}/${object_file}"; then
    echo "Linking failed" >&2
    exit 1
fi

echo "Executable created: ${executable_file} in directory ${work_dir}"
echo "----Running ----"
# Run using absolute path
./timmer "${work_dir}/${executable_file}"