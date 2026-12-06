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

The broker host, base path, and station are editable history fields. The
application stores up to 10 unique recent values for each using the platform's
standard Qt application settings. A broker host is stored only after a
successful connection; a base path and station are stored when used for a read,
send, or reboot action. TLS uses certificate and hostname verification; the
password is kept in memory and is never part of a configuration export.

Read, send, and reboot operations wait up to 5 seconds for their controller
response. The MQTT management controls are disabled during each wait; a
timeout shows an operation-specific error and re-enables the controls without
retrying automatically.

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
