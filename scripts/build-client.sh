#!/bin/sh
# Build the myRPC-client and its deb package.
set -e
cd "$(dirname "$0")/../myRPC-client"
make clean
make all
make deb
echo "client package:"
ls -1 *.deb
