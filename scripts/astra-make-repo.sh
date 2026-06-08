#!/bin/sh
# Build a simple local apt repository from the deb packages and register
# it. Run on each Astra Linux SE 1.7 stand (server and client).
#   sudo sh scripts/astra-make-repo.sh
set -e
REPO=/srv/myrpc-repo
SRC="$(cd "$(dirname "$0")/.." && pwd)/packages"

mkdir -p "$REPO"
cp "$SRC"/*.deb "$REPO"/
cd "$REPO"
dpkg-scanpackages . /dev/null | gzip -9c > Packages.gz
echo "deb [trusted=yes] file:$REPO ./" > /etc/apt/sources.list.d/myrpc.list
apt-get update
echo "Local repo ready at $REPO. Install with:"
echo "  apt-get install myrpc-server   # on the server"
echo "  apt-get install myrpc-client   # on the client"
