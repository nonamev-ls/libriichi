#!/usr/bin/env bash
#
# Build libriichi wheels for the machine you are on.
#
#   bash scripts/build.sh              # both flavors, merged into one wheel
#   bash scripts/build.sh 4p           # only the four-player extension
#   bash scripts/build.sh 3p           # only the sanma extension
#   PYTHON=.venv/Scripts/python.exe bash scripts/build.sh
#
# Both extensions normally ship in a single wheel (libriichi/_four, libriichi/
# _three), so this script builds each flavor and then merges them with
# scripts/merge_wheels.py. The single-flavor modes exist for debugging a build
# that only concerns one rule set.
#
# This is the "give me a wheel for this laptop" path; the GitHub workflow is
# what covers the other platforms and Python versions.
set -euo pipefail

readonly HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
readonly ROOT="$(cd "${HERE}/.." && pwd)"
readonly TARGET="${1:-both}"
readonly PYTHON="${PYTHON:-python}"

case "${TARGET}" in
  both) readonly FLAVORS="4p 3p" ;;
  4p | 3p) readonly FLAVORS="${TARGET}" ;;
  *)
    echo "unknown target '${TARGET}' — use both, 4p or 3p" >&2
    exit 2
    ;;
esac

set -a
# shellcheck source=../pins.env
. "${ROOT}/pins.env"
set +a

if ! "${PYTHON}" -c "import sys" 2>/dev/null; then
  echo "no usable Python at '${PYTHON}' — set PYTHON=/path/to/python" >&2
  exit 1
fi

echo "==> installing maturin"
"${PYTHON}" -m pip install --quiet --upgrade 'maturin>=1.9,<2.0'

build_one() {
  local flavor="$1"
  local repo ref module

  case "${flavor}" in
    4p) repo="${MORTAL_REPO}"; ref="${MORTAL_REF}"; module="_four" ;;
    3p) repo="${SANMA_REPO}"; ref="${SANMA_REF}"; module="_three" ;;
  esac

  local dest="${ROOT}/src/${flavor}"
  echo
  echo "==> ${flavor}: ${repo} @ ${ref}"

  rm -rf "${dest}"
  mkdir -p "${dest}"
  git -C "${dest}" init -q
  git -C "${dest}" remote add origin "${repo}"
  # Fetch by name rather than --depth 1: a shallow fetch of a bare sha depends
  # on server-side allow-any-sha1, and both repos are only a few MB anyway.
  git -C "${dest}" fetch -q origin "${ref}"
  git -C "${dest}" checkout -q FETCH_HEAD
  git -C "${dest}" log -1 --format='    %H %s'

  # The extension has to be named after the module it becomes. Both upstream
  # crates call their pymodule `libriichi`, which would collide inside one
  # package, so the initialiser is renamed here — one line, nothing else.
  local lib_rs="${dest}/libriichi/src/lib.rs"
  sed "s/^fn libriichi(py: Python/fn ${module}(py: Python/" "${lib_rs}" >"${lib_rs}.tmp"
  if cmp -s "${lib_rs}" "${lib_rs}.tmp"; then
    echo "could not rename the pymodule in ${lib_rs} — upstream changed?" >&2
    exit 1
  fi
  mv "${lib_rs}.tmp" "${lib_rs}"

  # maturin needs a project file (upstream ships none) and the pure-Python
  # facade next to the extension. python-source has to stay relative to the
  # pyproject, hence the copy instead of a path back into this repo.
  mkdir -p "${dest}/libriichi/python"
  cp -R "${ROOT}/python/libriichi" "${dest}/libriichi/python/libriichi"
  rm -rf "${dest}/libriichi/python/libriichi/__pycache__"

  cat >"${dest}/libriichi/pyproject.toml" <<TOML
[build-system]
requires = ["maturin>=1.9,<2.0"]
build-backend = "maturin"

[project]
# One distribution for both rule sets; the flavors only differ in the
# extension module inside it.
name = "libriichi"
requires-python = ">=3.11"
dynamic = ["version"]

[tool.maturin]
module-name = "libriichi.${module}"
python-source = "python"
TOML

  echo "==> building ${module}"
  (cd "${dest}/libriichi" && "${PYTHON}" -m maturin build --release --out "${ROOT}/dist/${flavor}")
}

for flavor in ${FLAVORS}; do
  build_one "${flavor}"
done

if [ "${TARGET}" = "both" ]; then
  echo
  echo "==> merging into one wheel"
  four="$(ls -1 "${ROOT}"/dist/4p/*.whl)"
  three="$(ls -1 "${ROOT}"/dist/3p/*.whl)"
  "${PYTHON}" "${HERE}/merge_wheels.py" --four "${four}" --three "${three}" -o "${ROOT}/dist"
fi

echo
echo "wheels:"
ls -1 "${ROOT}"/dist/*.whl 2>/dev/null || ls -1 "${ROOT}"/dist/*/*.whl
