"""Run a live editor/SourceKit-LSP/compiler exchange in one private directory."""
import hashlib
import json
import os
from pathlib import Path
import queue
import shlex
import subprocess
import sys
import tempfile
import threading
import time

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "xb11/cross"))
sys.path.insert(0, str(HERE.parent.parent / "scripts"))
from xb15_lsp import SOURCE, completion_input, completion_result, read_messages
import xb11_swift_probe as guest

DARLING = "/opt/darling/bin/darling"
MEMBER = "xb16LiveMember"


def publish(root, name, value):
    temporary = root / (name + ".tmp")
    temporary.write_text(value, encoding="ascii")
    temporary.replace(root / name)


def wait_file(root, name, editor, timeout=35):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        path = root / name
        if path.is_file():
            if path.stat().st_size > 65536:
                raise ValueError("oversized editor message")
            return path.read_text(encoding="ascii")
        if editor.poll() is not None:
            raise RuntimeError(f"editor exited before {name}: {editor.returncode}")
        time.sleep(0.05)
    raise TimeoutError(name)


class LSP:
    def __init__(self, process):
        self.process = process
        self.messages = queue.Queue()
        self.identifier = 0
        threading.Thread(target=read_messages, args=(process.stdout,self.messages), daemon=True).start()

    def send(self, **fields):
        raw = json.dumps({"jsonrpc":"2.0", **fields}).encode()
        self.process.stdin.write(f"Content-Length: {len(raw)}\r\n\r\n".encode() + raw)
        self.process.stdin.flush()

    def request(self, method, params):
        self.identifier += 1
        self.send(id=self.identifier, method=method, params=params)
        deadline = time.monotonic() + 20
        while time.monotonic() < deadline:
            item = self.messages.get(timeout=max(0, deadline-time.monotonic()))
            if isinstance(item, Exception):
                raise item
            if "method" in item and "id" in item:
                self.send(id=item["id"], error={"code":-32601,"message":"Unsupported request"})
            elif item.get("id") == self.identifier:
                if "error" in item:
                    raise RuntimeError(item["error"])
                return item["result"]
        raise TimeoutError(method)


def revision2(source):
    return source.replace("xb15Member", MEMBER).replace("    let observed", "\n    let observed")


def changed_document(original, changed):
    expected = revision2(original)
    if changed != expected or changed == original:
        raise ValueError("unexpected document revision")
    return changed


def session(root, editor, lsp, report):
    source = SOURCE.read_text()
    draft, pos = completion_input(source)
    document = {"uri":(root / "initial.swift").as_uri()}
    opened = wait_file(root, "opened.swift", editor)
    if opened != draft:
        raise ValueError("editor did not open the draft")
    init = lsp.request("initialize", {"processId":None,"rootUri":root.as_uri(),"capabilities":{}})
    if not isinstance(init["capabilities"].get("completionProvider"), dict):
        raise RuntimeError("no completion provider")
    lsp.send(method="initialized",params={})
    lsp.send(method="textDocument/didOpen",params={"textDocument":{
        **document,"languageId":"swift","version":1,"text":opened}})
    def complete(member, position):
        attempts = report.setdefault("completion_attempts", {}).setdefault(member, [])
        for attempt in range(5):
            if attempt:
                time.sleep(1)
            response = lsp.request("textDocument/completion",{
                "textDocument":document,"position":position,"context":{"triggerKind":1}})
            items = response.get("items") if isinstance(response,dict) else response
            attempts.append([{"label":item.get("label"),"filterText":item.get("filterText"),
                              "textEdit":item.get("textEdit")} for item in (items or [])[:16]])
            count, value = completion_result(response,position,member)
            if value:
                return count,value
        raise RuntimeError(f"no completion for {member}")
    count, value = complete("xb15Member",pos)
    report["revision1"] = {"count":count,"member":value}
    publish(root,"opened.ok","ok")
    changed = changed_document(opened,wait_file(root,"changed.swift",editor))
    start = opened.index("xb15Member")
    before = opened[:start]
    cursor = {"line":before.count("\n"),"character":len(before.split("\n")[-1])}
    end = dict(cursor,character=cursor["character"]+len("xb15Member"))
    # Mirror the editor's saved revision to its document URI and send the
    # precise incremental edit advertised by SourceKit-LSP.
    publish(root,"initial.swift",changed)
    # SourceKit-LSP 6.3.3 reuses an active completion session at the same
    # document/position. The editor also inserts a newline, so request a
    # different completion position after applying both content changes.
    line = opened[:opened.index("    let observed")].count("\n")
    newline = {"line":line,"character":0}
    lsp.send(method="textDocument/didChange",params={
        "textDocument":{**document,"version":2},"contentChanges":[
            {"range":{"start":cursor,"end":end},"text":MEMBER},
            {"range":{"start":newline,"end":newline},"text":"\n"}]})
    pos2 = dict(pos,line=pos["line"]+1)
    report["positions"]=[pos,pos2]
    try:
        count,value = complete(MEMBER,pos2)
        report["revision2_transport"] = "didChange"
    except RuntimeError as error:
        if str(error) != f"no completion for {MEMBER}":
            raise
        # Recover from a stale document/completion session using a new URI.
        # Record the fallback explicitly; this is not proof of didChange support.
        lsp.send(method="textDocument/didClose",params={"textDocument":document})
        publish(root,"revision2.swift",changed)
        document = {"uri":(root / "revision2.swift").as_uri()}
        lsp.send(method="textDocument/didOpen",params={"textDocument":{
            **document,"languageId":"swift","version":1,"text":changed}})
        report["revision2_transport"] = "reopen_new_uri"
        count,value = complete(MEMBER,pos2)
    report["revision2"] = {"count":count,"member":value}
    publish(root,"completion.txt",value)
    edited = wait_file(root,"edited.swift",editor)
    expected = revision2(source)
    if edited != expected:
        raise ValueError("edited source mismatch")
    report["edited_sha256"] = hashlib.sha256(edited.encode("ascii")).hexdigest()
    lsp.send(method="textDocument/didClose",params={"textDocument":document})
    if lsp.request("shutdown",None) is not None:
        raise ValueError("invalid shutdown")
    lsp.send(method="exit")
    if lsp.process.wait(timeout=10) != 0:
        raise RuntimeError("language server exit failed")
    report["lsp_shutdown"] = True
    return edited


def probe(fixtures):
    report = {"status":"failed"}
    with tempfile.TemporaryDirectory(prefix="xb16-live-") as temp:
        root = Path(temp)
        try:
            bin_dir = Path(os.environ["XB_SWIFT_BIN"])
            draft,_ = completion_input(SOURCE.read_text())
            publish(root,"initial.swift",draft)
            binary = root / "editor"
            binary.write_bytes((fixtures / "xb16-live").read_bytes())
            binary.chmod(0o700)
            env = dict(os.environ,PATH=str(bin_dir)+":"+os.environ["PATH"])
            if os.environ.get("XB16_SWIFT_LIBS"):
                env["LD_LIBRARY_PATH"] = os.environ["XB16_SWIFT_LIBS"]
            with tempfile.TemporaryFile() as errors, tempfile.TemporaryFile() as stdout, tempfile.TemporaryFile() as stderr:
                with subprocess.Popen([DARLING,"shell","/bin/sh","-c",shlex.join(
                        ["/Volumes/SystemRoot"+str(binary),"/Volumes/SystemRoot"+str(root)])],stdout=stdout,stderr=stderr) as editor:
                    try:
                        with subprocess.Popen([str(bin_dir / "sourcekit-lsp")],cwd=root,env=env,
                                              stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=errors) as process:
                            try:
                                edited=session(root,editor,LSP(process),report)
                            finally:
                                if process.poll() is None:
                                    process.kill()
                                    process.wait()
                        output=root/"program"
                        build=subprocess.run(["bash",str(HERE.parent/"xb11/cross/compile-basic.sh"),
                                              str(root/"edited.swift"),str(output)],env=env,
                                             capture_output=True,text=True,timeout=150)
                        report["compiler"]={"exit_code":build.returncode,"stdout":build.stdout[-2000:],
                                            "stderr":build.stderr[-4000:]}
                        if build.returncode or not guest.macho_executable(output):
                            raise RuntimeError("host compile failed")
                        report["macho_sha256"]=hashlib.sha256(output.read_bytes()).hexdigest()
                        run=guest.command(DARLING,["/Volumes/SystemRoot"+str(output)])
                        report["runtime"]=run
                        if not guest.marker_passed(run,"XB15_SWIFT_OK"):
                            raise RuntimeError("compiled program failed")
                        publish(root,"build.ok","ok")
                        report["editor_exit"]=editor.wait(timeout=15)
                    finally:
                        if editor.poll() is None:
                            editor.kill()
                            editor.wait()
                        for file,key in ((stdout,"editor_stdout"),(stderr,"editor_stderr"),(errors,"lsp_stderr")):
                            file.seek(0)
                            report[key]=file.read(8192).decode(errors="replace")
            if report["editor_exit"]==0 and report["editor_stdout"].splitlines()==[
                    "XB16_LIVE_EDIT_OK","XB16_LIVE_BUILD_OK"]:
                report["status"]="passed"
        except Exception as error:
            report["error"]=repr(error)
    return report


if __name__ == "__main__":
    result=probe(Path(sys.argv[1]).resolve())
    rendered=json.dumps(result,indent=2)
    Path(sys.argv[2]).write_text(rendered+"\n")
    print(rendered)
