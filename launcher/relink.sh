#!/bin/sh
# Run inside a disposable x86-64 Alpine 3.21 container. Read the extracted
# companion from /kit, accept an optional /kit/local.diff and emit only the ELF.
set -eu
exec 3>&1 1>&2
cd "$(mktemp -d)"
apk add --no-cache bash alpine-sdk util-linux file autoconf automake libtool xz \
    eudev-dev gettext-dev linux-headers meson zstd-dev zstd-static zlib-dev zlib-static \
    clang musl-dev mimalloc-dev
apk info -v
tar xf /kit/type2-runtime-fedfad5.tar.gz
cd type2-runtime-fedfad5
# Feed the original, checksum-checked sources to the upstream recipe. Apply
# user edits after the AppImage mount patch and before building the library.
sed -i \
    -e '/^wget .*libfuse/c\cp /kit/fuse-3.15.0.tar.xz .' \
    -e '/^wget .*squashfuse/c\cp /kit/squashfuse-0.5.2.tar.gz 0.5.2.tar.gz' \
    -e 's/meson setup /meson setup -Duseroot=false -Dutils=false -Dexamples=false -Dtests=false /' \
    -e '/^patch -p1/a\if [ -f /kit/local.diff ]; then patch -p1 < /kit/local.diff; fi' \
    scripts/common/install-dependencies.sh
bash scripts/common/install-dependencies.sh
echo local-relink > src/runtime/version
bash scripts/build-runtime.sh
cat out/runtime-x86_64 >&3
