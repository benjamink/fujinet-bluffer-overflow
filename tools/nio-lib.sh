#!/bin/sh
# nio-lib.sh REPO TARGET... -- build those targets of a fujinet-nio-lib
# checkout and copy the libraries and headers to lib/fujinet-nio, where a
# build inside the defoogi container finds them too.
set -e
repo=$1
shift
[ -f "$repo/include/fujinet-nio.h" ] || {
    echo "nio-lib.sh: set FUJINET_NIO_LIB to a fujinet-nio-lib checkout" >&2; exit 1; }
out=$(cd "$(dirname "$0")/.." && pwd)/lib/fujinet-nio
mkdir -p "$out/include"
cp "$repo"/include/*.h "$out/include/"
for target in "$@"; do
    make -C "$repo" "$target"
    cp "$repo/build/fujinet-nio-$target".* "$out/"
done
