#!/bin/sh
# Build the myRPC-server and its deb package.
set -e
cd "$(dirname "$0")/../myRPC-server"
make clean
make all
make deb
echo "server package:"
ls -1 *.deb
