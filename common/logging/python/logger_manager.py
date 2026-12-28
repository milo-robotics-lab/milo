import logging
import queue
import sys

from logging.handlers import QueueHandler, QueueListener
from .log_config import LogCode, LogConfigMap


class DroppingQueueHandler(QueueHandler):
    """Never wait for queue capacity during logging."""

    def __init__(self, log_queue):
        super().__init__(log_queue)
        self.dropped_count = 0

    def enqueue(self, record):
        try:
            self.queue.put_nowait(record)
        except queue.Full:
            self.dropped_count += 1


class DrainingQueueListener(QueueListener):
    """Allow the queue to drain before shutdown."""

    def enqueue_sentinel(self):
        # Blocking is acceptable during shutdown.
        self.queue.put(self._sentinel)


class LoggerManager:
    def __init__(
        self,
        level: int = logging.INFO,
        queue_size: int = 8192,
    ):
        if queue_size <= 0:
            raise ValueError("queue_size must be positive")

        self._loggers: dict[str, logging.Logger] = {}
        self._configs: dict[str, LogConfigMap] = {}
        self._closed = False

        self._queue = queue.Queue(maxsize=queue_size)
        self._handler = DroppingQueueHandler(self._queue)

        self._console = logging.StreamHandler(sys.stdout)
        self._console.setFormatter(
            logging.Formatter(
                "[%(asctime)s] [%(name)s] "
                "[%(levelname)s] %(message)s"
            )
        )

        self._listener = DrainingQueueListener(
            self._queue,
            self._console,
            respect_handler_level=True,
        )

        self._root = logging.getLogger("milo")

        if self._root.handlers:
            raise RuntimeError(
                "MILO LoggerManager is already configured"
            )

        self._root.setLevel(level)
        self._root.propagate = False
        self._root.addHandler(self._handler)

        self._listener.start()

    def set_logger(
        self,
        name: str,
        log_configs: LogConfigMap | None = None,
    ) -> None:
        if self._closed:
            raise RuntimeError("LoggerManager is closed")

        if not name:
            raise ValueError("Invalid logger name")

        if name in self._loggers:
            raise ValueError("Logger already registered")

        logger = logging.getLogger(f"milo.{name}")
        logger.setLevel(logging.NOTSET)
        logger.propagate = True

        self._loggers[name] = logger
        self._configs[name] = dict(log_configs or {})

    def get_logger(self, name: str) -> logging.Logger:
        if self._closed:
            raise RuntimeError("LoggerManager is closed")

        if name not in self._loggers:
            raise ValueError("Logger not found")

        return self._loggers[name]

    def report(
        self,
        name: str,
        code: LogCode,
        additional_message: str = "",
    ) -> None:
        logger = self.get_logger(name)
        configs = self._configs[name]

        if code not in configs:
            raise ValueError("Unknown log code")

        config = configs[code]
        message = config.message

        if additional_message:
            message += f" {additional_message}"

        logger.log(
            config.level,
            "%s: %s",
            code.name,
            message,
        )

    @property
    def dropped_count(self) -> int:
        return self._handler.dropped_count

    def shutdown(self) -> None:
        if self._closed:
            return

        self._closed = True
        self._root.removeHandler(self._handler)

        # Drain queued logs before closing the stream.
        self._listener.stop()

        self._handler.close()
        self._console.close()
