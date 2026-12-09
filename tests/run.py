"""Exercise the real PAM conversation in isolated policies using synthetic input."""
import fcntl
import os
from pathlib import Path
import pty
import resource
import select
import shlex
import shutil
import signal
import struct
import subprocess
import termios
import time
import unittest

ROOT = Path(__file__).resolve().parents[1]
TEST = ROOT / "build/test"
TEST.mkdir(parents=True, exist_ok=True)
PAM = TEST / "pam.d"
PAM.mkdir(exist_ok=True)
MODULE = TEST / "pam_sp_test.so"
SECRET = b"sp-synthetic-pass-9"
PAM_FLAGS = shlex.split(subprocess.check_output(["pkg-config", "--cflags", "--libs", "pam"], text=True))
subprocess.run(["cc", "-std=c17", "-O2", "-Wall", "-Wextra", "-Werror", "-fPIC", "-shared", str(ROOT / "tests/pam_test.c"), "-o", str(MODULE), *PAM_FLAGS], check=True)
subprocess.run(["cc", "-std=c17", "-O2", "-Wall", "-Wextra", "-Werror", f'-DSP_TEST_PAM_DIR="{PAM}"', str(ROOT / "src/auth.c"), "-o", str(TEST / "sp-auth"), *PAM_FLAGS], check=True)
shutil.copy2(ROOT / "build/sp", TEST / "sp.next")
os.replace(TEST / "sp.next", TEST / "sp")


def policy(auth="", account=""):
    (PAM / "sp-test").write_text(f"auth required {MODULE} {auth}\naccount required {MODULE} {account}\n")


class Terminal:
    def __init__(self, locked=True, no_memlock=False, graphics=False):
        self.master, self.slave = pty.openpty()
        self.original = termios.tcgetattr(self.slave)
        fcntl.ioctl(self.slave, termios.TIOCSWINSZ, struct.pack("HHHH", 30, 90, 720, 480))
        self.output = bytearray()
        self.pending = bytearray()

        def setup():
            os.setsid()
            fcntl.ioctl(self.slave, termios.TIOCSCTTY, 0)
            if no_memlock:
                resource.setrlimit(resource.RLIMIT_MEMLOCK, (0, 0))

        env = {**os.environ, "TERM": "xterm-ghostty" if graphics else "linux", "TERM_PROGRAM": "ghostty" if graphics else ""}
        env.pop("TMUX", None)
        env.pop("STY", None)
        self.child = subprocess.Popen([str(TEST / "sp"), *([] if graphics else ["--no-images"]), *(["--lock"] if locked else [])], stdin=self.slave, stdout=self.slave, stderr=self.slave, env=env, preexec_fn=setup)

    def pump(self, duration=0.1):
        deadline = time.monotonic() + duration
        while time.monotonic() < deadline:
            if select.select([self.master], [], [], min(0.05, max(0, deadline - time.monotonic())))[0]:
                try:
                    data = os.read(self.master, 65536)
                except OSError:
                    break
                self.output.extend(data)
                self.pending.extend(data)

    def expect(self, value, timeout=8):
        deadline = time.monotonic() + timeout
        while value not in self.pending and time.monotonic() < deadline:
            self.pump(0.05)
        if value not in self.pending:
            raise AssertionError(f"missing {value!r}; terminal tail {bytes(self.output[-1600:])!r}")
        self.pending.clear()

    def type(self, data):
        os.write(self.master, data)

    def worker(self):
        children = Path(f"/proc/{self.child.pid}/task/{self.child.pid}/children").read_text().split()
        return int(children[0]) if children else None

    def close(self):
        if self.child.poll() is None:
            self.child.kill()
        self.child.wait(timeout=5)
        termios.tcsetattr(self.slave, termios.TCSANOW, self.original)
        os.close(self.master)
        os.close(self.slave)
        if SECRET in self.output:
            raise AssertionError("synthetic password leaked to terminal output")


class AuthenticationTests(unittest.TestCase):
    def setUp(self):
        policy()
        self.terminal = None

    def tearDown(self):
        if self.terminal:
            self.terminal.close()

    def open(self, **kwargs):
        self.terminal = Terminal(**kwargs)
        return self.terminal

    def test_graphics_transmits_avatar_and_clock_before_password_entry(self):
        terminal = self.open(graphics=True)
        terminal.expect(b"\x1b[?25h")
        self.assertIn(b"i=730001", terminal.output)
        self.assertIn(b"i=730002", terminal.output)
        self.assertIn("\U0010eeee".encode(), terminal.output)
        self.assertNotIn(b" Session ", terminal.output)

    def test_password_unlocks_only_after_pam_success(self):
        terminal = self.open()
        terminal.expect(b"\x1b[?25h")
        worker = terminal.worker()
        self.assertNotIn(b" Session ", terminal.output)
        terminal.type(SECRET + b"\r")
        terminal.expect(b" Session ")
        self.assertNotIn(SECRET, terminal.output)
        self.assertFalse(Path(f"/proc/{worker}").exists())
        terminal.type(b"q")
        self.assertEqual(terminal.child.wait(timeout=5), 0)
        self.assertEqual(termios.tcgetattr(terminal.slave), terminal.original)

    def test_failure_does_not_render_or_enable_picker_and_can_retry(self):
        terminal = self.open()
        terminal.expect(b"\x1b[?25h")
        terminal.type(b"wrong\r")
        terminal.expect(b"Incorrect password")
        self.assertNotIn(b" Session ", terminal.output)
        # Queued navigation cannot launch a session during the retry delay.
        terminal.type(b"\x1b[B\r")
        terminal.pump(2.5)
        terminal.pending.clear()
        terminal.type(SECRET + b"\r")
        terminal.expect(b" Session ")

    def test_signals_and_exit_keys_cannot_bypass_authentication(self):
        terminal = self.open()
        terminal.expect(b"\x1b[?25h")
        for number in (signal.SIGINT, signal.SIGTERM, signal.SIGQUIT, signal.SIGTSTP, signal.SIGUSR1, signal.SIGUSR2):
            terminal.child.send_signal(number)
        terminal.type(b"\x03\x04\x1b[Bq\x15")
        terminal.pump(0.3)
        self.assertIsNone(terminal.child.poll())
        self.assertNotIn(b" Session ", terminal.output)
        terminal.type(SECRET + b"\r")
        terminal.expect(b" Session ")

    def test_utf8_backspace_and_clear_input(self):
        terminal = self.open()
        terminal.expect(b"\x1b[?25h")
        terminal.type("åä".encode() + b"\x7f\x7f" + SECRET + b"\r")
        terminal.expect(b" Session ")

    def test_worker_crash_never_unlocks(self):
        policy("crash")
        terminal = self.open()
        terminal.expect(b"\x1b[?25h")
        terminal.type(SECRET + b"\r")
        terminal.expect(b"Authentication failed safely")
        self.assertNotIn(b" Session ", terminal.output)
        self.assertIsNone(terminal.child.poll())

    def test_expired_account_is_rejected_after_correct_password(self):
        policy(account="deny-account")
        terminal = self.open()
        terminal.expect(b"\x1b[?25h")
        terminal.type(SECRET + b"\r")
        terminal.expect(b"Incorrect password")
        self.assertNotIn(b" Session ", terminal.output)

    def test_pam_cannot_switch_the_authenticated_identity(self):
        policy("wrong-user")
        terminal = self.open()
        terminal.expect(b"\x1b[?25h")
        terminal.type(SECRET + b"\r")
        terminal.expect(b"Incorrect password")
        self.assertNotIn(b" Session ", terminal.output)

    def test_pam_maxtries_blocks_further_attempts(self):
        policy("maxtries")
        terminal = self.open()
        terminal.expect(b"\x1b[?25h")
        terminal.type(SECRET + b"\r")
        terminal.expect(b"Authentication blocked by PAM")
        terminal.type(SECRET + b"\r")
        terminal.pump(2.5)
        self.assertIsNone(terminal.worker())
        self.assertNotIn(b" Session ", terminal.output)

    def test_memory_lock_failure_is_closed(self):
        terminal = self.open(no_memlock=True)
        terminal.expect(b"Authentication unavailable")
        terminal.type(SECRET + b"\r")
        terminal.pump(0.2)
        self.assertNotIn(b" Session ", terminal.output)
        self.assertIsNone(terminal.child.poll())

    def test_worker_memory_is_locked_and_core_dumps_are_disabled(self):
        terminal = self.open()
        terminal.expect(b"\x1b[?25h")
        worker = terminal.worker()
        status = Path(f"/proc/{worker}/status").read_text()
        locked_kib = int(next(line.split()[1] for line in status.splitlines() if line.startswith("VmLck:")))
        self.assertGreater(locked_kib, 0)
        limits = Path(f"/proc/{worker}/limits").read_text()
        self.assertRegex(limits, r"Max core file size\s+0\s+0")
        with self.assertRaises(PermissionError):
            with open(f"/proc/{worker}/mem", "rb"):
                pass
        terminal.child.kill()
        terminal.child.wait(timeout=5)
        deadline = time.monotonic() + 3
        while Path(f"/proc/{worker}/stat").exists() and time.monotonic() < deadline:
            state = Path(f"/proc/{worker}/stat").read_text().split()[2]
            if state == "Z":
                break
            time.sleep(0.02)
        if Path(f"/proc/{worker}/stat").exists():
            self.assertEqual(Path(f"/proc/{worker}/stat").read_text().split()[2], "Z")

    def test_plain_picker_and_shell_return_restore_terminal(self):
        terminal = self.open(locked=False)
        terminal.expect(b" Session ")
        self.assertNotIn(b"Password", terminal.output)
        terminal.type(b"\r")
        terminal.expect(b"Hyprland requires tty2")
        terminal.type(b"\x1b[B\r")
        terminal.pump(0.3)
        terminal.type(b"exit 23\r")
        terminal.expect(b"Session exited with status 23")
        terminal.type(b"q")
        self.assertEqual(terminal.child.wait(timeout=5), 0)
        self.assertEqual(termios.tcgetattr(terminal.slave), terminal.original)

    def test_narrow_terminal_does_not_expose_picker_while_locked(self):
        terminal = self.open()
        terminal.expect(b"\x1b[?25h")
        fcntl.ioctl(terminal.slave, termios.TIOCSWINSZ, struct.pack("HHHH", 10, 30, 240, 160))
        terminal.child.send_signal(signal.SIGWINCH)
        terminal.expect(b"Enlarge terminal")
        terminal.type(b"q\r")
        terminal.pump(0.3)
        self.assertNotIn(b" Session ", terminal.output)


if __name__ == "__main__":
    unittest.main(verbosity=2)
