from __future__ import annotations

from typing import Any, Protocol

import numpy as np
import numpy.typing as npt

__version__: str
__profile__: str


class _EngineProtocol(Protocol):
    name: str
    is_oracle: bool
    version: int
    enable_quick_eval: bool
    enable_rule_based_agari_guard: bool

    def react_batch(
        self,
        obs: list[npt.NDArray[np.float32]],
        masks: list[npt.NDArray[np.bool_]],
        invisible_obs: list[npt.NDArray[np.float32]] | None,
    ) -> tuple[
        list[int], list[list[float]], list[list[bool]], list[bool]
    ]: ...


class _Consts4P:
    MAX_VERSION: int
    ACTION_SPACE: int
    GRP_SIZE: int

    @staticmethod
    def obs_shape(version: int) -> tuple[int, int]: ...
    @staticmethod
    def oracle_obs_shape(version: int) -> tuple[int, int]: ...


class _Consts3P(_Consts4P):
    NUM_PLAYERS: int


class _ActionCandidate:
    @property
    def can_discard(self) -> bool: ...
    @property
    def can_chi_low(self) -> bool: ...
    @property
    def can_chi_mid(self) -> bool: ...
    @property
    def can_chi_high(self) -> bool: ...
    @property
    def can_pon(self) -> bool: ...
    @property
    def can_daiminkan(self) -> bool: ...
    @property
    def can_kakan(self) -> bool: ...
    @property
    def can_ankan(self) -> bool: ...
    @property
    def can_riichi(self) -> bool: ...
    @property
    def can_tsumo_agari(self) -> bool: ...
    @property
    def can_ron_agari(self) -> bool: ...
    @property
    def can_ryukyoku(self) -> bool: ...
    @property
    def target_actor(self) -> int: ...
    @property
    def can_chi(self) -> bool: ...
    @property
    def can_kan(self) -> bool: ...
    @property
    def can_agari(self) -> bool: ...
    @property
    def can_pass(self) -> bool: ...
    @property
    def can_act(self) -> bool: ...


class _ActionCandidate3P(_ActionCandidate):
    @property
    def can_nukidora(self) -> bool: ...


class _PlayerState:
    def __init__(self, player_id: int) -> None: ...
    def update(self, mjai_json: str) -> _ActionCandidate: ...
    def validate_reaction(self, mjai_json: str) -> None: ...
    def encode_obs(
        self, version: int, at_kan_select: bool
    ) -> tuple[npt.NDArray[np.float32], npt.NDArray[np.bool_]]: ...
    def brief_info(self) -> str: ...
    def last_self_tsumo(self) -> str | None: ...
    def last_kawa_tile(self) -> str | None: ...
    def ankan_candidates(self) -> list[str]: ...
    def kakan_candidates(self) -> list[str]: ...

    @property
    def player_id(self) -> int: ...
    @property
    def kyoku(self) -> int: ...
    @property
    def honba(self) -> int: ...
    @property
    def kyotaku(self) -> int: ...
    @property
    def is_oya(self) -> bool: ...
    @property
    def tehai(self) -> bytes: ...
    @property
    def akas_in_hand(self) -> list[bool]: ...
    @property
    def chis(self) -> bytes: ...
    @property
    def pons(self) -> bytes: ...
    @property
    def minkans(self) -> bytes: ...
    @property
    def ankans(self) -> bytes: ...
    @property
    def at_turn(self) -> int: ...
    @property
    def shanten(self) -> int: ...
    @property
    def waits(self) -> list[bool]: ...
    @property
    def last_cans(self) -> _ActionCandidate: ...
    @property
    def can_w_riichi(self) -> bool: ...
    @property
    def self_riichi_declared(self) -> bool: ...
    @property
    def self_riichi_accepted(self) -> bool: ...
    @property
    def at_furiten(self) -> bool: ...


class _Bot:
    def __init__(
        self, engine: _EngineProtocol | Any, player_id: int
    ) -> None: ...
    def react(self, line: str, /, *, can_act: bool = True) -> str | None: ...


class _StateMod4P:
    ActionCandidate: type[_ActionCandidate]
    PlayerState: type[_PlayerState]


class _StateMod3P:
    ActionCandidate: type[_ActionCandidate3P]
    PlayerState: type[_PlayerState]


class _MjaiMod:
    Bot: type[_Bot]


class _FourNamespace:
    consts: _Consts4P
    state: _StateMod4P
    mjai: _MjaiMod
    dataset: Any
    arena: Any
    stat: Any


class _ThreeNamespace:
    consts: _Consts3P
    state: _StateMod3P
    mjai: _MjaiMod
    dataset: Any
    arena: Any
    stat: Any


four: _FourNamespace
three: _ThreeNamespace

consts: _Consts4P
state: _StateMod4P
mjai: _MjaiMod
dataset: Any
arena: Any
stat: Any
