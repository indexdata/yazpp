#!/bin/sh
# This file is part of the yazpp toolkit.
# Copyright (C) Index Data
# See the file LICENSE for details.
#
# yaz-my-client and zlint must handle records that a server may legally
# send: database records without a direct-reference and record fragments.
# Each mode of test_hostile_server is run on a Unix socket.

client=../src/yaz-my-client
dir=`mktemp -d "${TMPDIR:-/tmp}/yazpp-records.XXXXXX"` || exit 1
server_pid=
cleanup() {
    test -n "$server_pid" && kill $server_pid 2>/dev/null
    rm -rf "$dir"
}
trap cleanup EXIT

fail() {
    echo "FAIL: $*"
    echo "--- output ---"
    cat "$dir/out"
    exit 1
}

for mode in ok nooid frag; do
    addr="unix:$dir/socket.$mode"
    ./test_hostile_server "$addr" $mode &
    server_pid=$!
    i=0
    while test ! -S "$dir/socket.$mode"; do
        i=`expr $i + 1`
        test $i -gt 20 && fail "server did not start ($mode)"
        sleep 1
    done

    printf 'open %s\nfind 1\nquit\n' "$addr" | $client >"$dir/out" 2>&1
    rc=$?
    test $rc -eq 0 || fail "yaz-my-client exited with $rc ($mode)"
    grep 'Hits: 1' "$dir/out" >/dev/null || fail "no search result ($mode)"
    case $mode in
        ok)    expect='Record type: USmarc' ;;
        nooid) expect='nam  ' ;;
        frag)  expect='Record fragments are not supported' ;;
    esac
    grep "$expect" "$dir/out" >/dev/null ||
        fail "yaz-my-client output lacks '$expect' ($mode)"

    ./zlint "$addr" >"$dir/out" 2>&1
    rc=$?
    test $rc -eq 0 || fail "zlint exited with $rc ($mode)"
    case $mode in
        ok)    expect='record syntax usmarc .. OK' ;;
        nooid) expect='Got Record in different syntax' ;;
        frag)  expect='present returned fragment' ;;
    esac
    grep "$expect" "$dir/out" >/dev/null ||
        fail "zlint output lacks '$expect' ($mode)"

    kill $server_pid
    wait $server_pid 2>/dev/null
    server_pid=
done
exit 0
