"""Supported unittest report for an actual native host contract executable."""
import json
import os
import subprocess
import unittest


class HostContract(unittest.TestCase):
    def test_host_contract(self):
        result = subprocess.run(json.loads(os.environ["TWX_RED_COMMAND"]),
                                capture_output=True, text=True, timeout=10)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
