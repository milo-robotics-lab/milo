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


@dataclass(frozen=True)
class LoggerConfig:
    level: int = logging.DEBUG
    queue_size: int = 8192
    pattern: str = (
        "[%(asctime)s.%(msecs)03d] "
        "[%(name)s] [%(levelname)s] %(message)s"
    )
