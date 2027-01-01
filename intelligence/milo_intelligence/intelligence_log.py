"""What this component logs, through MILO's shared Python LoggerManager.

Whoever starts the process makes one manager and hands it over:

    manager = LoggerManager()
    manager.set_logger(LOGGER_NAME, INTELLIGENCE_LOG_CONFIGS)
    tools = ToolRegistry(logger=manager)
    milo = Orchestrator(tools=tools, logger=manager, ...)
    ...
    manager.shutdown()
"""

from __future__ import annotations

import logging
import traceback
from enum import auto

from common.logging.python.log_config import LogCode, LogConfig, LogConfigMap
from common.logging.python.logger_manager import LoggerManager

LOGGER_NAME = "intelligence"


class IntelligenceInfo(LogCode):
    TurnCompleted = auto()
    EmergencyStopReleased = auto()


class IntelligenceWarning(LogCode):
    ToolTimedOut = auto()
    MotionInterrupted = auto()
    MotionRefused = auto()


class IntelligenceError(LogCode):
    ModelRequestFailed = auto()
    ToolFailed = auto()
    SpeechFailed = auto()


class IntelligenceCritical(LogCode):
    EmergencyStopActivated = auto()
    StopNotConfirmed = auto()


INTELLIGENCE_LOG_CONFIGS: LogConfigMap = {
    # INFO
    IntelligenceInfo.TurnCompleted: LogConfig(logging.INFO, "Conversation turn completed"),
    IntelligenceInfo.EmergencyStopReleased: LogConfig(logging.INFO, "Emergency Stop released"),
    # WARNING
    IntelligenceWarning.ToolTimedOut: LogConfig(logging.WARNING, "Tool timed out"),
    IntelligenceWarning.MotionInterrupted: LogConfig(
        logging.WARNING, "Movement interrupted by a stop"
    ),
    IntelligenceWarning.MotionRefused: LogConfig(
        logging.WARNING, "Movement refused during Emergency Stop"
    ),
    # ERROR
    IntelligenceError.ModelRequestFailed: LogConfig(logging.ERROR, "Language model request failed"),
    IntelligenceError.ToolFailed: LogConfig(logging.ERROR, "Tool failed"),
    IntelligenceError.SpeechFailed: LogConfig(logging.ERROR, "Could not speak a sentence"),
    # CRITICAL
    IntelligenceCritical.EmergencyStopActivated: LogConfig(
        logging.CRITICAL, "Emergency Stop activated"
    ),
    IntelligenceCritical.StopNotConfirmed: LogConfig(
        logging.CRITICAL, "Robot did not confirm a stop"
    ),
}


class SafeReporter:
    """LoggerManager.report() that never raises.

    Some of these messages are written just before the robot is told to stop,
    so a logging problem must not get in the way. Without a working manager the
    message goes to the plain Python logger of the same name.
    """

    def __init__(self, manager: LoggerManager | None) -> None:
        self._manager = manager

    def report(self, code: LogCode, details: str = "", error: BaseException | None = None) -> None:
        try:
            if error is not None:
                trace = "".join(traceback.format_exception(type(error), error, error.__traceback__))
                details = f"{details}\n{trace.rstrip()}"
            if self._manager is not None:
                self._manager.report(LOGGER_NAME, code, details)
                return
        except Exception:
            pass
        config = INTELLIGENCE_LOG_CONFIGS[code]
        logging.getLogger(f"milo.{LOGGER_NAME}").log(
            config.level, "%s: %s", code.name, f"{config.message} {details}".rstrip()
        )
