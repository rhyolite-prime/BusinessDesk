#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
g++ -std=c++20 -I. test/auth/config_file_test.cc -o "$work/config_file_test"
"$work/config_file_test"
