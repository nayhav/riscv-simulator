#!/usr/bin/env bash
set -euo pipefail

if [[ $(uname -s) != Linux ]]; then
    echo 'The pinned Spike build requires a Linux host. See docs/linux-verification.md.' >&2
    exit 1
fi

export LC_ALL=C
for tool in git gcc g++ make dtc python3 riscv64-unknown-elf-{as,ld,objcopy,readelf}; do
    if ! command -v "$tool" >/dev/null; then
        printf 'Missing tool: %s. See docs/linux-verification.md for packages.\n' "$tool" >&2
        exit 1
    fi
done

proof_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
project=$(cd -- "$proof_dir/../../.." && pwd)
output="$project/build/spike-proof"
mkdir -p -- "$output"
work=$(mktemp -d "$output/setup-XXXXXXXX")
printf 'Spike build artifacts: %s\n' "$work"

revision=530af85d83781a3dae31a4ace84a573ec255fefa
upstream=https://github.com/riscv-software-src/riscv-isa-sim.git
mkdir -- "$work/source" "$work/obj"

{
    uname -smr
    gcc --version
    g++ --version
    make --version
    dtc --version
    python3 --version
    git --version
    printf 'Pinned Spike revision: %s\n' "$revision"
} | tee "$work/toolchain.txt"

exec > >(tee -a "$work/build.log") 2>&1
set -x
git -C "$work/source" init --quiet
git -C "$work/source" fetch --depth=1 "$upstream" "$revision"
git -C "$work/source" checkout --detach FETCH_HEAD
actual_revision=$(git -C "$work/source" rev-parse HEAD)
[[ "$actual_revision" == "$revision" ]]
printf 'Checked-out Spike revision: %s\n' "$actual_revision"

cd -- "$work/obj"
CC=gcc CXX=g++ ../source/configure --prefix="$work/install"
make -j2
make install
python3 "$proof_dir/run.py" --spike "$work/install/bin/spike"
