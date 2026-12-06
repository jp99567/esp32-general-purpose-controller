from controller_config.mqtt_client import ManagementProtocol, _reason_code_value, make_topics
from controller_config.settings import updated_history


class FakeTransport:
    def __init__(self):
        self.published = []
        self.subscribed = []

    def publish(self, topic, payload, qos, retain):
        self.published.append((topic, payload, qos, retain))

    def subscribe(self, topic, qos):
        self.subscribed.append((topic, qos))


def test_topics_qos_and_save_reply():
    topics = make_topics("home", "node")
    fake = FakeTransport()
    protocol = ManagementProtocol(topics, fake.publish, fake.subscribe)
    protocol.begin("save", b'{"version":1}')
    assert fake.subscribed == [(topics.config_result, 2)]
    protocol.subscription_granted(topics.config_result, 2)
    assert fake.published == [(topics.config_set, b'{"version":1}', 2, False)]
    assert protocol.message(topics.config_result, b'{"success":true,"reboot_required":true}')["success"]
    assert protocol.outcome == "Stored"


def test_read_shared_result_and_delayed_reply_are_safe():
    topics = make_topics("base", "station")
    fake = FakeTransport()
    protocol = ManagementProtocol(topics, fake.publish, fake.subscribe)
    protocol.begin("read")
    protocol.subscription_granted(topics.config, 2)
    protocol.subscription_granted(topics.config_result, 2)
    assert protocol.message(topics.config_result, b'{"success":false,"error":"no stored configuration"}')["success"] is False
    protocol.begin("read")
    protocol.subscription_granted(topics.config, 2)
    protocol.subscription_granted(topics.config_result, 2)
    assert protocol.message(topics.config, b'{"version":1,"scan_interval_ms":10,"pins":{}}')["version"] == 1
    assert protocol.message(topics.config, b'{}') is None
    protocol.begin("save", b"{}")
    protocol.timeout_or_disconnect()
    assert protocol.outcome == "Unknown"
    assert protocol.operation is None
    protocol.begin("read")
    assert protocol.operation == "read"


def test_reboot_is_explicit_and_retained_reply_ignored():
    topics = make_topics("base", "station")
    fake = FakeTransport()
    protocol = ManagementProtocol(topics, fake.publish, fake.subscribe)
    protocol.begin("reboot")
    protocol.subscription_granted(topics.response, 2)
    assert fake.published[-1] == (topics.request, b"reboot", 2, False)
    assert protocol.message(topics.response, b"OK", retained=True) is None
    assert protocol.message(topics.response, b"OK") == "OK"


def test_paho_reason_code_value_and_subscription_mid_are_supported():
    class ReasonCode:
        value = 2

    assert _reason_code_value(ReasonCode()) == 2
    assert _reason_code_value(2) == 2


def test_target_can_change_between_operations():
    node1 = make_topics("home", "node1")
    node2 = make_topics("home", "node2")
    fake = FakeTransport()
    protocol = ManagementProtocol(node1, fake.publish, fake.subscribe)

    protocol.begin("read")
    protocol.subscription_granted(node1.config, 2)
    protocol.subscription_granted(node1.config_result, 2)
    assert fake.published[-1][0] == node1.config_get
    assert protocol.message(node1.config, b'{"version":1}') == {"version": 1}

    protocol.set_topics(node2)
    protocol.begin("save", b'{"version":1}')
    protocol.subscription_granted(node2.config_result, 2)
    assert fake.published[-1][0] == node2.config_set


def test_history_is_unique_newest_first_and_limited():
    values = [f"item{i}" for i in range(10)]
    assert updated_history(values, "item5") == ["item5", "item0", "item1", "item2", "item3", "item4", "item6", "item7", "item8", "item9"]
    assert updated_history(values, "new") == ["new", *values[:-1]]
    assert updated_history(values, "  ") == values
