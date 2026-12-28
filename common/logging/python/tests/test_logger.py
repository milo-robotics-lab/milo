import io
import logging
import queue
import re
import threading
import time
from concurrent.futures import ThreadPoolExecutor
from dataclasses import FrozenInstanceError
from enum import auto

import pytest

from common.logging.python.logger_manager import (
    LoggerManager,
    LoggerEntry,
    DroppingQueueHandler,
)
from common.logging.python.log_config import (
    LogCode,
    LogConfig,
    LoggerConfig,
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

    mgr = LoggerManager(
        LoggerConfig(
            level=logging.DEBUG,
            queue_size=8192,
        )
    )

    yield mgr, stream

    mgr.shutdown()


def make_record(message):
    return logging.LogRecord(
        "Test",
        logging.INFO,
        __file__,
        1,
        message,
        (),
        None,
    )


# ============================================================
# Logger Registration
# ============================================================

def test_register_logger(manager):
    mgr, _ = manager

    mgr.set_logger("Camera")
    logger = mgr.get_logger("Camera")

    assert isinstance(logger, logging.Logger)
    assert logger.name == "milo.Camera"


def test_duplicate_registration(manager):
    mgr, _ = manager

    mgr.set_logger("Camera")

    with pytest.raises(ValueError):
        mgr.set_logger("Camera")


@pytest.mark.parametrize("name", ["", None, 123])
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
    assert camera.name == "milo.Camera"
    assert yolo.name == "milo.YOLO"


# ============================================================
# LoggerEntry
# ============================================================

def test_get_logger_entry(manager):
    mgr, _ = manager

    configs = {
        CameraLog.Started: LogConfig(
            logging.INFO,
            "Camera started",
        )
    }

    mgr.set_logger("Camera", configs)

    entry = mgr.get_logger_entry("Camera")

    assert isinstance(entry, LoggerEntry)
    assert isinstance(entry.logger, logging.Logger)
    assert entry.logger is mgr.get_logger("Camera")
    assert entry.log_configs == configs


def test_logger_entry_without_config(manager):
    mgr, _ = manager

    mgr.set_logger("Camera")

    entry = mgr.get_logger_entry("Camera")

    assert isinstance(entry, LoggerEntry)
    assert entry.log_configs == {}


def test_logger_entry_keeps_config_copy(manager):
    mgr, _ = manager

    configs = {
        CameraLog.Started: LogConfig(
            logging.INFO,
            "Camera started",
        )
    }

    mgr.set_logger("Camera", configs)

    configs.clear()

    entry = mgr.get_logger_entry("Camera")

    assert CameraLog.Started in entry.log_configs


def test_logger_entry_same_instance(manager):
    mgr, _ = manager

    mgr.set_logger("Camera")

    first = mgr.get_logger_entry("Camera")
    second = mgr.get_logger_entry("Camera")

    assert first is second


def test_unknown_logger_entry(manager):
    mgr, _ = manager

    with pytest.raises(ValueError):
        mgr.get_logger_entry("Unknown")


def test_logger_entry_independence(manager):
    mgr, _ = manager

    mgr.set_logger(
        "Camera",
        {
            CameraLog.Started: LogConfig(
                logging.INFO,
                "Camera started",
            )
        },
    )

    mgr.set_logger(
        "YOLO",
        {
            YoloLog.Started: LogConfig(
                logging.DEBUG,
                "YOLO started",
            )
        },
    )

    camera = mgr.get_logger_entry("Camera")
    yolo = mgr.get_logger_entry("YOLO")

    assert camera is not yolo
    assert camera.logger is not yolo.logger
    assert camera.log_configs is not yolo.log_configs

    assert CameraLog.Started in camera.log_configs
    assert YoloLog.Started in yolo.log_configs


# ============================================================
# Normal Logging
# ============================================================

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

    assert re.search(
        r"\[\d{4}-\d{2}-\d{2} "
        r"\d{2}:\d{2}:\d{2}\.\d{3}\]",
        output,
    )

    assert "[Camera]" in output
    assert "[INFO]" in output
    assert "Camera started" in output


def test_log_level_filtering(monkeypatch):
    stream = io.StringIO()
    monkeypatch.setattr("sys.stdout", stream)

    mgr = LoggerManager(
        LoggerConfig(level=logging.WARNING)
    )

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


def test_formatted_arguments(manager):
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

def test_internal_name_and_display_name(manager):
    mgr, stream = manager

    mgr.set_logger("Camera")
    logger = mgr.get_logger("Camera")

    assert logger.name == "milo.Camera"

    logger.info("Camera initialized")
    mgr.shutdown()

    output = stream.getvalue()

    assert "[Camera]" in output
    assert "[milo.Camera]" not in output
    assert "Camera initialized" in output


# ============================================================
# LogCode and Report
# ============================================================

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
            )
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
                "Started",
            )
        },
    )

    with pytest.raises(ValueError):
        mgr.report("Camera", YoloLog.Started)


def test_report_additional_message(manager):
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


def test_normal_logging_without_code(manager):
    mgr, stream = manager

    mgr.set_logger("Camera")

    mgr.get_logger("Camera").error(
        "Unexpected camera failure"
    )

    mgr.shutdown()

    assert (
        "Unexpected camera failure"
        in stream.getvalue()
    )


def test_log_config_immutable():
    config = LogConfig(
        logging.ERROR,
        "Model loading failed",
    )

    with pytest.raises(FrozenInstanceError):
        config.message = "Modified"


# ============================================================
# Queue and Async Logging
# ============================================================

def test_invalid_queue_size():
    for size in (0, -1, -100):
        with pytest.raises(ValueError):
            LoggerManager(
                LoggerConfig(queue_size=size)
            )


def test_queue_full_drops_oldest():
    log_queue = queue.Queue(maxsize=1)
    handler = DroppingQueueHandler(log_queue)

    handler.emit(make_record("First"))
    handler.emit(make_record("Second"))

    assert log_queue.qsize() == 1
    assert handler.get_dropped_count() == 1

    record = log_queue.get_nowait()

    assert record.getMessage() == "Second"


def test_queue_full_is_nonblocking():
    log_queue = queue.Queue(maxsize=1)
    handler = DroppingQueueHandler(log_queue)

    log_queue.put_nowait(make_record("Old"))

    start = time.perf_counter()

    handler.emit(make_record("New"))

    elapsed = time.perf_counter() - start

    assert elapsed < 1.0
    assert handler.get_dropped_count() == 1

    assert (
        log_queue.get_nowait().getMessage() == "New"
    )


def test_queue_capacity():
    log_queue = queue.Queue(maxsize=3)
    handler = DroppingQueueHandler(log_queue)

    for i in range(10):
        handler.emit(make_record(f"Message {i}"))

    assert log_queue.qsize() == 3
    assert handler.get_dropped_count() == 7

    messages = [
        log_queue.get_nowait().getMessage()
        for _ in range(3)
    ]

    assert messages == [
        "Message 7",
        "Message 8",
        "Message 9",
    ]


def test_async_worker_running(manager):
    mgr, _ = manager

    worker = mgr._listener._thread

    assert worker is not None
    assert worker.is_alive()


def test_shutdown_drains_queue(manager):
    mgr, stream = manager

    mgr.set_logger("Camera")
    logger = mgr.get_logger("Camera")

    for i in range(100):
        logger.info("Message-ID:%d", i)

    mgr.shutdown()

    output = stream.getvalue()

    for i in range(100):
        assert f"Message-ID:{i}" in output

    assert mgr.dropped_count == 0


def test_shutdown_with_full_queue(monkeypatch):
    stream = io.StringIO()
    monkeypatch.setattr("sys.stdout", stream)

    mgr = LoggerManager(
        LoggerConfig(queue_size=1)
    )
    mgr.set_logger("Camera")

    entered = threading.Event()
    release = threading.Event()

    original_emit = mgr._console.emit

    def slow_emit(record):
        entered.set()
        release.wait(timeout=5)
        original_emit(record)

    monkeypatch.setattr(
        mgr._console,
        "emit",
        slow_emit,
    )

    logger = mgr.get_logger("Camera")

    try:
        logger.info("First")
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

    mgr = LoggerManager(
        LoggerConfig(queue_size=100)
    )

    mgr.set_logger("Camera")

    entered = threading.Event()
    release = threading.Event()

    original_emit = mgr._console.emit

    def slow_emit(record):
        entered.set()
        release.wait(timeout=5)
        original_emit(record)

    monkeypatch.setattr(
        mgr._console,
        "emit",
        slow_emit,
    )

    logger = mgr.get_logger("Camera")

    try:
        logger.info("Trigger slow output")
        assert entered.wait(timeout=2)

        start = time.perf_counter()

        for i in range(20):
            logger.info("Fast message %d", i)

        elapsed = time.perf_counter() - start

        assert elapsed < 1.0
    finally:
        release.set()
        mgr.shutdown()


# ============================================================
# Thread Safety
# ============================================================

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

    with ThreadPoolExecutor(
        max_workers=workers
    ) as executor:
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


def test_concurrent_components(manager):
    mgr, stream = manager

    names = [
        "Camera",
        "YOLO",
        "Motor",
        "Navigation",
    ]

    for name in names:
        mgr.set_logger(name)

    def worker(name):
        logger = mgr.get_logger(name)

        for i in range(50):
            logger.info(
                "%s event %d",
                name,
                i,
            )

    with ThreadPoolExecutor(
        max_workers=4
    ) as executor:
        list(executor.map(worker, names))

    mgr.shutdown()

    output = stream.getvalue()

    for name in names:
        assert f"[{name}]" in output

        for i in range(50):
            assert f"{name} event {i}" in output


def test_concurrent_registration(manager):
    mgr, _ = manager

    names = [f"Component-{i}" for i in range(50)]

    with ThreadPoolExecutor(
        max_workers=8
    ) as executor:
        list(executor.map(mgr.set_logger, names))

    for name in names:
        entry = mgr.get_logger_entry(name)

        assert isinstance(entry, LoggerEntry)
        assert entry.logger.name == f"milo.{name}"

    assert len(mgr._loggers) == len(names)


def test_concurrent_duplicate_registration(manager):
    mgr, _ = manager

    def register():
        try:
            mgr.set_logger("Camera")
            return True
        except ValueError:
            return False

    with ThreadPoolExecutor(
        max_workers=10
    ) as executor:
        results = list(executor.map(
            lambda _: register(),
            range(10),
        ))

    assert results.count(True) == 1
    assert results.count(False) == 9


# ============================================================
# Multiple Managers
# ============================================================

def test_multiple_managers_with_different_loggers(
    manager,
):
    first, _ = manager
    second = LoggerManager()

    try:
        first.set_logger("Camera")
        second.set_logger("YOLO")

        assert first.get_logger("Camera").name == "milo.Camera"
        assert second.get_logger("YOLO").name == "milo.YOLO"
    finally:
        second.shutdown()


def test_same_logger_cannot_have_two_managers(
    manager,
):
    first, _ = manager

    first.set_logger("Camera")

    second = LoggerManager()

    try:
        with pytest.raises(
            RuntimeError,
            match="already managed",
        ):
            second.set_logger("Camera")
    finally:
        second.shutdown()


def test_manager_reinitialization(monkeypatch):
    stream = io.StringIO()
    monkeypatch.setattr("sys.stdout", stream)

    first = LoggerManager()
    first.set_logger("Camera")
    first.shutdown()

    second = LoggerManager()

    try:
        second.set_logger("Camera")
        second.get_logger("Camera").info(
            "Second initialization"
        )
    finally:
        second.shutdown()

    assert (
        "Second initialization"
        in stream.getvalue()
    )


# ============================================================
# Shutdown and Cleanup
# ============================================================

def test_shutdown_is_idempotent(manager):
    mgr, _ = manager

    mgr.shutdown()
    mgr.shutdown()

    assert mgr._closed is True


def test_operations_after_shutdown(manager):
    mgr, _ = manager

    mgr.set_logger("Camera")
    mgr.shutdown()

    with pytest.raises(RuntimeError):
        mgr.set_logger("YOLO")

    with pytest.raises(RuntimeError):
        mgr.get_logger("Camera")

    with pytest.raises(RuntimeError):
        mgr.get_logger_entry("Camera")

    with pytest.raises(RuntimeError):
        mgr.report("Camera", CameraLog.Started)


def test_shutdown_stops_worker(manager):
    mgr, _ = manager

    worker = mgr._listener._thread

    assert worker.is_alive()

    mgr.shutdown()

    assert not worker.is_alive()


def test_shutdown_clears_entries(manager):
    mgr, _ = manager

    mgr.set_logger("Camera")
    mgr.set_logger("YOLO")

    assert len(mgr._loggers) == 2

    mgr.shutdown()

    assert len(mgr._loggers) == 0


def test_shutdown_removes_handler(manager):
    mgr, _ = manager

    mgr.set_logger("Camera")
    logger = mgr.get_logger("Camera")

    assert mgr._handler in logger.handlers

    mgr.shutdown()

    assert mgr._handler not in logger.handlers
    assert mgr._loggers == {}


def test_no_duplicate_handlers(manager):
    mgr, stream = manager

    mgr.set_logger("Camera")

    mgr.get_logger("Camera").info(
        "Unique message"
    )

    mgr.shutdown()

    assert (
        stream.getvalue().count("Unique message")
        == 1
    )


# ============================================================
# Docker stdout
# ============================================================

def test_stdout_output(manager):
    mgr, stream = manager

    mgr.set_logger("Camera")
    mgr.get_logger("Camera").info(
        "Docker stdout test"
    )

    mgr.shutdown()

    assert "Docker stdout test" in stream.getvalue()


def test_no_file_handler(manager):
    mgr, _ = manager

    assert not isinstance(
        mgr._console,
        logging.FileHandler,
    )

    assert not isinstance(
        mgr._handler,
        logging.FileHandler,
    )


def test_no_root_propagation(manager):
    mgr, _ = manager

    mgr.set_logger("Camera")

    logger = mgr.get_logger("Camera")

    assert logger.propagate is False
