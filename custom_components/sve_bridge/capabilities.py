"""Model-derived capability and display helpers for SVE Bridge."""
from __future__ import annotations

import re

_PHASE_TOKEN = re.compile(r"(?<![A-Z0-9])([1-3])(?:P|PH)(?![A-Z0-9])")
_PHASE_SUFFIX = re.compile(r"_l([1-9])$")

def phase_count_from_model(model: object) -> int | None:
    """Return the phase count encoded in the inverter model, if present."""
    if not isinstance(model, str) or not model:
        return None
    text = model.upper()
    match = _PHASE_TOKEN.search(text)
    if match is not None:
        return int(match.group(1))
    if "SINGLE-PHASE" in text or "SINGLE PHASE" in text:
        return 1
    if "THREE-PHASE" in text or "THREE PHASE" in text:
        return 3
    return None


def entity_phase(key: str) -> int | None:
    """Return the phase number for a key ending in _l1, _l2, _l3, etc."""
    match = _PHASE_SUFFIX.search(key)
    return int(match.group(1)) if match is not None else None