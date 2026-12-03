"""libriichi: the Riichi engine behind Mortal, for four players and sanma.

Both rule sets are compiled into this one distribution as two extension
modules, ``libriichi._four`` and ``libriichi._three``. They define the same
names but not the same numbers (``ACTION_SPACE`` 46 vs 44, ``obs_shape``
1012 vs 780), which is why they cannot be a single module and why each has
its own namespace here.

    >>> import libriichi
    >>> libriichi.four.ACTION_SPACE
    46
    >>> libriichi.three.ACTION_SPACE
    44

The four-player build is also aliased at the top level, so code written
against upstream Mortal — ``from libriichi.mjai import Bot``,
``from libriichi.consts import obs_shape`` — keeps working unchanged. Sanma
code has to say ``libriichi.three``; there is no sensible default between
the two rule sets, so nothing is guessed.
"""

import sys as _sys

from . import _four

#: Four-player engine: 46 actions, 136 tiles, chi allowed.
four = _four

try:  # pragma: no cover - absent only in single-flavor local builds
    from . import _three
except ImportError:  # a build.sh run that produced just the 4p wheel
    _three = None

#: Sanma engine: 44 actions (no chi, nuka-dora), 108 tiles.
three = _three

_SUBMODULES = ("consts", "state", "dataset", "arena", "stat", "mjai")


def _alias_four_player(namespace: object) -> None:
    """Re-publish the 4p extension as if it were the top-level package.

    Upstream Mortal imports ``libriichi.consts`` and ``libriichi.mjai``
    directly. Now that the extension lives one level down, both the
    attribute and the ``sys.modules`` entry have to point at the 4p build,
    or those imports fail with a confusing "no module named libriichi.consts".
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
    """Make ``import libriichi.<name>.mjai`` work.

    The extensions register their submodules under the name they were built
    with (``libriichi._four.mjai``). Callers should not have to know that
    underscore, so both the namespace itself and its submodules are also
    registered under the public name.
    """
    _sys.modules[f"{__name__}.{name}"] = namespace  # type: ignore[assignment]
    prefix = f"{__name__}.{name}"
    for submodule_name in _SUBMODULES:
        submodule = getattr(namespace, submodule_name, None)
        if submodule is not None:
            _sys.modules[f"{prefix}.{submodule_name}"] = submodule  # type: ignore[assignment]


_alias_four_player(_four)
_register_namespace("four", _four)
if _three is not None:
    _register_namespace("three", _three)

__all__ = ["four", "three", "__version__", "__profile__"]

__version__ = getattr(_four, "__version__", "0.0.0")
__profile__ = getattr(_four, "__profile__", "unknown")
