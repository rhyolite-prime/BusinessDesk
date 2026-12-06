#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
: "${JSONCPP_SOURCE_DIR:?Set JSONCPP_SOURCE_DIR to a JsonCpp checkout with dist/jsoncpp.cpp}"
: "${OPENSSL_SOURCE_DIR:?Set OPENSSL_SOURCE_DIR to a built OpenSSL checkout}"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
python3 test/users/prepare_mocks.py "$work/mocks"
g++ -std=c++20 -O0 -I"$work/mocks" -I. -I"$JSONCPP_SOURCE_DIR/dist" -I"$OPENSSL_SOURCE_DIR/include" -Iexternal_deps/Bcrypt.cpp/include \
  test/api_keys/controller_test.cc controllers/ApiKeyController.cc "$JSONCPP_SOURCE_DIR/dist/jsoncpp.cpp" \
  external_deps/Bcrypt.cpp/src/{bcrypt,blowfish}.cpp "$OPENSSL_SOURCE_DIR/libcrypto.a" -ldl -pthread -o "$work/test"
"$work/test"
