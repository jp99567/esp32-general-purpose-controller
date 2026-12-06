"""Paho MQTT 3.1.1 management protocol and a Qt-friendly worker."""

from __future__ import annotations

import json
import re
import ssl
from dataclasses import dataclass
from typing import Any, Callable

try:
    import paho.mqtt.client as mqtt
except ImportError:  # pragma: no cover - package metadata installs it for runtime
    mqtt = None


def _reason_code_value(reason_code: Any) -> int:
    """Return the numeric value from Paho 2.x reason codes and older integers."""
    value = reason_code if isinstance(reason_code, int) else reason_code.value
    return int(value)


@dataclass(frozen=True)
class Topics:
    prefix: str
    config_get: str
    config: str
    config_set: str
    config_result: str
    request: str
    response: str


def make_topics(base_path: str, station: str) -> Topics:
    name = re.compile(r"^[A-Za-z0-9_-]{1,32}$")
    segments = base_path.split("/")
    if not base_path or len(base_path.encode()) > 128 or any(not name.fullmatch(segment) for segment in segments):
        raise ValueError("base path must contain 1..128 bytes of valid non-empty name segments")
    if not name.fullmatch(station):
        raise ValueError("station name must be 1..32 ASCII letters, digits, '_' or '-'")
    prefix = f"{base_path}/iodev/{station}/"
    return Topics(prefix, prefix + "config/get", prefix + "config", prefix + "config/set",
                  prefix + "config/result", prefix + "request", prefix + "response")


class ManagementProtocol:
    """Transport-independent operation state machine; transport methods are supplied by the caller."""

    def __init__(self, topics: Topics, publish: Callable[[str, bytes, int, bool], Any],
                 subscribe: Callable[[str, int], Any], timeout_seconds: float = 10.0):
        self.topics = topics
        self.publish = publish
        self.subscribe = subscribe
        self.timeout_seconds = timeout_seconds
        self.operation: str | None = None
        self.expected: str | None = None
        self.outcome = "Idle"
        self._pending_subscriptions: set[str] = set()
        self._payload = b""

    def set_topics(self, topics: Topics) -> None:
        if self.operation is not None:
            raise RuntimeError("cannot change MQTT target during an operation")
        self.topics = topics

    def begin(self, operation: str, payload: bytes = b"") -> None:
        if self.operation is not None:
            raise RuntimeError("an MQTT operation is already in flight")
        self.operation = operation
        self.outcome = "Waiting for broker"
        self._payload = payload
        if operation == "read":
            self.expected = self.topics.config
            self._subscribe_many((self.topics.config, self.topics.config_result))
        elif operation == "save":
            self.expected = self.topics.config_result
            self._subscribe_many((self.topics.config_result,))
        elif operation == "reboot":
            self.expected = self.topics.response
            self._subscribe_many((self.topics.response,))
        else:
            self.operation = None
            raise ValueError(f"unknown operation {operation}")

    def _subscribe_many(self, topics: tuple[str, ...]) -> None:
        self._pending_subscriptions = set(topics)
        for topic in topics:
            self.subscribe(topic, 2)

    def subscription_granted(self, topic: str, granted_qos: int) -> None:
        if granted_qos != 2:
            self.outcome = f"Subscription rejected for {topic}: QoS {granted_qos} granted"
            self.operation = None
            raise RuntimeError(self.outcome)
        self._pending_subscriptions.discard(topic)
        if not self._pending_subscriptions and self.operation is not None:
            if self.operation == "read":
                self.publish(self.topics.config_get, self._payload, 2, False)
            elif self.operation == "save":
                self.publish(self.topics.config_set, self._payload, 2, False)
            elif self.operation == "reboot":
                self.publish(self.topics.request, b"reboot", 2, False)
            self.outcome = "Waiting for controller"

    def message(self, topic: str, payload: bytes, retained: bool = False) -> dict[str, Any] | str | None:
        expected_topics = (self.topics.config, self.topics.config_result) if self.operation == "read" else (self.expected,)
        if self.operation is None or topic not in expected_topics or retained:
            return None
        if self.operation == "reboot":
            text = payload.decode("utf-8", "replace")
            self.outcome = "Controller acknowledged reboot" if text == "OK" else f"Controller rejected reboot: {text}"
            self.operation = None
            return text
        try:
            document = json.loads(payload.decode("utf-8"))
        except (UnicodeDecodeError, json.JSONDecodeError):
            self.outcome = "Unknown"
            return None
        if not isinstance(document, dict):
            return None
        if self.operation == "read":
            if topic == self.topics.config:
                self.outcome = "Stored on controller"
                self.operation = None
                return document
            self.outcome = "Read failed"
            self.operation = None
            return document
        self.outcome = "Stored" if document.get("success") else f"Save failed: {document.get('error', 'unknown error')}"
        self.operation = None
        return document

    def timeout_or_disconnect(self) -> None:
        if self.operation is not None:
            self.outcome = "Unknown"
            self.operation = None


class PahoManagementWorker:
    """Background Paho adapter. UI callers should connect its callbacks to Qt signals."""

    def __init__(self, host: str, port: int, tls: bool, topics: Topics,
                 username: str = "", password: str = "", ca_file: str = ""):
        if mqtt is None:
            raise RuntimeError("paho-mqtt is required")
        self.topics = topics
        self.client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, protocol=mqtt.MQTTv311)
        if username:
            self.client.username_pw_set(username, password)
        if tls:
            context = ssl.create_default_context(cafile=ca_file or None)
            self.client.tls_set_context(context)
            self.client.tls_insecure_set(False)
        self.host, self.port = host, port
        self.on_event: Callable[[str, Any], None] = lambda _kind, _value: None
        self._subscription_topics: dict[int, str] = {}
        self.protocol = ManagementProtocol(topics, self._publish, self._subscribe)
        self.client.on_connect = self._connected
        self.client.on_disconnect = self._disconnected
        self.client.on_message = self._message
        self.client.on_subscribe = self._subscribed

    def set_topics(self, topics: Topics) -> None:
        self.protocol.set_topics(topics)
        self.topics = topics

    def connect(self) -> None:
        self.client.connect(self.host, self.port)
        self.client.loop_start()

    def close(self) -> None:
        self.client.loop_stop()
        self.client.disconnect()

    def _connected(self, _client: Any, _userdata: Any, _flags: Any, reason_code: Any, _properties: Any = None) -> None:
        if _reason_code_value(reason_code) == 0:
            self.on_event("connected", reason_code)
        else:
            self.on_event("error", f"MQTT connection failed: {reason_code}")

    def _disconnected(self, _client: Any, _userdata: Any, _disconnect_flags: Any, reason_code: Any, _properties: Any = None) -> None:
        self.protocol.timeout_or_disconnect()
        self.on_event("disconnected", reason_code)

    def _publish(self, topic: str, payload: bytes, qos: int, retain: bool) -> Any:
        result = self.client.publish(topic, payload, qos=qos, retain=retain)
        if result.rc != mqtt.MQTT_ERR_SUCCESS:
            raise RuntimeError(f"publish failed: {result.rc}")
        return result

    def _subscribe(self, topic: str, qos: int) -> Any:
        result, mid = self.client.subscribe(topic, qos=qos)
        if result != mqtt.MQTT_ERR_SUCCESS:
            raise RuntimeError(f"subscribe failed: {result}")
        self._subscription_topics[mid] = topic
        return result, mid

    def _message(self, _client: Any, _userdata: Any, message: Any) -> None:
        result = self.protocol.message(message.topic, bytes(message.payload), bool(message.retain))
        if result is not None:
            self.on_event("result", result)

    def _subscribed(self, _client: Any, _userdata: Any, _mid: int, reason_codes: Any, _properties: Any = None) -> None:
        topic = self._subscription_topics.pop(_mid, None)
        if topic is None:
            self.on_event("error", f"subscription acknowledgment has unknown message id {_mid}")
            return
        for reason_code in reason_codes:
            if topic is not None:
                try:
                    self.protocol.subscription_granted(topic, _reason_code_value(reason_code))
                except RuntimeError as exc:
                    self.on_event("error", str(exc))
                except (AttributeError, TypeError, ValueError) as exc:
                    self.on_event("error", f"invalid subscription reason code: {exc}")

    def read(self) -> None:
        self.protocol.begin("read")

    def save(self, payload: bytes) -> None:
        self.protocol.begin("save", payload)

    def reboot(self) -> None:
        self.protocol.begin("reboot")
