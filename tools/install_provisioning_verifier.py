#!/usr/bin/env python3
"""Install a Security 2 verifier over the non-echoing local console."""

import getpass
import importlib.util
import pathlib
import sys
import time
import warnings

import serial

ROOT = pathlib.Path(__file__).resolve().parents[1]
CLIENT = ROOT / "managed_components/espressif__network_provisioning/tool/esp_prov"
sys.path.insert(0, str(CLIENT))
spec = importlib.util.spec_from_file_location("pinned_srp6a", CLIENT / "security/srp6a.py")
srp = importlib.util.module_from_spec(spec)
spec.loader.exec_module(srp)


def main():
    if len(sys.argv) != 2:
        raise SystemExit("Usage: python tools/install_provisioning_verifier.py PORT")
    print("Use a unique, randomly generated device password held in a protected password manager.")
    with warnings.catch_warnings():
        warnings.simplefilter("error", getpass.GetPassWarning)
        try:
            password = getpass.getpass("Device provisioning password: ")
            confirmation = getpass.getpass("Confirm password: ")
        except getpass.GetPassWarning:
            raise SystemExit("Hidden input unavailable; nothing sent.") from None
    if len(password) < 20 or password != confirmation:
        raise SystemExit("Password too short or confirmation mismatch; nothing sent.")
    del confirmation
    while True:
        salt, verifier = srp.generate_salt_and_verifier("device", password, 16)
        if len(salt) == 16 and len(verifier) == 384:
            break
    del password
    port = serial.Serial(port=None, baudrate=115200, timeout=1, write_timeout=5)
    port.dtr = False
    port.rts = False
    port.port = sys.argv[1]
    with port:
        port.reset_input_buffer()
        port.write(b"\n")
        time.sleep(0.5)
        port.reset_input_buffer()
        command = b"prov_set " + (salt + verifier).hex().encode() + b"\n"
        for i in range(0, len(command), 32):
            port.write(command[i:i + 32])
            time.sleep(0.02)
        response = bytearray()
        deadline = time.monotonic() + 10
        while time.monotonic() < deadline and b"esp> " not in response:
            response.extend(port.read(128))
        if b"OK reboot required" not in response:
            raise SystemExit("Installation was not confirmed; inspect the device console without exposing input.")
    print("Verifier installed; reboot the device to start provisioning.")


if __name__ == "__main__":
    main()
