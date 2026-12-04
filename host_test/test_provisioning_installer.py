import contextlib
import importlib.util
import io
import pathlib
import sys
import unittest
from unittest import mock

root = pathlib.Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("installer", root / "tools/install_provisioning_verifier.py")
installer = importlib.util.module_from_spec(spec)
spec.loader.exec_module(installer)


class FakeSerial:
    def __init__(self, **kwargs):
        self.sent = bytearray()

    def __enter__(self):
        return self

    def __exit__(self, *args):
        pass

    def reset_input_buffer(self):
        pass

    def write(self, data):
        self.sent.extend(data)

    def read(self, size):
        return b"OK reboot required\nesp> "


class InstallerTest(unittest.TestCase):
    def test_generated_verifier_is_sent_without_printing_secrets(self):
        password = "test-only-random-style-password"
        port = FakeSerial()
        output = io.StringIO()
        with mock.patch.object(sys, "argv", ["installer", "/dev/fake"]), \
             mock.patch.object(installer.serial, "Serial", return_value=port), \
             mock.patch.object(installer.getpass, "getpass", side_effect=[password, password]), \
             mock.patch.object(installer.time, "sleep"), contextlib.redirect_stdout(output):
            installer.main()
        self.assertTrue(port.sent.startswith(b"\nprov_set "))
        wire = bytes.fromhex(port.sent[len(b"\nprov_set "):].decode().strip())
        self.assertEqual(len(wire), 400)
        salt, verifier = wire[:16], wire[16:]
        n, g = installer.srp.get_ng(installer.srp.NG_3072)
        x = installer.srp.calculate_x(installer.srp._hash_map[installer.srp.SHA512], salt, "device", password)
        self.assertEqual(int.from_bytes(verifier, "big"), pow(g, x, n))
        self.assertNotIn(password, output.getvalue())
        self.assertNotIn(wire.hex(), output.getvalue())

    def test_mismatch_does_not_open_port(self):
        with mock.patch.object(sys, "argv", ["installer", "/dev/fake"]), \
             mock.patch.object(installer.serial, "Serial") as serial, \
             mock.patch.object(installer.getpass, "getpass", side_effect=["x" * 24, "y" * 24]):
            with self.assertRaises(SystemExit):
                installer.main()
        serial.assert_not_called()

    def test_insecure_prompt_does_not_open_port(self):
        with mock.patch.object(sys, "argv", ["installer", "/dev/fake"]), \
             mock.patch.object(installer.serial, "Serial") as serial, \
             mock.patch.object(installer.getpass, "getpass", side_effect=installer.getpass.GetPassWarning):
            with self.assertRaises(SystemExit):
                installer.main()
        serial.assert_not_called()


if __name__ == "__main__":
    unittest.main()
