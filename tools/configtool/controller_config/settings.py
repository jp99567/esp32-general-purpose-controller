"""Persistent UI settings helpers."""

from __future__ import annotations


HISTORY_LIMIT = 10


def updated_history(values: list[str], value: str, limit: int = HISTORY_LIMIT) -> list[str]:
    value = value.strip()
    if not value:
        return values[:limit]
    return [value, *(item for item in values if item != value)][:limit]
