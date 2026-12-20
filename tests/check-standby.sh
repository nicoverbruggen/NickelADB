#!/bin/sh
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
c++ -std=c++11 -Wall -Wextra -Werror tests/check-standby.cc -o "$tmp/check"
(touch "$tmp/ready" && cd "$tmp" && ./check)
