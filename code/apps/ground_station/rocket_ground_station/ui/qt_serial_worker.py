"""Compatibility Qt adapter for the raw serial transport."""

from PyQt5.QtCore import QObject, pyqtSignal

from rocket_ground_station.transport import (
    SerialEvent,
    SerialEventKind,
    SerialWorkerConfig,
)
from rocket_ground_station.transport import SerialWorker as TransportSerialWorker


class SerialWorker(QObject):
    """Preserve the legacy Qt API while delegating all I/O to transport."""

    data_received = pyqtSignal(bytes)
    status_changed = pyqtSignal(str)
    error_occurred = pyqtSignal(str)
    connected = pyqtSignal(str)
    disconnected = pyqtSignal(str)

    def __init__(self, port: str, baudrate: int = 115200, parent=None):
        super().__init__(parent)
        self.port = port
        self.baudrate = baudrate
        self._transport = TransportSerialWorker(
            SerialWorkerConfig(port=port, baudrate=baudrate),
            self._on_transport_event,
        )

    def start(self):
        self._transport.start()

    def write(self, data: bytes):
        return self._transport.write(data)

    def stop(self, timeout_s: float = 1.5):
        return self._transport.stop(timeout_s=timeout_s)

    def _on_transport_event(self, event: SerialEvent):
        if event.kind == SerialEventKind.BYTES_RECEIVED:
            self.data_received.emit(event.data)
        elif event.kind == SerialEventKind.CONNECTED:
            self.connected.emit(event.message)
            self.status_changed.emit(event.message)
        elif event.kind == SerialEventKind.DISCONNECTED:
            self.disconnected.emit(event.message)
            self.status_changed.emit(event.message)
        elif event.kind == SerialEventKind.ERROR:
            self.error_occurred.emit(event.message)
