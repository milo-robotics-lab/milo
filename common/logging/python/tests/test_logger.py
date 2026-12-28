import io
import logging
import queue
import threading
import time
from concurrent.futures import ThreadPoolExecutor
from enum import auto

import pytest

from common.logging.python.logger import (
    LoggerManager,
    DroppingQueueHandler,
)
from common.logging.python.log_config import (
    LogCode,
    LogConfig,
)


class CameraLog(LogCode):
    Started = auto()
    Failed = auto()


class YoloLog(LogCode):
    Started = auto()
    Failed = auto()


@pytest.fixture
def manager(monkeypatch):
    stream = io.StringIO()
    monkeypatch.setattr("sys.stdout", stream)

    instance = LoggerManager(
        level=logging.DEBUG,
        queue_size=8192,
    )

    yield instance, stream

    instance.shutdown()


def test_register_logger(manager):
    mgr, _ = manager

    mgr.set_logger("Camera")

    logger = mgr.get_logger("Camera")

    assert logger.name == "milo.Camera"
    assert isinstance(logger, logging.Logger)


def test_duplicate_registration(manager):
    mgr, _ = manager

    mgr.set_logger("Camera")

    with pytest.raises(ValueError):
        mgr.set_logger("Camera")


@pytest.mark.parametrize("name", ["", None])
def test_invalid_logger_name(manager, name):
    mgr, _ = manager

    with pytest.raises(ValueError):
        mgr.set_logger(name)


def test_unknown_logger(manager):
    mgr, _ = manager

    with pytest.raises(ValueError):
        mgr.get_logger("Unknown")


def test_multiple_loggers(manager):
    mgr, _ = manager

    mgr.set_logger("Camera")
    mgr.set_logger("YOLO")

    camera = mgr.get_logger("Camera")
    yolo = mgr.get_logger("YOLO")

    assert camera is not yolo
    assert camera.name != yolo.name


def test_normal_logging(manager):
    mgr, stream = manager

    mgr.set_logger("Camera")
    logger = mgr.get_logger("Camera")

    logger.debug("Debug message")
    logger.info("Info message")
    logger.warning("Warning message")
    logger.error("Error message")
    logger.critical("Critical message")

    mgr.shutdown()

    output = stream.getvalue()

    for message in (
        "Debug message",
        "Info message",
        "Warning message",
        "Error message",
        "Critical message",
    ):
        assert message in output


def test_log_format(manager):
    mgr, stream = manager

    mgr.set_logger("Camera")
    mgr.get_logger("Camera").info("Camera started")

    mgr.shutdown()

    output = stream.getvalue()

    assert "[milo.Camera]" in output
    assert "[INFO]" in output
    assert "Camera started" in output


def test_log_level_filtering(monkeypatch):
    stream = io.StringIO()
    monkeypatch.setattr("sys.stdout", stream)

    mgr = LoggerManager(level=logging.WARNING)

    try:
        mgr.set_logger("Camera")
        logger = mgr.get_logger("Camera")

        logger.debug("Hidden debug")
        logger.info("Hidden info")
        logger.warning("Visible warning")
        logger.error("Visible error")
    finally:
        mgr.shutdown()

    output = stream.getvalue()

    assert "Hidden debug" not in output
    assert "Hidden info" not in output
    assert "Visible warning" in output
    assert "Visible error" in output


def test_report_with_log_code(manager):
    mgr, stream = manager

    mgr.set_logger(
        "Camera",
        {
            CameraLog.Started: LogConfig(
                logging.INFO,
                "Camera initialized",
            ),
            CameraLog.Failed: LogConfig(
                logging.ERROR,
                "Camera initialization failed",
            ),
        },
    )

    mgr.report("Camera", CameraLog.Started)
    mgr.report(
        "Camera",
        CameraLog.Failed,
        "Device not found",
    )

    mgr.shutdown()

    output = stream.getvalue()

    assert "Started: Camera initialized" in output
    assert "Failed: Camera initialization failed" in output
    assert "Device not found" in output


def test_unknown_log_code(manager):
    mgr, _ = manager

    mgr.set_logger(
        "Camera",
        {
            CameraLog.Started: LogConfig(
                logging.INFO,
                "Started",
            ),
        },
    )

    with pytest.raises(ValueError):
        mgr.report("Camera", CameraLog.Failed)


def test_report_without_config(manager):
    mgr, _ = manager

    mgr.set_logger("Camera")

    with pytest.raises(ValueError):
        mgr.report("Camera", CameraLog.Started)


def test_enum_type_isolation(manager):
    mgr, _ = manager

    assert CameraLog.Started != YoloLog.Started

    mgr.set_logger(
        "Camera",
        {
            CameraLog.Started: LogConfig(
                logging.INFO,
                "Camera started",
            ),
        },
    )

    with pytest.raises(ValueError):
        mgr.report("Camera", YoloLog.Started)


def test_normal_log_without_code(manager):
    mgr, stream = manager

    mgr.set_logger("Camera")

    mgr.get_logger("Camera").error(
        "Unexpected camera failure"
    )

    mgr.shutdown()

    assert "Unexpected camera failure" in stream.getvalue()


def test_formatted_log_arguments(manager):
    mgr, stream = manager

    mgr.set_logger("Camera")

    mgr.get_logger("Camera").info(
        "Frame %d: %dx%d",
        12,
        640,
        480,
    )

    mgr.shutdown()

    assert "Frame 12: 640x480" in stream.getvalue()


def test_invalid_queue_size():
    for size in (0, -1, -100):
        with pytest.raises(ValueError):
            LoggerManager(queue_size=size)


def test_queue_full_drops_logs():
    log_queue = queue.Queue(maxsize=1)
    handler = DroppingQueueHandler(log_queue)

    first = logging.LogRecord(
        "test", logging.INFO, "", 1,
        "First message", (), None
    )
    second = logging.LogRecord(
        "test", logging.INFO, "", 1,
        "Second message", (), None
    )

    handler.emit(first)
    handler.emit(second)

    assert log_queue.qsize() == 1
    assert handler.dropped_count == 1

    record = log_queue.get_nowait()
    assert record.getMessage() == "First message"


def test_queue_full_is_nonblocking():
    log_queue = queue.Queue(maxsize=1)
    handler = DroppingQueueHandler(log_queue)

    log_queue.put_nowait("already full")

    record = logging.LogRecord(
        "test", logging.INFO, "", 1,
        "New message", (), None
    )

    start = time.perf_counter()

    handler.emit(record)

    elapsed = time.perf_counter() - start

    assert elapsed < 0.1
    assert handler.dropped_count == 1


def test_async_worker_running(manager):
    mgr, _ = manager

    assert mgr._listener._thread is not None
    assert mgr._listener._thread.is_alive()


def test_shutdown_drains_queue(manager):
    mgr, stream = manager

    mgr.set_logger("Camera")
    logger = mgr.get_logger("Camera")

    for i in range(100):
        logger.info("Message %d", i)

    mgr.shutdown()

    output = stream.getvalue()

    for i in range(100):
        assert f"Message {i}" in output


def test_shutdown_is_idempotent(manager):
    mgr, _ = manager

    mgr.shutdown()
    mgr.shutdown()

    assert mgr._closed is True


def test_operations_after_shutdown(manager):
    mgr, _ = manager

    mgr.shutdown()

    with pytest.raises(RuntimeError):
        mgr.set_logger("Camera")

    with pytest.raises(RuntimeError):
        mgr.get_logger("Camera")


def test_multiple_manager_rejected(manager):
    with pytest.raises(RuntimeError):
        LoggerManager()


def test_manager_reinitialization(monkeypatch):
    stream = io.StringIO()
    monkeypatch.setattr("sys.stdout", stream)

    first = LoggerManager()
    first.shutdown()

    second = LoggerManager()

    try:
        second.set_logger("Camera")
        second.get_logger("Camera").info(
            "Second initialization"
        )
    finally:
        second.shutdown()

    assert "Second initialization" in stream.getvalue()


def test_no_duplicate_handlers(manager):
    mgr, stream = manager

    mgr.set_logger("Camera")
    logger = mgr.get_logger("Camera")

    logger.info("Unique message")

    mgr.shutdown()

    assert stream.getvalue().count("Unique message") == 1


def test_concurrent_logging(manager):
    mgr, stream = manager

    mgr.set_logger("Camera")
    logger = mgr.get_logger("Camera")

    workers = 8
    messages_per_worker = 100

    def worker(worker_id):
        for i in range(messages_per_worker):
            logger.info(
                "Worker-%d-Message-%d",
                worker_id,
                i,
            )

    with ThreadPoolExecutor(max_workers=workers) as executor:
        list(executor.map(worker, range(workers)))

    mgr.shutdown()

    output = stream.getvalue()

    for worker_id in range(workers):
        for i in range(messages_per_worker):
            assert (
                f"Worker-{worker_id}-Message-{i}"
                in output
            )

    assert mgr.dropped_count == 0


def test_concurrent_component_logging(manager):
    mgr, stream = manager

    names = ["Camera", "YOLO", "Motor", "Navigation"]

    for name in names:
        mgr.set_logger(name)

    def worker(name):
        logger = mgr.get_logger(name)
        for i in range(50):
            logger.info("%s event %d", name, i)

    with ThreadPoolExecutor(max_workers=4) as executor:
        list(executor.map(worker, names))

    mgr.shutdown()

    output = stream.getvalue()

    for name in names:
        assert f"[milo.{name}]" in output
        for i in range(50):
            assert f"{name} event {i}" in output


def test_no_file_handler(manager):
    mgr, _ = manager

    handlers = [mgr._handler, mgr._console]

    assert not any(
        isinstance(h, logging.FileHandler)
        for h in handlers
    )


def test_stdout_output(manager):
    mgr, stream = manager

    mgr.set_logger("Camera")
    mgr.get_logger("Camera").info(
        "Docker stdout test"
    )

    mgr.shutdown()

    assert "Docker stdout test" in stream.getvalue()


def test_exception_logging(manager):
    mgr, stream = manager

    mgr.set_logger("Camera")
    logger = mgr.get_logger("Camera")

    try:
        raise RuntimeError("Camera disconnected")
    except RuntimeError:
        logger.exception("Camera failure")

    mgr.shutdown()

    output = stream.getvalue()

    assert "Camera failure" in output
    assert "RuntimeError" in output
    assert "Camera disconnected" in output


def test_log_code_config_is_immutable():
    config = LogConfig(
        logging.ERROR,
        "Model load failed",
    )

    with pytest.raises(AttributeError):
        config.message = "Modified"


def test_logger_does_not_propagate_to_root(manager):
    mgr, _ = manager

    mgr.set_logger("Camera")

    logger = mgr.get_logger("Camera")
    milo_root = logging.getLogger("milo")

    assert logger.propagate is True
    assert milo_root.propagate is False


def test_shutdown_stops_worker(manager):
    mgr, _ = manager

    worker = mgr._listener._thread

    assert worker.is_alive()

    mgr.shutdown()

    assert not worker.is_alive()


def test_shutdown_with_full_queue(monkeypatch):
    stream = io.StringIO()
    monkeypatch.setattr("sys.stdout", stream)

    mgr = LoggerManager(queue_size=1)
    mgr.set_logger("Camera")

    entered = threading.Event()
    release = threading.Event()

    original_emit = mgr._console.emit

    def slow_emit(record):
        entered.set()
        release.wait(timeout=5)
        original_emit(record)

    monkeypatch.setattr(mgr._console, "emit", slow_emit)

    logger = mgr.get_logger("Camera")

    logger.info("First")

    try:
        assert entered.wait(timeout=2)

        logger.info("Second")
        logger.info("Third")

        release.set()
        mgr.shutdown()

        assert mgr._closed is True
    finally:
        release.set()
        if not mgr._closed:
            mgr.shutdown()


def test_logging_does_not_wait_for_slow_output(
    monkeypatch,
):
    stream = io.StringIO()
    monkeypatch.setattr("sys.stdout", stream)

    mgr = LoggerManager(queue_size=100)
    mgr.set_logger("Camera")

    entered = threading.Event()
    release = threading.Event()

    original_emit = mgr._console.emit

    def slow_emit(record):
        entered.set()
        release.wait(timeout=5)
        original_emit(record)

    monkeypatch.setattr(mgr._console, "emit", slow_emit)

    logger = mgr.get_logger("Camera")

    try:
        logger.info("Trigger slow output")
        assert entered.wait(timeout=2)

        start = time.perf_counter()

        for i in range(20):
            logger.info("Fast message %d", i)

        elapsed = time.perf_counter() - start

        assert elapsed < 0.5
    finally:
        release.set()
        mgr.shutdown()


def test_log_code_additional_message(manager):
    mgr, stream = manager

    mgr.set_logger(
        "YOLO",
        {
            YoloLog.Failed: LogConfig(
                logging.ERROR,
                "Inference failed",
            )
        },
    )

    mgr.report(
        "YOLO",
        YoloLog.Failed,
        "frame_id=42",
    )

    mgr.shutdown()

    assert (
        "Failed: Inference failed frame_id=42"
        in stream.getvalue()
    )
