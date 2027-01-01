"""Request a real Swift member completion from the pinned Linux SourceKit-LSP."""
import hashlib
import json
from pathlib import Path
import queue
import subprocess
import sys
import tempfile
import threading
import time

SOURCE = Path(__file__).resolve().parents[1] / "xb15.swift"
MEMBER = "xb15Member"


def completion_input(source):
    before, after = source.split("sample." + MEMBER)
    prefix = before + "sample."
    # The fixture is ASCII, so the column is also its UTF-16 code-unit count.
    position = {"line": prefix.count("\n"), "character": len(prefix.split("\n")[-1])}
    return prefix + after, position


def completion_result(result, position, member=MEMBER):
    items = result.get("items") if isinstance(result, dict) else result
    if items is None:
        return 0, None
    if not isinstance(items, list):
        raise ValueError("invalid completion result")
    for item in items:
        if item.get("filterText", item.get("label")) != member:
            continue
        edit = item.get("textEdit")
        if edit is None:
            inserted = item.get("insertText", item.get("label"))
        else:
            if edit.get("range") != {"start": position, "end": position}:
                continue
            inserted = edit.get("newText")
        if inserted == member:
            return len(items), inserted
    return len(items), None


def read_messages(stream, messages):
    try:
        while True:
            headers = {}
            while True:
                line = stream.readline(8192)
                if not line:
                    raise EOFError("LSP stdout closed")
                if line == b"\r\n":
                    break
                key, value = line.decode("ascii").split(":", 1)
                headers[key.lower()] = value.strip()
            size = int(headers["content-length"])
            if not 0 < size <= 8 * 1024 * 1024:
                raise ValueError("invalid message size")
            messages.put(json.loads(stream.read(size)))
    except Exception as error:
        messages.put(error)


def session(process, directory, report):
    messages = queue.Queue()
    threading.Thread(target=read_messages, args=(process.stdout, messages), daemon=True).start()

    def send(method=None, params=None, **fields):
        obj = {"jsonrpc": "2.0", **fields}
        if method:
            obj.update(method=method, params=params)
        payload = json.dumps(obj).encode()
        process.stdin.write(f"Content-Length: {len(payload)}\r\n\r\n".encode() + payload)
        process.stdin.flush()

    def request(identifier, method, params):
        send(method, params, id=identifier)
        deadline = time.monotonic() + 30
        while time.monotonic() < deadline:
            try:
                item = messages.get(timeout=max(0, deadline - time.monotonic()))
            except queue.Empty:
                break
            if isinstance(item, Exception):
                raise item
            if "method" in item and "id" in item:
                send(id=item["id"], error={"code": -32601, "message": "Unsupported client request"})
            elif item.get("id") == identifier:
                if "error" in item:
                    raise RuntimeError(str(item["error"]))
                return item["result"]
        raise TimeoutError(method)

    source = SOURCE.read_bytes()
    report["source_sha256"] = hashlib.sha256(source).hexdigest()
    text, position = completion_input(source.decode("ascii"))
    path = directory / SOURCE.name
    path.write_text(text)
    document = {"uri": path.as_uri()}
    init = request(1, "initialize", {"processId": None, "rootUri": directory.as_uri(),
                                     "capabilities": {}})
    report["completion_advertised"] = isinstance(init["capabilities"].get("completionProvider"), dict)
    send("initialized", {})
    send("textDocument/didOpen", {"textDocument": {
        **document, "languageId": "swift", "version": 1, "text": text}})
    report["item_counts"] = []
    for attempt in range(3):
        if attempt:
            time.sleep(attempt)
        result = request(2 + attempt, "textDocument/completion", {
            "textDocument": document, "position": position, "context": {"triggerKind": 1}})
        count, inserted = completion_result(result, position)
        report["item_counts"].append(count)
        if inserted:
            report["completed_member"] = inserted
            break
    send("textDocument/didClose", {"textDocument": document})
    report["shutdown"] = request(5, "shutdown", None) is None
    send("exit")
    report["exit_code"] = process.wait(timeout=10)
    if (report["completion_advertised"] and report.get("completed_member") == MEMBER
            and report["shutdown"] and report["exit_code"] == 0):
        report["status"] = "passed"


def probe(executable):
    report = {"status": "failed"}
    with tempfile.TemporaryDirectory() as directory, tempfile.TemporaryFile() as errors:
        try:
            with subprocess.Popen([executable], cwd=directory, stdin=subprocess.PIPE,
                                  stdout=subprocess.PIPE, stderr=errors) as process:
                try:
                    session(process, Path(directory), report)
                finally:
                    if process.poll() is None:
                        process.kill()
                        process.wait()
        except Exception as error:
            report["error"] = repr(error)
        errors.seek(max(0, errors.tell() - 2048))
        report["stderr_tail"] = errors.read().decode(errors="replace")
    return report


if __name__ == "__main__":
    result = json.dumps(probe(sys.argv[1]), indent=2)
    Path(sys.argv[2]).write_text(result + "\n")
    print(result)
