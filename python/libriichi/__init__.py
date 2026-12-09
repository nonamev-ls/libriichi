"""libriichi: the Riichi engine behind Mortal, for four players and sanma.

Both rule sets ship inside one unified C++20 extension (``libriichi._core``)
as two rule-parameterized namespaces, ``libriichi.four`` and
``libriichi.three``. They expose the same API with different rule constants
(``ACTION_SPACE`` 46 vs 44, ``obs_shape`` 1012x34 vs 780x34).

    >>> import libriichi
    >>> libriichi.four.consts.ACTION_SPACE
    46
    >>> libriichi.three.consts.ACTION_SPACE
    44

The four-player namespace is also aliased at the top level, so code written
against upstream Mortal — ``from libriichi.mjai import Bot``,
``from libriichi.consts import obs_shape`` — keeps working unchanged. Sanma code
must explicitly select ``libriichi.three``.
"""

from __future__ import annotations

import sys as _sys

from libriichi import _core

__version__ = _core.__version__
__profile__ = _core.__profile__
four = _core.four
three = _core.three

_SUBMODULES = ("consts", "state", "dataset", "arena", "stat", "mjai")


def _alias_four_player(namespace: object) -> None:
    """Re-publishes the 4p namespace as top-level attributes and submodules.

    Args:
        namespace: The four-player extension namespace module.
    """
    globals_ = globals()
    for name in dir(namespace):
        if not name.startswith("_"):
            globals_[name] = getattr(namespace, name)
    for name in _SUBMODULES:
        submodule = getattr(namespace, name, None)
        if submodule is not None:
            _sys.modules[f"{__name__}.{name}"] = submodule


def _register_namespace(name: str, namespace: object) -> None:
    """Registers ``libriichi.<name>`` and its submodules in ``sys.modules``.

    Args:
        name: Namespace attribute name (``"four"`` or ``"three"``).
        namespace: Extension namespace module to register.
    """
    prefix = f"{__name__}.{name}"
    _sys.modules[prefix] = namespace  # type: ignore[assignment]
    for submodule_name in _SUBMODULES:
        submodule = getattr(namespace, submodule_name, None)
        if submodule is not None:
            mod_name = f"{prefix}.{submodule_name}"
            _sys.modules[mod_name] = submodule  # type: ignore[assignment]


_alias_four_player(four)
_register_namespace("four", four)
_register_namespace("three", three)

__all__ = ["four", "three", "__version__", "__profile__"]
