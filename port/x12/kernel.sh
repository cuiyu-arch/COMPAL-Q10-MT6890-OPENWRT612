#!/usr/bin/env bash
# Build the NEC X12 (MT6890) kernel, device tree and modules from verified upstream sources.
# Always start from a fresh copy of Linux 6.12.122; nothing is shared with the Q10 Lab86 build.
set -euo pipefail
cd "$(dirname "$0")/../.."
[[ $# == 0 ]] || { echo "No arguments are accepted" >&2; exit 2; }

export ARCH=arm64
export LLVM=${LLVM:--18}
export KBUILD_BUILD_USER=x12 KBUILD_BUILD_HOST=mt6890 KBUILD_BUILD_VERSION=18
export JOBS=${JOBS:-$(nproc)}
version=6.12.122
sha=9996dbb27157f37ead16b49d64fef540a5a49e87165aeb129dd088d1dfc18f3a
archive=${LINUX_TARBALL:-"$PWD/downloads/linux-$version.tar.xz"}
[[ $PWD != *[[:space:]]* ]] || { echo "Use a checkout path without whitespace" >&2; exit 1; }
mkdir -p build out downloads
if [[ ! -f "$archive" ]]; then
    curl -fL --retry 3 -o "$archive.part" "https://cdn.kernel.org/pub/linux/kernel/v6.x/linux-$version.tar.xz"
    echo "$sha  $archive.part" | sha256sum -c -
    mv "$archive.part" "$archive"
fi
echo "$sha  $archive" | sha256sum -c -
work=$(mktemp -d "$PWD/build/x12.XXXXXXXX")
out=$(mktemp -d "$PWD/out/x12-6.12.122.XXXXXXXX")
k="$work/linux-$version"
echo "Working tree: $work"
tar -xJf "$archive" -C "$work"
patch -s -d "$k" --fuzz=0 --batch --forward -p1 <ci/x12/linux.patch
cp -R ci/x12/linux/. "$k/"
cp ci/x12/config "$k/.config"
make -s -C "$k" olddefconfig
make -s -C "$k" -j"$JOBS" Image modules
make -s -C "$k" -j"$JOBS" mediatek/mt6890-x12.dtb
bash port/x12/collect.sh "$k" "$out"
echo "$k" >out/source-x12.tree
echo "$out" >out/source-x12.last
echo "X12 artifacts: $out"
