#!/bin/sh
# Build everything and collect packages.
set -e
cd "$(dirname "$0")/.."
make clean
make all
make deb
