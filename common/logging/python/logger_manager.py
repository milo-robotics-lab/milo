import logging
import queue
import sys
import threading

from dataclasses import dataclass
from logging.handlers import QueueHandler, QueueListener

from .log_config import (
    LogCode,
    LogConfigMap,
    LoggerConfig,
)


@dataclass
class LoggerEntry:
    logger: logging.Logger
    log_configs: LogConfigMap


class DroppingQueueHandler(QueueHandler):
    """Drop the oldest log when the queue is full."""

    def __init__(self, log_queue):
        super().__init__(log_queue)
        self.dropped_count = 0
        self._count_lock = threading.Lock()

    def enqueue(self, record):
        try:
            self.queue.put_nowait(record)
            return
        except queue.Full:
            pass

        try:
            self.queue.get_nowait()
            with self._count_lock:
                self.dropped_count += 1
        except queue.Empty:
            pass

        try:
            self.queue.put_nowait(record)
        except queue.Full:
            with self._count_lock:
                self.dropped_count += 1

    def get_dropped_count(self):
        with self._count_lock:
            return self.dropped_count


class DrainingQueueListener(QueueListener):
    """Drain queued logs before stopping."""

    def enqueue_sentinel(self):
        # Blocking is allowed during shutdown.
        self.queue.put(self._sentinel)

class MiloFormatter(logging.Formatter):
    def format(self, record):
        original_name = record.name

        try:
            if record.name.startswith("milo."):
                record.name = record.name[5:]

            return super().format(record)
        finally:
            record.name = original_name

class LoggerManager:
    def __init__(
        self,
        config: LoggerConfig | None = None,
    ):
        self._config = config or LoggerConfig()

        if self._config.queue_size <= 0:
            raise ValueError("Queue size must be positive")

        self._mutex = threading.RLock()
        self._loggers: dict[str, LoggerEntry] = {}
        self._closed = False

        # Shared asynchronous queue.
        self._queue = queue.Queue(
            maxsize=self._config.queue_size
        )

        self._handler = DroppingQueueHandler(
            self._queue
        )

        # Docker captures stdout.
        self._console = logging.StreamHandler(sys.stdout)

        formatter = MiloFormatter(
            self._config.pattern,
            datefmt="%Y-%m-%d %H:%M:%S",
        )
        self._console.setFormatter(formatter)

        self._listener = DrainingQueueListener(
            self._queue,
            self._console,
            respect_handler_level=True,
        )

        self._listener.start()

    def set_logger(
        self,
        name: str,
        log_configs: LogConfigMap | None = None,
    ) -> None:
        with self._mutex:
            if self._closed:
                raise RuntimeError(
                    "LoggerManager is closed"
                )

            if not isinstance(name, str) or not name:
                raise ValueError("Invalid logger name")

            if name in self._loggers:
                raise ValueError(
                    "Logger already registered"
                )

            logger = logging.getLogger(f"milo.{name}")

            # Prevent different managers from owning
            # the same logger simultaneously.
            if any(
                isinstance(h, DroppingQueueHandler)
                for h in logger.handlers
            ):
                raise RuntimeError(
                    "Logger is already managed"
                )

            logger.setLevel(self._config.level)
            logger.propagate = False
            logger.addHandler(self._handler)

            self._loggers[name] = LoggerEntry(
                logger=logger,
                log_configs=dict(log_configs or {}),
            )

    def get_logger_entry(
        self,
        name: str,
    ) -> LoggerEntry:
        with self._mutex:
            if self._closed:
                raise RuntimeError(
                    "LoggerManager is closed"
                )

            if name not in self._loggers:
                raise ValueError("Logger not found")

            return self._loggers[name]

    def get_logger(
        self,
        name: str,
    ) -> logging.Logger:
        return self.get_logger_entry(name).logger

    def report(
        self,
        name: str,
        code: LogCode,
        additional_message: str = "",
    ) -> None:
        entry = self.get_logger_entry(name)

        if code not in entry.log_configs:
            raise ValueError("Unknown log code")

        config = entry.log_configs[code]

        message = config.message

        if additional_message:
            message += f" {additional_message}"

        entry.logger.log(
            config.level,
            "%s: %s",
            code.name,
            message,
        )

    @property
    def dropped_count(self) -> int:
        return self._handler.get_dropped_count()

    def shutdown(self) -> None:
        with self._mutex:
            if self._closed:
                return

            self._closed = True

            for entry in self._loggers.values():
                logger = entry.logger
                logger.removeHandler(self._handler)

            self._loggers.clear()

        # Drain queue and stop worker thread.
        self._listener.stop()

        self._handler.close()
        self._console.close()
