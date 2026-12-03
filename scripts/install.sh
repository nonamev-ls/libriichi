#!/usr/bin/env bash
#
# Install a downloaded libriichi wheel into a Python environment — usually a
# venv that mjapi-server points at through `extra_sys_path`.
#
#   bash scripts/install.sh libriichi-0.1.0-cp313-cp313-win_amd64.whl .venv
#   bash scripts/install.sh libriichi-0.1.0-cp313-cp313-manylinux_2_17_aarch64.whl
#
# One wheel carries both rule sets, so this replaces an earlier install rather
# than adding to it. --force-reinstall is deliberate: a wheel built from a
# different upstream revision is still called libriichi, and pip would happily
# leave the old extension files sitting next to the new one.
set -euo pipefail

readonly WHEEL="${1:?usage: install.sh <wheel> [venv]}"
readonly VENV="${2:-}"

python_for() {
  local venv="$1"
  local candidate
  for candidate in "${venv}/Scripts/python.exe" "${venv}/bin/python" "${venv}/bin/python3"; do
    if [ -x "${candidate}" ]; then
      echo "${candidate}"
      return 0
    fi
  done
  return 1
}

if [ -n "${VENV}" ]; then
  if ! PYTHON="$(python_for "${VENV}")"; then
    echo "no python found under ${VENV}" >&2
    exit 2
  fi
else
  PYTHON="${PYTHON:-python}"
fi

"${PYTHON}" -m pip install --force-reinstall --no-deps "${WHEEL}"

# Check what actually loaded, not just that pip exited 0: a wheel built for the
# wrong architecture installs happily on some platforms and only fails much
# later, with an ImportError nobody connects back to the install.
WHEEL_NAME="$(basename "${WHEEL}")" "${PYTHON}" - <<'PY'
import os

import libriichi

print("libriichi", libriichi.__version__, libriichi.__profile__)
print("installed at", libriichi.__file__)

for flavor, want in (("four", 46), ("three", 44)):
    namespace = getattr(libriichi, flavor)
    if namespace is None:
        print(f"{flavor}: absent")
        continue
    consts = namespace.consts
    assert consts.ACTION_SPACE == want, (
        f"libriichi.{flavor}.consts.ACTION_SPACE is {consts.ACTION_SPACE}, expected {want}"
    )
    print(f"{flavor}: ACTION_SPACE={consts.ACTION_SPACE} Bot={namespace.mjai.Bot}")

if libriichi.three is None:
    raise SystemExit(
        f"{os.environ['WHEEL_NAME']} holds only the four-player extension — "
        "the merged libriichi wheel is the one that has both."
    )
PY
