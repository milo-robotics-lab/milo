import logging
from dataclasses import dataclass
from enum import Enum
from typing import TypeAlias


class LogCode(Enum):
    """Base class for component log codes."""
    pass


@dataclass(frozen=True)
class LogConfig:
    level: int
    message: str


LogConfigMap: TypeAlias = dict[LogCode, LogConfig]