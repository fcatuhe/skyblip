#!/usr/bin/env bash
set -euo pipefail

mode=${1:-build}
case "$mode" in
  build|twister) ;;
  *) echo "usage: setup_zephyr_ci.sh [build|twister]" >&2; exit 1 ;;
esac

root=$(pwd)
venv=$root/.zephyr-venv
sdk_base=$HOME/.cache/zephyr-sdk
python=$venv/bin/python3
west=$venv/bin/west

if [ ! -x "$west" ]; then
  python3 -m venv "$venv"
  "$python" -m pip install --quiet --upgrade pip west
fi

if [ ! -d "$root/.west" ]; then
  "$west" init -l "$root/firmware"
fi

if [ ! -f "$root/zephyr/SDK_VERSION" ] || [ ! -f "$root/bootloader/mcuboot/scripts/requirements.txt" ]; then
  "$west" update --narrow --fetch-opt=--depth=1
fi

req_stamp=$venv/.skyblip-req-$mode.sha256
req_hash=$(sha256sum "$root/zephyr/scripts/requirements-base.txt" "$root/bootloader/mcuboot/scripts/requirements.txt" | sha256sum | cut -d' ' -f1)
if [ "$(cat "$req_stamp" 2>/dev/null || true)" != "$req_hash" ]; then
  extra=()
  if [ "$mode" = twister ]; then
    extra=(colorama "ply>=3.10" "junitparser>=3.0.0" natsort)
  fi
  "$python" -m pip install --quiet \
    -r "$root/zephyr/scripts/requirements-base.txt" \
    -r "$root/bootloader/mcuboot/scripts/requirements.txt" \
    "${extra[@]}"
  echo "$req_hash" > "$req_stamp"
fi

version=$(cat "$root/zephyr/SDK_VERSION")
sdk_dir=$sdk_base/zephyr-sdk-$version
if [ ! -x "$sdk_dir/gnu/arm-zephyr-eabi/bin/arm-zephyr-eabi-gcc" ]; then
  host=linux-$(uname -m)
  release=https://github.com/zephyrproject-rtos/sdk-ng/releases/download/v$version
  minimal=zephyr-sdk-${version}_${host}_minimal.tar.xz
  toolchain=toolchain_gnu_${host}_arm-zephyr-eabi.tar.xz
  pins=$root/firmware/zephyr-sdk.sha256
  downloads=$(mktemp -d)
  trap 'rm -rf "$downloads"' EXIT
  mkdir -p "$sdk_base"
  awk -v a="$minimal" -v b="$toolchain" '$2 == a || $2 == b' "$pins" > "$downloads/expected.sum"
  [ "$(wc -l < "$downloads/expected.sum")" = 2 ] \
    || { echo "FAIL: $pins does not pin $minimal and $toolchain (update it for SDK $version)" >&2; exit 1; }
  for file in "$minimal" "$toolchain"; do
    curl -fsSL -o "$downloads/$file" "$release/$file"
  done
  (cd "$downloads" && sha256sum -c expected.sum)
  [ -d "$sdk_dir" ] || tar -xf "$downloads/$minimal" -C "$sdk_base"
  mkdir -p "$sdk_dir/gnu"
  tar -xf "$downloads/$toolchain" -C "$sdk_dir/gnu"
fi

cmake -P "$sdk_dir/cmake/zephyr_sdk_export.cmake" >/dev/null

if [ -n "${CCACHE_DIR:-}" ]; then
  mkdir -p "$CCACHE_DIR"
  ccache -M "${CCACHE_MAXSIZE:-1G}" >/dev/null
fi

if [ -n "${GITHUB_PATH:-}" ]; then
  echo "$venv/bin" >> "$GITHUB_PATH"
fi
if [ -n "${GITHUB_ENV:-}" ]; then
  echo "ZEPHYR_BASE=$root/zephyr" >> "$GITHUB_ENV"
  echo "ZEPHYR_SDK_INSTALL_DIR=$sdk_dir" >> "$GITHUB_ENV"
  echo "ZEPHYR_TOOLCHAIN_VARIANT=zephyr" >> "$GITHUB_ENV"
fi
