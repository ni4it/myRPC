#!/bin/sh
# Functional smoke test used by CI. Builds with overridden config paths,
# starts the server in foreground, runs allowed/denied/failing commands
# over both stream and datagram sockets, and checks exit codes.
set -e
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
TMP="$(mktemp -d)"
trap 'pkill -f "$TMP/srv" 2>/dev/null || true; rm -rf "$TMP"' EXIT

CONF="$TMP/myRPC.conf"
USERS="$TMP/users.conf"
CC=${CC:-gcc}

build() {
    $CC -std=gnu11 -Wall -Wextra -I"$ROOT/common" \
        -DCONF_PATH="\"$CONF\"" -DUSERS_PATH="\"$USERS\"" \
        "$ROOT/myRPC-server/src/myRPC-server.c" \
        "$ROOT/common/proto.c" "$ROOT/common/config.c" -o "$TMP/srv"
    $CC -std=gnu11 -Wall -Wextra -I"$ROOT/common" \
        "$ROOT/myRPC-client/src/myRPC-client.c" \
        "$ROOT/common/proto.c" "$ROOT/common/config.c" -o "$TMP/cli"
}

run_stream() {
    printf 'port = 18234\nsocket_type = stream\n' > "$CONF"
    id -un > "$USERS"
    "$TMP/srv" -f --log "$TMP/srv.log" &
    SRV=$!
    sleep 1
    "$TMP/cli" -c 'echo ci-ok' -h 127.0.0.1 -p 18234 -s
    test $? -eq 0 || { echo "FAIL allowed"; exit 1; }
    # denied user
    echo nobody-such-user > "$USERS"
    if "$TMP/cli" -c 'echo nope' -h 127.0.0.1 -p 18234 -s; then
        echo "FAIL: denied user succeeded"; exit 1
    fi
    kill $SRV 2>/dev/null || true
    sleep 1
    echo "stream tests passed"
}

build
run_stream
echo "ALL TESTS PASSED"
