#!/usr/bin/env bash
#
# Convenience wrapper for a local build. CI configures CMake directly; this is
# here so a checkout builds with no arguments on a machine that has Qt in the
# usual place.
#
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

# Newest ~/Qt/6.x/<gcc_64|gcc_arm64> unless QT_DIR is supplied.
if [[ -z "${QT_DIR:-}" ]]; then
    QT_DIR="$(find "$HOME/Qt" -maxdepth 2 -type d \( -name gcc_64 -o -name gcc_arm64 \) \
              2>/dev/null | sort -V | tail -1)"
fi
[[ -n "$QT_DIR" && -d "$QT_DIR" ]] || { echo "error: no Qt found; set QT_DIR" >&2; exit 1; }

CMAKE="${CMAKE:-$(command -v cmake || true)}"
[[ -x "${CMAKE:-}" ]] || CMAKE="$HOME/Qt/Tools/CMake/bin/cmake"
[[ -x "$CMAKE" ]] || { echo "error: no cmake found; set CMAKE" >&2; exit 1; }

NINJA="${NINJA:-$(command -v ninja || true)}"
[[ -x "${NINJA:-}" ]] || NINJA="$HOME/Qt/Tools/Ninja/ninja"

build_dir="${BUILD_DIR:-$here/build}"
build_type="${BUILD_TYPE:-Release}"
bundle_qt="${BUNDLE_QT:-ON}"

args=(-S "$here" -B "$build_dir"
      -DCMAKE_PREFIX_PATH="$QT_DIR"
      -DCMAKE_BUILD_TYPE="$build_type"
      -DLCP_BUNDLE_QT="$bundle_qt")
if [[ -x "$NINJA" ]]; then
    args+=(-G Ninja -DCMAKE_MAKE_PROGRAM="$NINJA")
fi

echo ">> Qt:     $QT_DIR"
echo ">> cmake:  $CMAKE"
echo ">> bundle: $bundle_qt"
"$CMAKE" "${args[@]}"
"$CMAKE" --build "$build_dir" --parallel "$(nproc)"

echo
echo "Output: $here/Bin/linux-$(uname -m)/"
