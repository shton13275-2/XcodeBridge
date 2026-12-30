import importlib.util
from pathlib import Path
import tempfile
import unittest
from unittest.mock import Mock
ROOT=Path(__file__).resolve().parent
def load(file):
    spec=importlib.util.spec_from_file_location(Path(file).stem,ROOT/file)
    module=importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module
live=load("xb16/live.py")
verify=load("xb11/verify_results.py")


class LiveTests(unittest.TestCase):
    def test_two_revisions_reject_old_or_different_text(self):
        draft,pos=live.completion_input(live.SOURCE.read_text())
        changed=draft.replace("xb15Member",live.MEMBER)
        self.assertEqual(live.changed_document(draft,changed),changed)
        for bad in (draft,changed+" ",changed.replace(live.MEMBER,"wrong")):
            with self.assertRaises(ValueError):
                live.changed_document(draft,bad)
        self.assertEqual(live.completion_result([{"label":live.MEMBER}],pos,live.MEMBER),(1,live.MEMBER))
        self.assertEqual(live.completion_result([{"label":"xb15Member"}],pos,live.MEMBER),(1,None))

    def test_publish_and_wait(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d)
            editor=Mock()
            editor.poll.return_value=None
            live.publish(root,"changed.swift","abc")
            self.assertEqual(live.wait_file(root,"changed.swift",editor),"abc")
            self.assertFalse((root/"changed.swift.tmp").exists())
            editor.poll.return_value=2
            with self.assertRaises(RuntimeError):
                live.wait_file(root,"missing",editor)

    def test_verdict_requires_both_revisions_compile_and_execution(self):
        report={"status":"passed","revision1":{"count":2,"member":"xb15Member"},
                "revision2":{"count":1,"member":live.MEMBER},"lsp_shutdown":True,
                "compiler":{"exit_code":0},"edited_sha256":"0"*64,"macho_sha256":"1"*64,
                "runtime":{"exit_code":0,"timed_out":False,"stdout":"XB15_SWIFT_OK\n"},
                "editor_exit":0,"editor_stdout":"XB16_LIVE_EDIT_OK\nXB16_LIVE_BUILD_OK\n"}
        self.assertTrue(verify.passed("xb16-live",report))
        for bad in (dict(report,compiler={"exit_code":1}),dict(report,revision2=report["revision1"]),
                    dict(report,editor_exit=1),dict(report,runtime=dict(report["runtime"],stdout="wrong"))):
            self.assertFalse(verify.passed("xb16-live",bad))

    def test_xpc_requires_reply_not_dictionary_only(self):
        report={"status":"passed","exit_code":0,"timed_out":False,"marker_and_exit_passed":True,
                "stdout":"XB16_XPC_DICTIONARY_OK\nXB16_XPC_REPLY_OK\n"}
        self.assertTrue(verify.passed("xb16-xpc",report))
        self.assertFalse(verify.passed("xb16-xpc",dict(report,stdout="XB16_XPC_DICTIONARY_OK\n")))
