"""PySide6 desktop editor for the controller configuration."""

from __future__ import annotations

import json
from pathlib import Path

from PySide6.QtCore import QObject, QSettings, QThread, QTimer, Signal, Slot
from PySide6.QtGui import QClipboard
from PySide6.QtWidgets import (
    QApplication,
    QComboBox,
    QFileDialog,
    QFormLayout,
    QGridLayout,
    QGroupBox,
    QHBoxLayout,
    QLabel,
    QLineEdit,
    QMainWindow,
    QMessageBox,
    QPushButton,
    QPlainTextEdit,
    QSpinBox,
    QSplitter,
    QTableWidget,
    QTableWidgetItem,
    QVBoxLayout,
    QWidget,
)

from .board import PINS, Function, Pull, allowed_functions
from .config import Configuration, ParseError, PinConfig, parse_json, serialize
from .mqtt_client import PahoManagementWorker, make_topics
from .settings import HISTORY_LIMIT, updated_history

SETTINGS_ORGANIZATION = "jp99567"
SETTINGS_APPLICATION = "ESP32 Controller Configuration"
BROKER_HOST_HISTORY_KEY = "mqtt/broker_hosts"
STATION_HISTORY_KEY = "mqtt/stations"
BASE_PATH_HISTORY_KEY = "mqtt/base_paths"
CONFIG_READ_TIMEOUT_MS = 5_000


class MqttQtWorker(QObject):
    event = Signal(str, object)
    failed = Signal(str)

    def __init__(self, host: str, port: int, tls: bool, base: str, station: str,
                 username: str, password: str, ca_file: str):
        super().__init__()
        self.host = host
        self.worker = PahoManagementWorker(host, port, tls, make_topics(base, station), username, password, ca_file)
        self.worker.on_event = lambda kind, value: self.event.emit(kind, value)

    @Slot()
    def connect_broker(self) -> None:
        try:
            self.worker.connect()
        except Exception as exc:  # surfaced to the UI, never silently ignored
            self.failed.emit(str(exc))

    def _set_target(self, base: str, station: str) -> None:
        self.worker.set_topics(make_topics(base, station))

    @Slot(str, str)
    def read(self, base: str, station: str) -> None:
        try:
            self._set_target(base, station)
            self.worker.read()
        except Exception as exc:
            self.failed.emit(str(exc))

    @Slot(str, str, bytes)
    def save(self, base: str, station: str, payload: bytes) -> None:
        try:
            self._set_target(base, station)
            self.worker.save(payload)
        except Exception as exc:
            self.failed.emit(str(exc))

    @Slot(str, str)
    def reboot(self, base: str, station: str) -> None:
        try:
            self._set_target(base, station)
            self.worker.reboot()
        except Exception as exc:
            self.failed.emit(str(exc))

    @Slot()
    def timeout_operation(self) -> None:
        operation = self.worker.protocol.operation
        self.worker.protocol.timeout_or_disconnect()
        self.event.emit("timeout", operation)

    @Slot()
    def close(self) -> None:
        self.worker.close()


class ConfigWindow(QMainWindow):
    mqtt_read_request = Signal(str, str)
    mqtt_save_request = Signal(str, str, bytes)
    mqtt_reboot_request = Signal(str, str)
    mqtt_operation_timeout = Signal()

    def __init__(self) -> None:
        super().__init__()
        self.setWindowTitle("ESP32 Controller Configuration")
        self.resize(1200, 800)
        self.config = Configuration()
        self.current_label: str | None = None
        self.path: Path | None = None
        self.thread: QThread | None = None
        self.mqtt_worker: MqttQtWorker | None = None
        self.settings = QSettings(SETTINGS_ORGANIZATION, SETTINGS_APPLICATION)
        self.operation_timeout = QTimer(self)
        self.operation_timeout.setSingleShot(True)
        self.operation_timeout.setInterval(CONFIG_READ_TIMEOUT_MS)
        self.operation_timeout.timeout.connect(self._operation_timed_out)
        self._build_ui()
        self._refresh_all()

    def _build_ui(self) -> None:
        root = QWidget()
        main = QVBoxLayout(root)
        actions = QHBoxLayout()
        for text, callback in (("New", self.new_file), ("Open JSON", self.open_file),
                               ("Save JSON", self.save_file), ("Copy JSON", self.copy_json)):
            button = QPushButton(text)
            button.clicked.connect(callback)
            actions.addWidget(button)
        main.addLayout(actions)

        settings = QGroupBox("Configuration")
        form = QFormLayout(settings)
        self.scan = QSpinBox()
        self.scan.setRange(1, 2_147_483_640)
        self.scan.setValue(10)
        self.scan.valueChanged.connect(self._settings_changed)
        self.frequency = QSpinBox()
        self.frequency.setRange(1, 40_000_000)
        self.frequency.setValue(1000)
        self.frequency.valueChanged.connect(self._settings_changed)
        self.resolution = QSpinBox()
        self.resolution.setRange(1, 20)
        self.resolution.setValue(10)
        self.resolution.valueChanged.connect(self._settings_changed)
        form.addRow("Scan interval request (ms)", self.scan)
        form.addRow("Shared PWM frequency (Hz)", self.frequency)
        form.addRow("Shared PWM resolution (bits)", self.resolution)
        main.addWidget(settings)

        splitter = QSplitter()
        left = QWidget()
        left_layout = QVBoxLayout(left)
        self.table = QTableWidget(len(PINS), 4)
        self.table.setHorizontalHeaderLabels(("Pin", "Function", "Name", "Status"))
        self.table.setSelectionBehavior(QTableWidget.SelectRows)
        self.table.itemSelectionChanged.connect(self._select_pin)
        left_layout.addWidget(self.table)
        self.editor = QGroupBox("Selected pin")
        self.editor_layout = QFormLayout(self.editor)
        left_layout.addWidget(self.editor)
        splitter.addWidget(left)

        right = QWidget()
        right_layout = QVBoxLayout(right)
        self.preview = QPlainTextEdit()
        self.preview.setReadOnly(True)
        right_layout.addWidget(QLabel("Read-only effective JSON preview"))
        right_layout.addWidget(self.preview)
        self.mqtt_box = QGroupBox("MQTT management (optional)")
        mqtt = QGridLayout(self.mqtt_box)
        self.host = self._history_combo(BROKER_HOST_HISTORY_KEY)
        self.port = QSpinBox()
        self.port.setRange(1, 65535)
        self.port.setValue(1883)
        self.station = self._history_combo(STATION_HISTORY_KEY, "node")
        self.base_path = self._history_combo(BASE_PATH_HISTORY_KEY, "home")
        self.username = QLineEdit()
        self.password = QLineEdit()
        self.password.setEchoMode(QLineEdit.Password)
        self.ca_file = QLineEdit()
        self.tls = QComboBox()
        self.tls.addItems(("Plain MQTT", "TLS (certificate verified)"))
        fields = (("Broker host", self.host), ("Port", self.port), ("Station", self.station),
                  ("Base path", self.base_path), ("Username", self.username), ("Password", self.password),
                  ("CA file (TLS)", self.ca_file))
        for row, (label, widget) in enumerate(fields):
            mqtt.addWidget(QLabel(label), row, 0)
            mqtt.addWidget(widget, row, 1)
        mqtt.addWidget(self.tls, len(fields), 0, 1, 2)
        connect = QPushButton("Connect")
        connect.clicked.connect(self.connect_mqtt)
        read = QPushButton("Read stored config")
        read.clicked.connect(self.read_config)
        send = QPushButton("Send configuration")
        send.clicked.connect(self.send_config)
        reboot = QPushButton("Reboot controller")
        reboot.clicked.connect(self.reboot_controller)
        mqtt.addWidget(connect, len(fields) + 1, 0)
        mqtt.addWidget(read, len(fields) + 1, 1)
        mqtt.addWidget(send, len(fields) + 2, 0)
        mqtt.addWidget(reboot, len(fields) + 2, 1)
        right_layout.addWidget(self.mqtt_box)
        self.status = QLabel()
        right_layout.addWidget(self.status)
        splitter.addWidget(right)
        main.addWidget(splitter, 1)
        self.setCentralWidget(root)

    def _history_combo(self, key: str, default: str = "") -> QComboBox:
        combo = QComboBox()
        combo.setEditable(True)
        combo.setInsertPolicy(QComboBox.InsertPolicy.NoInsert)
        values = self._read_history(key)
        combo.addItems(values)
        if values:
            combo.setCurrentIndex(0)
        else:
            combo.setEditText(default)
        return combo

    def _read_history(self, key: str) -> list[str]:
        values = self.settings.value(key, [], type=list)
        if isinstance(values, str):
            values = [values]
        return [str(value) for value in values[:HISTORY_LIMIT] if str(value).strip()]

    def _remember(self, key: str, value: str, combo: QComboBox | None = None) -> None:
        values = updated_history(self._read_history(key), value)
        self.settings.setValue(key, values)
        self.settings.sync()
        if combo is not None:
            combo.blockSignals(True)
            combo.clear()
            combo.addItems(values)
            combo.setCurrentText(value)
            combo.blockSignals(False)

    def _settings_changed(self) -> None:
        self.config.scan_interval_ms = self.scan.value()
        self.config.frequency_hz = self.frequency.value()
        self.config.resolution_bits = self.resolution.value()
        self._refresh_all()

    def _refresh_all(self) -> None:
        self.table.blockSignals(True)
        for row, candidate in enumerate(PINS):
            self.table.setItem(row, 0, QTableWidgetItem(candidate.label))
            pin = self.config.pins.get(candidate.label)
            self.table.setItem(row, 1, QTableWidgetItem(pin.function.value if pin else "Unused"))
            self.table.setItem(row, 2, QTableWidgetItem(pin.name if pin else ""))
            self.table.setItem(row, 3, QTableWidgetItem("Configured" if pin else ""))
        self.table.blockSignals(False)
        self.preview.setPlainText(serialize(self.config, indent=2))
        if self.current_label is not None:
            self._select_pin()

    def _select_pin(self) -> None:
        rows = self.table.selectionModel().selectedRows()
        if not rows:
            return
        self.current_label = PINS[rows[0].row()].label
        self._render_editor()

    def _render_editor(self) -> None:
        while self.editor_layout.count():
            item = self.editor_layout.takeAt(0)
            if item.widget():
                item.widget().deleteLater()
        candidate = next(pin for pin in PINS if pin.label == self.current_label)
        current = self.config.pins.get(candidate.label)
        function = QComboBox()
        function.addItem("Unused", None)
        for value in allowed_functions(candidate):
            function.addItem(value.value, value)
        if current:
            function.setCurrentText(current.function.value)
        function.currentIndexChanged.connect(lambda _index: self._function_changed(candidate.label, function))
        self.editor_layout.addRow("Function", function)
        if not current:
            self.editor_layout.addRow(QLabel("Reserved pins show no assignable functions." if not allowed_functions(candidate) else "Choose a function."))
            return
        name = QLineEdit(current.name)
        name.editingFinished.connect(lambda: self._set_pin_name(candidate.label, name.text()))
        self.editor_layout.addRow("Logical name", name)
        if current.function is Function.ADC:
            self._add_spin("Median length", current.median_length or 5, 1, 255,
                           lambda value: self._update_pin(candidate.label, median_length=value))
            self._add_spin("Average length", current.average_length or 10, 1, 65535,
                           lambda value: self._update_pin(candidate.label, average_length=value))
            self._add_spin("Threshold", current.threshold, 0, 2_147_483_646,
                           lambda value: self._update_pin(candidate.label, threshold=value))
            attenuation = QComboBox()
            attenuation.addItems(("0db", "2.5db", "6db", "12db"))
            attenuation.setCurrentText(current.attenuation)
            attenuation.currentTextChanged.connect(lambda value: self._update_pin(candidate.label, attenuation=value))
            self.editor_layout.addRow("Attenuation", attenuation)
        elif current.function is Function.DIGITAL_INPUT:
            self._add_spin("Debounce scans", current.debounce_scans or 1, 1, 2_147_483_646,
                           lambda value: self._update_pin(candidate.label, debounce_scans=value))
            pull = QComboBox()
            pull.addItems(("none", "up", "down"))
            pull.setCurrentText(current.pull.value)
            pull.currentTextChanged.connect(lambda value: self._update_pin(candidate.label, pull=Pull(value)))
            self.editor_layout.addRow("Pull", pull)
        else:
            self._add_spin("Initial value", current.initial_value, 0,
                           1 if current.function is Function.DIGITAL_OUTPUT else (1 << self.config.resolution_bits) - 1,
                           lambda value: self._update_pin(candidate.label, initial_value=value))

    def _add_spin(self, label: str, value: int, minimum: int, maximum: int, callback) -> None:
        spin = QSpinBox()
        spin.setRange(minimum, maximum)
        spin.setValue(value)
        spin.valueChanged.connect(callback)
        self.editor_layout.addRow(label, spin)

    def _function_changed(self, label: str, combo: QComboBox) -> None:
        value = combo.currentData()
        if value is None:
            self.config.pins.pop(label, None)
        else:
            if not isinstance(value, Function):
                value = Function(value)
            candidate = next(pin for pin in PINS if pin.label == label)
            self.config.pins[label] = PinConfig(value, f"{label.lower()}_{value.value}")
            if value is Function.ADC:
                self.config.pins[label].median_length, self.config.pins[label].average_length = 5, 10
            elif value is Function.DIGITAL_INPUT:
                self.config.pins[label].debounce_scans = 1
        self._refresh_all()
        self._render_editor()

    def _set_pin_name(self, label: str, value: str) -> None:
        if label in self.config.pins:
            self.config.pins[label].name = value
            self._refresh_all()

    def _update_pin(self, label: str, **values) -> None:
        if label in self.config.pins:
            for key, value in values.items():
                setattr(self.config.pins[label], key, value)
            self._refresh_all()

    def new_file(self) -> None:
        self.config = Configuration()
        self.path = None
        self._refresh_all()

    def open_file(self) -> None:
        path, _ = QFileDialog.getOpenFileName(self, "Open JSON", "", "JSON files (*.json);;All files (*)")
        if not path:
            return
        try:
            loaded = parse_json(Path(path).read_bytes())
        except (OSError, ParseError) as exc:
            QMessageBox.warning(self, "Open failed", str(exc))
            return
        self.config, self.path = loaded, Path(path)
        self._refresh_all()
        self.status.setText("Loaded local configuration")

    def save_file(self) -> None:
        try:
            normalized = serialize(parse_json(serialize(self.config)))
        except ParseError as exc:
            QMessageBox.warning(self, "Save failed", str(exc))
            return
        path = self.path
        if path is None:
            name, _ = QFileDialog.getSaveFileName(self, "Save JSON", "", "JSON files (*.json)")
            if not name:
                return
            path = Path(name)
        try:
            path.write_text(normalized + "\n", encoding="utf-8")
            self.path = path
            self.status.setText(f"Saved {path}")
        except OSError as exc:
            QMessageBox.warning(self, "Save failed", str(exc))

    def copy_json(self) -> None:
        try:
            text = serialize(parse_json(serialize(self.config)), indent=2)
        except ParseError as exc:
            QMessageBox.warning(self, "Copy failed", str(exc))
            return
        QApplication.clipboard().setText(text, mode=QClipboard.Clipboard)
        self.status.setText("Copied effective JSON")

    def connect_mqtt(self) -> None:
        if self.mqtt_worker:
            return
        self.thread = QThread(self)
        self.mqtt_worker = MqttQtWorker(self.host.currentText(), self.port.value(), self.tls.currentIndex() == 1,
                                        self.base_path.currentText(), self.station.currentText(), self.username.text(),
                                        self.password.text(), self.ca_file.text())
        self.mqtt_worker.moveToThread(self.thread)
        self.mqtt_worker.event.connect(self._mqtt_event)
        self.mqtt_worker.failed.connect(self._mqtt_failed)
        self.mqtt_read_request.connect(self.mqtt_worker.read)
        self.mqtt_save_request.connect(self.mqtt_worker.save)
        self.mqtt_reboot_request.connect(self.mqtt_worker.reboot)
        self.mqtt_operation_timeout.connect(self.mqtt_worker.timeout_operation)
        self.thread.started.connect(self.mqtt_worker.connect_broker)
        self.thread.start()

    def read_config(self) -> None:
        if self.mqtt_worker:
            base, station = self.base_path.currentText(), self.station.currentText()
            try:
                make_topics(base, station)
            except ValueError as exc:
                self.status.setText(f"MQTT error: {exc}")
                return
            self._remember_operation_values(base, station)
            self.mqtt_box.setEnabled(False)
            self.operation_timeout.start()
            self.mqtt_read_request.emit(base, station)

    def send_config(self) -> None:
        if not self.mqtt_worker:
            return
        answer = QMessageBox.question(self, "Replace controller configuration",
                                      f"Send the full pin map to {self.station.currentText()}?")
        if answer == QMessageBox.Yes:
            try:
                base, station = self.base_path.currentText(), self.station.currentText()
                make_topics(base, station)
                payload = serialize(parse_json(serialize(self.config))).encode("utf-8")
                self._remember_operation_values(base, station)
                self.mqtt_box.setEnabled(False)
                self.operation_timeout.start()
                self.mqtt_save_request.emit(base, station, payload)
            except (ParseError, ValueError) as exc:
                QMessageBox.warning(self, "Send failed", str(exc))

    def reboot_controller(self) -> None:
        if self.mqtt_worker and QMessageBox.question(self, "Reboot controller",
                                                     f"Reboot {self.station.currentText()} now?") == QMessageBox.Yes:
            base, station = self.base_path.currentText(), self.station.currentText()
            try:
                make_topics(base, station)
            except ValueError as exc:
                self.status.setText(f"MQTT error: {exc}")
                return
            self._remember_operation_values(base, station)
            self.mqtt_box.setEnabled(False)
            self.operation_timeout.start()
            self.mqtt_reboot_request.emit(base, station)

    def _remember_operation_values(self, base: str, station: str) -> None:
        self._remember(BASE_PATH_HISTORY_KEY, base, self.base_path)
        self._remember(STATION_HISTORY_KEY, station, self.station)

    def _operation_timed_out(self) -> None:
        if self.mqtt_worker is not None:
            self.mqtt_operation_timeout.emit()

    def _mqtt_failed(self, error: str) -> None:
        self.operation_timeout.stop()
        self.mqtt_box.setEnabled(True)
        self.status.setText(f"MQTT error: {error}")

    def _mqtt_event(self, kind: str, value: object) -> None:
        if kind in ("result", "error", "disconnected", "timeout"):
            self.operation_timeout.stop()
            self.mqtt_box.setEnabled(True)
        if kind == "timeout":
            labels = {"read": "stored configuration", "save": "save confirmation", "reboot": "reboot response"}
            self.status.setText(
                f"MQTT error: timed out waiting for {labels.get(value, 'MQTT response')} (5 seconds)"
            )
            return
        if kind == "connected" and self.mqtt_worker is not None:
            self._remember(BROKER_HOST_HISTORY_KEY, self.mqtt_worker.host, self.host)
        if kind == "result" and isinstance(value, dict) and value.get("version") == 1:
            try:
                self.config = parse_json(json.dumps(value))
                self._refresh_all()
            except ParseError as exc:
                self.status.setText(f"Stored configuration invalid: {exc}")
        self.status.setText(f"{kind}: {value}")


def main() -> int:
    app = QApplication([])
    app.setOrganizationName(SETTINGS_ORGANIZATION)
    app.setApplicationName(SETTINGS_APPLICATION)
    window = ConfigWindow()
    window.show()
    return app.exec()
