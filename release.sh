#!/usr/bin/sh
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
cd "$SCRIPT_DIR"

export BUILD_TIME="$(date -u +%Y-%m-%dT%H:%M:%SZ)"
export BUILD_VERSION="$(git rev-parse --short HEAD)"

cargo build --release --bin lmc

mkdir -p ../bin
rm -f ../bin/lmc
cp -f target/release/lmc ../bin/lmc
