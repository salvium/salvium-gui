#!/usr/bin/env bash

set -euo pipefail

version=21.12
archive="protobuf-all-${version}.tar.gz"
digest=2c6a36c7b5a55accae063667ef3c55f2642e67476d96d355ff0acb13dbb47f09
prefix="${RUNNER_TEMP}/protobuf-${version}"
source_dir="${RUNNER_TEMP}/protobuf-source-${version}"
build_dir="${RUNNER_TEMP}/protobuf-build-${version}"
build_jobs="$(sysctl -n hw.ncpu 2>/dev/null || getconf _NPROCESSORS_ONLN)"

curl --fail --location --retry 3 \
  --output "${RUNNER_TEMP}/${archive}" \
  "https://github.com/protocolbuffers/protobuf/releases/download/v${version}/${archive}"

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

cmake \
  -S "${source_dir}/protobuf-${version}" \
  -B "${build_dir}" \
  -D CMAKE_BUILD_TYPE=Release \
  -D CMAKE_INSTALL_PREFIX="${prefix}" \
  -D CMAKE_POLICY_VERSION_MINIMUM=3.5 \
  -D CMAKE_POSITION_INDEPENDENT_CODE=ON \
  -D protobuf_BUILD_SHARED_LIBS=OFF \
  -D protobuf_BUILD_TESTS=OFF \
  -D protobuf_WITH_ZLIB=OFF
cmake --build "${build_dir}" --parallel "${build_jobs}"
cmake --install "${build_dir}"

printf 'PROTOBUF_ROOT=%s\n' "${prefix}" >> "${GITHUB_ENV}"
printf '%s/bin\n' "${prefix}" >> "${GITHUB_PATH}"
