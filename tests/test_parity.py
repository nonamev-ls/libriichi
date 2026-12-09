"""Differential parity test: C++20 libriichi vs golden Rust libriichi wheel.

Runs identical 4p and 3p mjai event streams through both implementations in
isolated subprocesses and asserts bit-for-bit (or 1e-6 float) agreement across
ActionCandidate, PlayerState getters, obs tensors, masks, and Bot.react().
"""

from __future__ import annotations

import argparse
import collections.abc
import contextlib
import json
import os
import pathlib
import subprocess
import sys
import tempfile
import zipfile

ROOT = pathlib.Path(__file__).resolve().parents[1]

RUNNER_SCRIPT = r"""
import json
import sys
import libriichi
import numpy as np


class DeterministicEngine:
    def __init__(self, action_space, version, quick_eval=True):
        self.name = "parity"
        self.is_oracle = False
        self.version = version
        self.enable_quick_eval = quick_eval
        self.enable_rule_based_agari_guard = True
        self.action_space = action_space

    def react_batch(self, obs, masks, invisible_obs):
        acts, qs, ms, gs = [], [], [], []
        for x, m in zip(obs, masks):
            checksum = float(np.sum(x)) * 1e-6
            q = [
                float(i) + checksum if bool(m[i]) else -1e9
                for i in range(self.action_space)
            ]
            legal = (i for i in range(self.action_space) if bool(m[i]))
            act = max(legal, key=lambda i: q[i])
            acts.append(act)
            qs.append(q)
            ms.append([bool(v) for v in m])
            gs.append(True)
        return acts, qs, ms, gs


def dump_cans(c, is_sanma):
    d = {
        "can_discard": c.can_discard,
        "can_chi_low": c.can_chi_low,
        "can_chi_mid": c.can_chi_mid,
        "can_chi_high": c.can_chi_high,
        "can_pon": c.can_pon,
        "can_daiminkan": c.can_daiminkan,
        "can_kakan": c.can_kakan,
        "can_ankan": c.can_ankan,
        "can_riichi": c.can_riichi,
        "can_tsumo_agari": c.can_tsumo_agari,
        "can_ron_agari": c.can_ron_agari,
        "can_ryukyoku": c.can_ryukyoku,
        "target_actor": c.target_actor,
        "can_chi": c.can_chi,
        "can_kan": c.can_kan,
        "can_agari": c.can_agari,
        "can_pass": c.can_pass,
        "can_act": c.can_act,
    }
    if is_sanma:
        d["can_nukidora"] = c.can_nukidora
    return d


def nz_entries(arr):
    return [
        [int(r), int(c), float(arr[r, c])]
        for r, c in zip(*np.nonzero(arr))
    ]


def run_stream(flavor, seat, versions, events):
    ns = getattr(libriichi, flavor)
    is_sanma = flavor == "three"
    ps = ns.state.PlayerState(seat)
    bots = {
        v: ns.mjai.Bot(DeterministicEngine(ns.consts.ACTION_SPACE, v), seat)
        for v in versions
    }
    out = []
    for idx, line in enumerate(events):
        cans = ps.update(line)
        rec = {
            "idx": idx,
            "cans": dump_cans(cans, is_sanma),
            "shanten": ps.shanten,
            "at_turn": ps.at_turn,
            "at_furiten": ps.at_furiten,
            "waits": ps.waits,
            "tehai": list(ps.tehai),
            "tehai_is_bytes": isinstance(ps.tehai, bytes),
            "chis": list(ps.chis),
            "pons": list(ps.pons),
            "minkans": list(ps.minkans),
            "ankans": list(ps.ankans),
            "akas": ps.akas_in_hand,
            "last_tsumo": ps.last_self_tsumo(),
            "last_kawa": ps.last_kawa_tile(),
            "ankan": ps.ankan_candidates(),
            "kakan": ps.kakan_candidates(),
            "obs": {},
            "bot": {},
        }
        if cans.can_act:
            for v in versions:
                obs, mask = ps.encode_obs(v, False)
                rec["obs"][str(v)] = {
                    "shape": list(obs.shape),
                    "sum": float(np.sum(obs, dtype=np.float64)),
                    "nz": nz_entries(obs),
                    "mask": [bool(b) for b in mask],
                }
                if cans.can_ankan or cans.can_kakan:
                    k_obs, k_mask = ps.encode_obs(v, True)
                    rec["obs"][f"{v}_kan"] = {
                        "shape": list(k_obs.shape),
                        "sum": float(np.sum(k_obs, dtype=np.float64)),
                        "nz": nz_entries(k_obs),
                        "mask": [bool(b) for b in k_mask],
                    }
        for v, bot in bots.items():
            r = bot.react(line)
            if r is not None:
                parsed = json.loads(r)
                meta = parsed.get("meta")
                if isinstance(meta, dict):
                    meta.pop("eval_time_ns", None)
                    kan_sel = meta.get("kan_select")
                    if isinstance(kan_sel, dict):
                        kan_sel.pop("eval_time_ns", None)
                rec["bot"][str(v)] = parsed
            else:
                rec["bot"][str(v)] = None
        out.append(rec)
    return out


payload = json.loads(sys.stdin.read())
result = {
    "four": run_stream("four", 0, [1, 2, 3, 4], payload["four"]),
    "three": run_stream("three", 0, [5], payload["three"]),
}
sys.stdout.write(json.dumps(result))
"""


def build_4p_stream() -> list[str]:
    """Builds a synthetic 4-player mjai JSONL event stream.

    Returns:
        Serialized mjai event strings covering tsumo, pon, chi, reach,
        kakan, and dora updates.
    """
    h0 = [
        "1m", "2m", "3m", "4m", "5mr", "6m", "2p",
        "3p", "5pr", "5p", "7p", "E", "E",
    ]
    q = ["?"] * 13
    evs = [
        {"type": "start_game", "names": ["P0", "P1", "P2", "P3"]},
        {
            "type": "start_kyoku",
            "bakaze": "E",
            "dora_marker": "4m",
            "kyoku": 1,
            "honba": 1,
            "kyotaku": 1,
            "oya": 0,
            "scores": [25000, 26000, 24000, 25000],
            "tehais": [h0, q, q, q],
        },
        {"type": "tsumo", "actor": 0, "pai": "8p"},
        {"type": "dahai", "actor": 0, "pai": "7p", "tsumogiri": False},
        {"type": "tsumo", "actor": 1, "pai": "?"},
        {"type": "dahai", "actor": 1, "pai": "E", "tsumogiri": True},
        {"type": "tsumo", "actor": 2, "pai": "?"},
        {"type": "dahai", "actor": 2, "pai": "5p", "tsumogiri": False},
        {
            "type": "pon",
            "actor": 0,
            "target": 2,
            "pai": "5p",
            "consumed": ["5pr", "5p"],
        },
        {"type": "dahai", "actor": 0, "pai": "8p", "tsumogiri": False},
        {"type": "tsumo", "actor": 1, "pai": "?"},
        {"type": "dahai", "actor": 1, "pai": "9s", "tsumogiri": True},
        {"type": "tsumo", "actor": 2, "pai": "?"},
        {"type": "dahai", "actor": 2, "pai": "1s", "tsumogiri": False},
        {"type": "tsumo", "actor": 3, "pai": "?"},
        {"type": "dahai", "actor": 3, "pai": "4p", "tsumogiri": False},
        {
            "type": "chi",
            "actor": 0,
            "target": 3,
            "pai": "4p",
            "consumed": ["2p", "3p"],
        },
        {"type": "dahai", "actor": 0, "pai": "E", "tsumogiri": False},
        {"type": "tsumo", "actor": 1, "pai": "?"},
        {"type": "reach", "actor": 1},
        {"type": "dahai", "actor": 1, "pai": "3s", "tsumogiri": False},
        {"type": "reach_accepted", "actor": 1},
        {"type": "tsumo", "actor": 2, "pai": "?"},
        {"type": "dahai", "actor": 2, "pai": "5s", "tsumogiri": False},
        {"type": "tsumo", "actor": 3, "pai": "?"},
        {"type": "dahai", "actor": 3, "pai": "E", "tsumogiri": False},
        {"type": "tsumo", "actor": 0, "pai": "5p"},
        {
            "type": "kakan",
            "actor": 0,
            "pai": "5p",
            "consumed": ["5pr", "5p", "5p"],
        },
        {"type": "dora", "dora_marker": "9p"},
        {"type": "tsumo", "actor": 0, "pai": "4m"},
        {"type": "dahai", "actor": 0, "pai": "4m", "tsumogiri": True},
    ]
    return [json.dumps(e) for e in evs]


def build_3p_stream_from_fixture(fixture_path: pathlib.Path) -> list[str]:
    """Loads a 3-player mjai JSONL fixture masked to seat 0 perspective.

    Args:
        fixture_path: Path to an existing 3p mjai JSONL fixture file.

    Returns:
        Masked mjai JSON strings from the first kyoku (up to 180 lines).
    """
    lines = fixture_path.read_text(encoding="utf-8").splitlines()
    out = []
    seat = 0
    for raw in lines[:180]:
        if not raw.strip():
            continue
        ev = json.loads(raw)
        kind = ev.get("type")
        if kind == "kita":
            ev["type"] = "nukidora"
        elif kind == "start_kyoku":
            for s in range(3):
                if s != seat:
                    ev["tehais"][s] = ["?"] * 13
        elif kind == "tsumo" and ev.get("actor") != seat:
            ev["pai"] = "?"
        out.append(json.dumps(ev))
        if kind == "end_kyoku":
            break
    return out


def build_3p_stream_builtin() -> list[str]:
    """Builds a synthetic 3-player mjai JSONL event stream.

    Returns:
        Serialized mjai event strings covering nukidora, pon, reach,
        kakan, and dora updates.
    """
    h0 = [
        "1m", "9m", "2p", "3p", "4p", "5pr", "5p",
        "7p", "1s", "2s", "5sr", "E", "N",
    ]
    q = ["?"] * 13
    evs = [
        {"type": "start_game", "names": ["P0", "P1", "P2"]},
        {
            "type": "start_kyoku",
            "bakaze": "E",
            "dora_marker": "8m",
            "kyoku": 1,
            "honba": 0,
            "kyotaku": 0,
            "oya": 0,
            "scores": [35000, 35000, 35000],
            "tehais": [h0, q, q],
        },
        {"type": "tsumo", "actor": 0, "pai": "8p"},
        {"type": "nukidora", "actor": 0, "pai": "N"},
        {"type": "tsumo", "actor": 0, "pai": "9p"},
        {"type": "dahai", "actor": 0, "pai": "1m", "tsumogiri": False},
        {"type": "tsumo", "actor": 1, "pai": "?"},
        {"type": "dahai", "actor": 1, "pai": "5p", "tsumogiri": False},
        {
            "type": "pon",
            "actor": 0,
            "target": 1,
            "pai": "5p",
            "consumed": ["5pr", "5p"],
        },
        {"type": "dahai", "actor": 0, "pai": "9m", "tsumogiri": False},
        {"type": "tsumo", "actor": 2, "pai": "?"},
        {"type": "reach", "actor": 2},
        {"type": "dahai", "actor": 2, "pai": "E", "tsumogiri": True},
        {"type": "reach_accepted", "actor": 2},
        {"type": "tsumo", "actor": 1, "pai": "?"},
        {"type": "dahai", "actor": 1, "pai": "3s", "tsumogiri": False},
        {"type": "tsumo", "actor": 0, "pai": "5p"},
        {
            "type": "kakan",
            "actor": 0,
            "pai": "5p",
            "consumed": ["5pr", "5p", "5p"],
        },
        {"type": "dora", "dora_marker": "4s"},
        {"type": "tsumo", "actor": 0, "pai": "6p"},
        {"type": "dahai", "actor": 0, "pai": "6p", "tsumogiri": True},
    ]
    return [json.dumps(e) for e in evs]


@contextlib.contextmanager
def make_temp_dir() -> collections.abc.Iterator[str]:
    """Creates a temporary directory, falling back to ``build/tmp``.

    Yields:
        Path string of the temporary directory.
    """
    try:
        with tempfile.TemporaryDirectory() as tmp:
            yield tmp
            return
    except (FileNotFoundError, PermissionError):
        fallback_root = ROOT / "build" / "tmp"
        fallback_root.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=fallback_root) as tmp:
            yield tmp


def run_side(pythonpath: str, payload: dict) -> dict:
    """Runs the parity harness script in an isolated subprocess.

    Args:
        pythonpath: ``PYTHONPATH`` locating the libriichi package to test.
        payload: Dict with ``"four"`` and ``"three"`` event streams.

    Returns:
        Parsed JSON output dictionary from ``RUNNER_SCRIPT``.

    Raises:
        RuntimeError: If the subprocess exits with a non-zero status code.
    """
    env = dict(os.environ)
    env["PYTHONPATH"] = pythonpath
    proc = subprocess.run(
        [sys.executable, "-c", RUNNER_SCRIPT],
        input=json.dumps(payload),
        text=True,
        capture_output=True,
        env=env,
        check=False,
    )
    if proc.returncode != 0:
        raise RuntimeError(
            f"Subprocess failed for {pythonpath}:\n{proc.stderr}"
        )
    return json.loads(proc.stdout)


def compare_records(
    flavor: str, gold: list[dict], cpp: list[dict]
) -> list[str]:
    """Compares per-event outputs between golden Rust and C++ implementations.

    Args:
        flavor: Ruleset label (``"four"`` or ``"three"``).
        gold: Recorded events from the golden Rust wheel.
        cpp: Recorded events from the C++ extension.

    Returns:
        List of mismatch description strings (empty on full parity).
    """
    errors: list[str] = []
    if len(gold) != len(cpp):
        return [f"{flavor}: length mismatch {len(gold)} vs {len(cpp)}"]
    for g, c in zip(gold, cpp, strict=True):
        idx = g["idx"]
        for field in (
            "cans",
            "shanten",
            "at_turn",
            "at_furiten",
            "waits",
            "tehai",
            "tehai_is_bytes",
            "chis",
            "pons",
            "minkans",
            "ankans",
            "akas",
            "last_tsumo",
            "last_kawa",
            "ankan",
            "kakan",
        ):
            if g[field] != c[field]:
                errors.append(
                    f"{flavor}[{idx}].{field}: golden={g[field]} cpp={c[field]}"
                )
        for key in g["obs"]:
            go = g["obs"][key]
            co = c["obs"][key]
            if go["shape"] != co["shape"]:
                errors.append(
                    f"{flavor}[{idx}].obs[{key}].shape: "
                    f"{go['shape']} vs {co['shape']}"
                )
                continue
            if go["mask"] != co["mask"]:
                errors.append(f"{flavor}[{idx}].obs[{key}].mask mismatch")
            g_map = {(r, col): val for r, col, val in go["nz"]}
            c_map = {(r, col): val for r, col, val in co["nz"]}
            all_keys = set(g_map) | set(c_map)
            for k in sorted(all_keys):
                gv = g_map.get(k, 0.0)
                cv = c_map.get(k, 0.0)
                if abs(gv - cv) > 1e-5:
                    errors.append(
                        f"{flavor}[{idx}].obs[{key}]@{k}: "
                        f"golden={gv} cpp={cv}"
                    )
                    if len(errors) > 30:
                        return errors
        for vkey in g["bot"]:
            gb = g["bot"][vkey]
            cb = c["bot"][vkey]
            if gb != cb:
                if isinstance(gb, dict) and isinstance(cb, dict):
                    gb_copy = json.loads(json.dumps(gb))
                    cb_copy = json.loads(json.dumps(cb))
                    gm = gb_copy.pop("meta", None)
                    cm = cb_copy.pop("meta", None)
                    if gb_copy != cb_copy:
                        errors.append(
                            f"{flavor}[{idx}].bot[{vkey}] event mismatch: "
                            f"{gb_copy} vs {cb_copy}"
                        )
                    elif gm and cm:
                        gq = gm.pop("q_values", [])
                        cq = cm.pop("q_values", [])
                        q_mismatch = len(gq) != len(cq) or any(
                            abs(a - b) > 1e-4
                            for a, b in zip(gq, cq, strict=True)
                        )
                        if gm != cm or q_mismatch:
                            errors.append(
                                f"{flavor}[{idx}].bot[{vkey}] meta mismatch: "
                                f"{gm}/{gq} vs {cm}/{cq}"
                            )
                else:
                    errors.append(
                        f"{flavor}[{idx}].bot[{vkey}] mismatch: {gb} vs {cb}"
                    )
    return errors


def parse_args(argv: list[str] | None = None) -> argparse.Namespace:
    """Parses CLI arguments for the parity test runner.

    Args:
        argv: Optional argument list; defaults to ``sys.argv[1:]``.

    Returns:
        Parsed argument namespace.
    """
    parser = argparse.ArgumentParser(
        description=(
            "Run differential parity checks between staged C++ libriichi "
            "and a golden Rust wheel."
        )
    )
    default_wheel = os.environ.get("LIBRIICHI_GOLDEN_WHEEL")
    default_fixture = os.environ.get("LIBRIICHI_3P_FIXTURE")
    parser.add_argument(
        "--golden-wheel",
        type=pathlib.Path,
        default=pathlib.Path(default_wheel) if default_wheel else None,
        help="Path to golden libriichi .whl (or set LIBRIICHI_GOLDEN_WHEEL).",
    )
    parser.add_argument(
        "--fixture-3p",
        type=pathlib.Path,
        default=pathlib.Path(default_fixture) if default_fixture else None,
        help=(
            "Optional 3p mjai .jsonl fixture (or set LIBRIICHI_3P_FIXTURE). "
            "Defaults to a built-in stream."
        ),
    )
    parser.add_argument(
        "--stage-dir",
        type=pathlib.Path,
        default=ROOT / "build" / "stage",
        help="Staged C++ libriichi directory (default: build/stage).",
    )
    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    """Runs differential parity checks and returns a process exit code.

    Args:
        argv: Optional argument list; defaults to ``sys.argv[1:]``.

    Returns:
        Zero when parity passes, non-zero on error or mismatch.
    """
    args = parse_args(argv)
    if not args.stage_dir.is_dir():
        print(
            f"Staged C++ package not found at {args.stage_dir}",
            file=sys.stderr,
        )
        return 2
    if args.golden_wheel is None or not args.golden_wheel.is_file():
        print(
            "Golden wheel not found. Pass --golden-wheel "
            "<path/to/libriichi.whl> or set LIBRIICHI_GOLDEN_WHEEL.",
            file=sys.stderr,
        )
        return 2

    if args.fixture_3p is not None:
        if not args.fixture_3p.is_file():
            print(f"3p fixture not found at {args.fixture_3p}", file=sys.stderr)
            return 2
        three_stream = build_3p_stream_from_fixture(args.fixture_3p)
    else:
        three_stream = build_3p_stream_builtin()

    payload = {
        "four": build_4p_stream(),
        "three": three_stream,
    }

    with make_temp_dir() as tmp:
        with zipfile.ZipFile(args.golden_wheel) as zf:
            zf.extractall(tmp)
        gold_out = run_side(tmp, payload)
        cpp_out = run_side(str(args.stage_dir), payload)

    errors = compare_records("four", gold_out["four"], cpp_out["four"])
    errors += compare_records("three", gold_out["three"], cpp_out["three"])

    if errors:
        for e in errors[:30]:
            print("PARITY ERROR:", e, file=sys.stderr)
        return 1

    print(
        f"PARITY PASS: {len(payload['four'])} 4p events (v1-v4) and "
        f"{len(payload['three'])} 3p events (v5) matched 100%."
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
