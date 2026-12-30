"""Offline checks for the XB15 evidence collected on disposable hosts."""
import hashlib
import importlib.util
import io
import json
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import Mock, patch

ROOT = Path(__file__).resolve().parent / "xb11"


def load(path):
    spec = importlib.util.spec_from_file_location(Path(path).stem, ROOT / path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


lsp = load("cross/xb15_lsp.py")
lldb = load("cross/xb15_lldb.py")
verify = load("verify_results.py")
NATIVE = """Breakpoint 1: where = xb15.elf`verify
Process 412 stopped
* thread #1, stop reason = breakpoint 1.1
(lldb) frame variable observed
(Int) observed = 42
(lldb) continue
XB15_SWIFT_OK
Process 412 exited with status = 0 (0x00000000)
"""
MACHO = """1 match found in /tmp/swift-xb15:
        Summary: swift-xb15`main
Breakpoint 1: where = swift-xb15`main, address = 0x0000000100000400
"""


class CompletionTests(unittest.TestCase):
    def test_completion_must_restore_the_fixture(self):
        text, position = lsp.completion_input(lsp.SOURCE.read_text())
        lines = text.splitlines(keepends=True)
        index = position["line"]
        col = position["character"]
        self.assertTrue(lines[index][:col].endswith("sample."))
        lines[index] = lines[index][:col] + "xb15Member" + lines[index][col:]
        self.assertEqual("".join(lines), lsp.SOURCE.read_text())
        item = {"label": "xb15Member"}
        self.assertEqual(lsp.completion_result([item], position), (1, "xb15Member"))
        edit = {"newText": "xb15Member", "range": {"start": position, "end": position}}
        self.assertTrue(lsp.completion_result({"items": [dict(item, textEdit=edit)]}, position)[1])
        for bad in (None, [], {"items": [{"label": "other"}]}, [dict(item, insertText="oops")],
                    [dict(item, textEdit=dict(edit, range={}))], [{"label": "xb15MemberExtra"}]):
            self.assertFalse(lsp.completion_result(bad, position)[1])

    def test_framed_session_checks_request_and_clean_exit(self):
        def reply(identifier, value):
            body = json.dumps({"jsonrpc": "2.0", "id": identifier, "result": value}).encode()
            return f"Content-Length: {len(body)}\r\n\r\n".encode() + body
        for code in (0, 1):
            process = Mock()
            process.stdout = io.BytesIO(reply(1, {"capabilities": {"completionProvider": {}}})
                                        + reply(2, {"items": [{"label": "xb15Member"}]})
                                        + reply(5, None))
            process.stdin = io.BytesIO()
            process.wait.return_value = code
            report = {"status": "failed"}
            with tempfile.TemporaryDirectory() as tmp:
                lsp.session(process, Path(tmp), report)
            self.assertEqual(report["status"], "passed" if code == 0 else "failed")
            frames = process.stdin.getvalue().split(b"Content-Length: ")[1:]
            requests = [json.loads(frame.split(b"\r\n\r\n")[1]) for frame in frames]
            self.assertEqual([r["method"] for r in requests],
                             ["initialize", "initialized", "textDocument/didOpen",
                              "textDocument/completion", "textDocument/didClose", "shutdown", "exit"])
            text, pos = lsp.completion_input(lsp.SOURCE.read_text())
            self.assertEqual(requests[2]["params"]["textDocument"]["text"], text)
            self.assertEqual(requests[3]["params"]["position"], pos)

    def test_missing_server_reports_failure(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(lsp.probe(str(Path(tmp) / "missing"))["status"], "failed")


class DebuggerTests(unittest.TestCase):
    def test_order_and_values_are_required(self):
        self.assertTrue(all(lldb.native_checks(NATIVE).values()))
        for bad in (NATIVE.replace("42", "41"), NATIVE.replace("status = 0", "status = 1"),
                    NATIVE.replace("XB15_SWIFT_OK", 'print("XB15_SWIFT_OK")'),
                    NATIVE.replace("breakpoint 1.1", "signal SIGSEGV"),
                    NATIVE.replace("XB15_SWIFT_OK", "") + "XB15_SWIFT_OK\n"):
            self.assertFalse(all(lldb.native_checks(bad).values()))

    def test_pending_breakpoint_cannot_pass(self):
        self.assertTrue(all(lldb.macho_checks(MACHO).values()))
        bad = MACHO.split("Breakpoint")[0] + "(lldb) breakpoint set -n main\nBreakpoint 1: pending."
        self.assertFalse(all(lldb.macho_checks(bad).values()))

    def test_nonzero_and_timeout_fail_even_with_output(self):
        with patch.object(lldb.subprocess, "run") as run:
            run.return_value = subprocess.CompletedProcess([], 1, NATIVE, "")
            self.assertEqual(lldb.run("lldb", "elf", [], lldb.native_checks)["status"], "failed")
            run.side_effect = subprocess.TimeoutExpired("lldb", 60, output=NATIVE)
            self.assertEqual(lldb.run("lldb", "elf", [], lldb.native_checks)["status"], "failed")


class IntegrationTests(unittest.TestCase):
    @patch("sys.stdout", new_callable=io.StringIO)
    def test_reports_require_two_runs_and_identical_inputs(self, _output):
        source = hashlib.sha256(lsp.SOURCE.read_bytes()).hexdigest()
        macho = hashlib.sha256(b"test fixture").hexdigest()
        success = {"status": "passed", "exit_code": 0}
        completion = dict(success, source_sha256=source, completed_member="xb15Member",
                          completion_advertised=True, shutdown=True, item_counts=[0, 1])
        debug = dict(source_sha256=source, macho_sha256=macho,
                     native_debug=dict(success, checks=lldb.native_checks(NATIVE)),
                     macho_static=dict(success, checks=lldb.macho_checks(MACHO)))
        runtime = dict(success, stdout="XB15_SWIFT_OK\n", macho_sha256=macho,
                       marker_and_exit_passed=True, timed_out=False)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            host = root / "host"
            host.mkdir()
            (host / "swift-xb15").write_bytes(b"test fixture")
            (host / "xb15-lsp.json").write_text(json.dumps(completion))
            (host / "xb15-lldb.json").write_text(json.dumps(debug))
            for system in ("linux", "wsl2"):
                results = root / f"xb11-{system}-observations"
                results.mkdir()
                (results / "xb15-runtime.json").write_text(json.dumps(runtime))
            self.assertEqual(verify.verify_xb15(root), 0)
            for bad in (dict(runtime, macho_sha256="other"), dict(runtime, timed_out=True),
                        dict(runtime, stdout="wrong"), dict(runtime, exit_code=1)):
                (results / "xb15-runtime.json").write_text(json.dumps(bad))
                self.assertEqual(verify.verify_xb15(root), 1)
            (results / "xb15-runtime.json").unlink()
            self.assertEqual(verify.verify_xb15(root), 1)
        for args in (("changed", macho, completion, debug),
                     (source, macho, dict(completion, item_counts=[0]), debug),
                     (source, macho, dict(completion, completed_member="other"), debug),
                     (source, macho, completion, dict(debug, macho_sha256="other"))):
            self.assertFalse(all(verify.xb15_checks(*args, runtime, runtime).values()))
