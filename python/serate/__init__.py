# SPDX-License-Identifier: MIT
"""Sudoku Explainer 1.2.1.3 ratings via the bundled native library."""

import ctypes as _ct
import re as _re
import sys as _sys
from collections.abc import Iterable
from pathlib import Path as _Path
from typing import NamedTuple

__all__ = ["score", "rate_many", "trace", "Rating", "Trace", "Step",
           "InvalidPuzzle", "AmbiguousPuzzle", "RULES_VERSION"]
RULES_VERSION = "1.2.1.3"


class Rating(NamedTuple):
    rating: float
    pearl: float
    diamond: float


class Step(NamedTuple):
    rating: float
    placement: int
    chain_length: int
    sort_key: int
    eliminations: tuple[int, ...]


class Trace(NamedTuple):
    rating: float
    steps: tuple[Step, ...]


class InvalidPuzzle(ValueError):
    """The board is malformed or has no solution."""


class AmbiguousPuzzle(ValueError):
    """The board has multiple solutions."""


class _Rating(_ct.Structure):
    _fields_ = [(name, _ct.c_int) for name in Rating._fields]


_suffix = {"win32": ".dll", "darwin": ".dylib"}.get(_sys.platform, ".so")
_lib = _ct.CDLL(str(_Path(__file__).resolve().with_name("_serate" + _suffix)))
_puzzle = _ct.POINTER(_ct.c_uint8)
_ints = _ct.POINTER(_ct.c_int)
_lib.ser_score.argtypes = [_puzzle, _ct.c_int, _ct.POINTER(_Rating)]
_lib.ser_score.restype = _ct.c_int
_lib.ser_trace.argtypes = [_puzzle, _ints, _ct.c_int]
_lib.ser_trace.restype = _ct.c_int
for _fn in (_lib.ser_rate, _lib.ser_rate_unique):
    _fn.argtypes = [_puzzle, _ct.c_int, _ints]
    _fn.restype = None

_modes = {"full": 0, "pearl": ord("p"), "diamond": ord("d")}
_digits = bytes.maketrans(b".0123456789", bytes([0, *range(10)]))
_Board = _ct.c_uint8 * 81
_TRACE_CAPACITY = 6 * 729 + 1  # SER_TRACE_CAPACITY in serate.h


def _parse(board: str | bytes) -> bytes:
    if isinstance(board, str):
        if not _re.fullmatch(r"[.0-9]{81}", board):
            raise InvalidPuzzle("expected 81 digits or dots")
        return board.encode("ascii").translate(_digits)
    if isinstance(board, bytes):
        if len(board) != 81 or max(board) > 9:
            raise InvalidPuzzle("expected 81 numeric bytes in 0..9")
        return board
    raise TypeError("expected a puzzle string or numeric bytes")


def _checked(code: int) -> float:
    if code == -1:
        raise InvalidPuzzle("invalid grid or no solution")
    if code == -5:
        raise AmbiguousPuzzle("multiple solutions")
    if code == -6:
        raise MemoryError("native scorer allocation failed")
    if code < 0:
        raise RuntimeError(f"native scoring error {code}")
    return code / 10


def score(board: str | bytes, *, mode: str = "full") -> Rating:
    """Check uniqueness and return SER, pearl and diamond in decimal units."""
    if mode not in _modes:
        raise ValueError("mode must be 'full', 'pearl' or 'diamond'")
    result = _Rating()
    grid = _Board.from_buffer_copy(_parse(board))
    rating = _checked(_lib.ser_score(grid, _modes[mode], _ct.byref(result)))
    return Rating(rating, result.pearl / 10, result.diamond / 10)


def rate_many(boards: Iterable[str | bytes], *, assume_unique: bool = False) -> list[float]:
    """Return overall ratings in order. Skip uniqueness only for proven inputs."""
    if isinstance(boards, (str, bytes)):
        raise TypeError("pass an iterable of boards, or use score for a single board")
    if not isinstance(assume_unique, bool):
        raise TypeError("assume_unique must be a bool")
    data = bytearray()
    for i, board in enumerate(boards):
        try:
            data.extend(_parse(board))
        except (InvalidPuzzle, TypeError) as error:
            raise type(error)(f"board[{i}] {error}") from error
    count = len(data) // 81
    if not count:
        return []
    if count > 2**31 - 1:
        raise OverflowError("too many boards for one batch")
    ratings = (_ct.c_int * count)()
    grids = (_ct.c_uint8 * len(data)).from_buffer(data)
    run = _lib.ser_rate_unique if assume_unique else _lib.ser_rate
    run(grids, count, ratings)
    output = []
    for i, code in enumerate(ratings):
        try:
            output.append(_checked(code))
        except (InvalidPuzzle, AmbiguousPuzzle, RuntimeError) as error:
            raise type(error)(f"board[{i}] {error}") from error
    return output


def trace(board: str | bytes) -> Trace:
    """Return the full rating and ordered deductions using native candidate IDs."""
    grid = _Board.from_buffer_copy(_parse(board))
    buf = (_ct.c_int * _TRACE_CAPACITY)()
    rating = _checked(_lib.ser_trace(grid, buf, len(buf)))
    steps = []
    i = 0
    while buf[i]:
        value, placement, length, key, count = buf[i:i + 5]
        i += 5
        steps.append(Step(value / 10, placement, length, key, tuple(buf[i:i + count])))
        i += count
    return Trace(rating, tuple(steps))
