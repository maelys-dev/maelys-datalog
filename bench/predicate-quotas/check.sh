#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Run once per installed SDK profile. Build outside the checkout.
set -eu
cd "$(dirname "$0")"
sdk="${1:?absolute installed SDK prefix}"
scratch="$(mktemp -d)"
trap 'rm -rf "$scratch"' EXIT
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -pedantic -I"$sdk/include" \
    -x c++ -fsyntax-only ../../docs/proposals/predicate-session-quotas.h
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic -I"$sdk/include" \
    contract.c "$sdk/lib/libmaelys_datalog.a" -o "$scratch/model"
"$scratch/model"
