"""Public Python API tests for the C++20 libriichi package."""

from __future__ import annotations

import importlib
import json
import unittest

import numpy as np

import libriichi


class FakeEngine:
    def __init__(
        self,
        action_space: int,
        version: int,
        *,
        quick_eval: bool = True,
        agari_guard: bool = False,
        forced_action: int | None = None,
    ) -> None:
        self.name = "fake"
        self.is_oracle = False
        self.version = version
        self.enable_quick_eval = quick_eval
        self.enable_rule_based_agari_guard = agari_guard
        self.action_space = action_space
        self.forced_action = forced_action
        self.calls = 0

    def react_batch(self, obs, masks, invisible_obs):
        self.calls += 1
        assert invisible_obs is None
        actions = []
        q_values = []
        masks_out = []
        is_greedy = []
        for x, m in zip(obs, masks, strict=True):
            assert x.dtype == np.float32
            assert m.dtype == np.bool_
            assert m.shape == (self.action_space,)
            q = [float(i) * 0.01 if bool(m[i]) else -100.0 for i in range(self.action_space)]
            if self.forced_action is not None:
                act = self.forced_action
            else:
                act = int(np.argmax(q))
            actions.append(act)
            q_values.append(q)
            masks_out.append([bool(v) for v in m])
            is_greedy.append(True)
        return actions, q_values, masks_out, is_greedy


class PublicApiTests(unittest.TestCase):
    def test_metadata_and_namespaces(self) -> None:
        self.assertEqual(libriichi.__version__, "0.1.0")
        self.assertIn(libriichi.__profile__, ("release", "debug"))
        self.assertIsNotNone(libriichi.four)
        self.assertIsNotNone(libriichi.three)

        # Submodule imports via importlib and from-import
        self.assertIs(importlib.import_module("libriichi.four.mjai"), libriichi.four.mjai)
        self.assertIs(importlib.import_module("libriichi.three.mjai"), libriichi.three.mjai)
        self.assertIs(importlib.import_module("libriichi.consts"), libriichi.four.consts)
        self.assertIs(importlib.import_module("libriichi.state"), libriichi.four.state)
        self.assertIs(importlib.import_module("libriichi.mjai"), libriichi.four.mjai)

    def test_consts(self) -> None:
        c4 = libriichi.four.consts
        self.assertEqual(c4.ACTION_SPACE, 46)
        self.assertEqual(c4.MAX_VERSION, 4)
        self.assertEqual(c4.GRP_SIZE, 7)
        self.assertEqual(c4.obs_shape(1), (938, 34))
        self.assertEqual(c4.obs_shape(2), (942, 34))
        self.assertEqual(c4.obs_shape(3), (934, 34))
        self.assertEqual(c4.obs_shape(4), (1012, 34))
        self.assertEqual(c4.oracle_obs_shape(4), (217, 34))

        c3 = libriichi.three.consts
        self.assertEqual(c3.ACTION_SPACE, 44)
        self.assertEqual(c3.MAX_VERSION, 5)
        self.assertEqual(c3.GRP_SIZE, 6)
        self.assertEqual(c3.NUM_PLAYERS, 3)
        self.assertEqual(c3.obs_shape(5), (780, 34))
        self.assertEqual(c3.oracle_obs_shape(5), (170, 34))

    def test_bot_signature_and_4p_react(self) -> None:
        eng = FakeEngine(46, 4)
        bot = libriichi.four.mjai.Bot(eng, 0)

        start_game = json.dumps({"type": "start_game", "names": ["A", "B", "C", "D"]})
        self.assertIsNone(bot.react(start_game))

        with self.assertRaises(TypeError):
            bot.react(line=start_game)  # type: ignore[call-arg]

        hand = ["5mr", "9m", "3p", "1s", "4s", "4s", "5sr", "6s", "6s", "7s", "E", "E", "P"]
        start_kyoku = json.dumps({
            "type": "start_kyoku",
            "bakaze": "E",
            "dora_marker": "2m",
            "kyoku": 1,
            "honba": 0,
            "kyotaku": 0,
            "oya": 0,
            "scores": [25000, 25000, 25000, 25000],
            "tehais": [hand, ["?"] * 13, ["?"] * 13, ["?"] * 13],
        })
        self.assertIsNone(bot.react(start_kyoku))

        tsumo = json.dumps({"type": "tsumo", "actor": 0, "pai": "C"})
        self.assertIsNone(bot.react(tsumo, can_act=False))

        bot2 = libriichi.mjai.Bot(eng, 0)
        bot2.react(start_game)
        bot2.react(start_kyoku)
        raw = bot2.react(tsumo)
        self.assertIsNotNone(raw)
        resp = json.loads(raw)
        self.assertEqual(resp["type"], "dahai")
        self.assertIn("meta", resp)
        self.assertIn("q_values", resp["meta"])
        self.assertIn("mask_bits", resp["meta"])

    def test_3p_nukidora(self) -> None:
        eng = FakeEngine(44, 5, forced_action=38)
        bot = libriichi.three.mjai.Bot(eng, 0)
        hand = ["1m", "9m", "1p", "2p", "3p", "5pr", "6p", "7p", "1s", "2s", "3s", "E", "N"]
        bot.react(json.dumps({"type": "start_game", "names": ["A", "B", "C"]}))
        bot.react(json.dumps({
            "type": "start_kyoku",
            "bakaze": "E",
            "dora_marker": "1s",
            "kyoku": 1,
            "honba": 0,
            "kyotaku": 0,
            "oya": 0,
            "scores": [35000, 35000, 35000],
            "tehais": [hand, ["?"] * 13, ["?"] * 13],
        }))
        raw = bot.react(json.dumps({"type": "tsumo", "actor": 0, "pai": "N"}))
        self.assertIsNotNone(raw)
        resp = json.loads(raw)
        self.assertEqual(resp["type"], "nukidora")
        self.assertEqual(resp["pai"], "N")

    def test_stub_modules_raise_not_implemented(self) -> None:
        with self.assertRaises(NotImplementedError):
            libriichi.stat.Stat()
        with self.assertRaises(NotImplementedError):
            libriichi.arena.OneVsThree()
        with self.assertRaises(NotImplementedError):
            libriichi.dataset.Grp()


if __name__ == "__main__":
    unittest.main()
