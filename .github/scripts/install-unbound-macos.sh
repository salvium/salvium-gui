#!/usr/bin/env bash

set -euo pipefail

version=1.26.3
archive="unbound-${version}.tar.gz"
digest=9a5d920d9bfbfda561a9e14fad286f3d76906d037c5a152c75c895539da5df04
prefix="${RUNNER_TEMP}/unbound-${version}"
source_dir="${RUNNER_TEMP}/unbound-source-${version}"

curl --fail --location --retry 3 \
  --output "${RUNNER_TEMP}/${archive}" \
  "https://www.nlnetlabs.nl/downloads/unbound/${archive}"

printf '%s  %s\n' "${digest}" "${RUNNER_TEMP}/${archive}" | shasum -a 256 --check

python3 - "${RUNNER_TEMP}/${archive}" "${source_dir}" <<'PY'
import pathlib
import shutil
import sys
import tarfile

archive = pathlib.Path(sys.argv[1])
destination = pathlib.Path(sys.argv[2])
if destination.exists():
    shutil.rmtree(destination)
destination.mkdir(parents=True)
with tarfile.open(archive, "r:gz") as source:
    source.extractall(destination, filter="data")
PY

cd "${source_dir}/unbound-${version}"
patch -p1 < "${GITHUB_WORKSPACE}/salvium/contrib/depends/patches/unbound/no-expat.patch"
./configure \
  --prefix="${prefix}" \
  --disable-shared \
  --enable-static \
  --without-pyunbound \
  --with-libexpat=no \
  --with-ssl=/opt/homebrew/opt/openssl@3 \
  --with-libevent=no \
  --without-pythonmodule \
  --disable-flto \
  --with-pthreads \
  --with-libunbound-only \
  --disable-gost \
  --with-pic
make -j"$(sysctl -n hw.ncpu)"
make install

printf 'UNBOUND_ROOT=%s\n' "${prefix}" >> "${GITHUB_ENV}"
