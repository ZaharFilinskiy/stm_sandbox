#!/bin/sh
# Only for an isolated bench. Restore the original option on exit.
set -eu
opt=/proc/sys/net/ipv4/tcp_timestamps
old=$(cat "$opt")
trap 'echo "$old" > "$opt"' EXIT
trap 'exit 1' HUP INT TERM
echo 0 > "$opt"
cd /tmp/latency
"./$1" "$2" "$3"
