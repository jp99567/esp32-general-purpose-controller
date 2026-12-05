# ESP32 controller configuration tool

This Linux-first Python 3.11+ desktop application edits the firmware schema v1
configuration, validates and normalizes it offline, and optionally manages one
controller over MQTT 3.1.1. The model and serializer do not import Qt or Paho.

## Setup and launch

```sh
cd tools/configtool
python3.11 -m venv .venv
. .venv/bin/activate
python -m pip install -e '.[test]'
esp32-configtool
```

The broker host, station, base path, credentials, and optional CA file are
entered in the window. TLS uses certificate and hostname verification; the
password is kept in memory and is never part of a configuration export.

## Tests

```sh
cd tools/configtool
python -m pytest -q
```

Headless model and fake-transport tests need no broker or ESP32. The editor can
be launched with an unavailable broker: New, Open JSON, Save JSON, Copy JSON,
and the preview remain offline. Physical acceptance remains pending; use Read
stored config, Send configuration, read back with a fresh Read, and then invoke
Reboot controller explicitly. A successful save means the firmware confirmed
storage; activation is only demonstrated after the explicit reboot and an
observed device response.
