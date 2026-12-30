"""SDK-free host LSP protocol smoke test; no guest compatibility claim."""
import json
import pathlib
import queue
import subprocess
import sys
import tempfile
import threading

def probe(executable):
    messages = queue.Queue()
    with tempfile.TemporaryDirectory() as directory, tempfile.TemporaryFile() as errors:
        process = subprocess.Popen([executable], cwd=directory, stdin=subprocess.PIPE,
                                   stdout=subprocess.PIPE, stderr=errors)
        def read():
            try:
                while True:
                    headers = {}
                    while True:
                        line = process.stdout.readline()
                        if not line:
                            raise EOFError("LSP stdout closed")
                        if line == b"\r\n":
                            break
                        key, value = line.decode("ascii").split(":", 1)
                        headers[key.lower()] = value.strip()
                    size = int(headers["content-length"])
                    if not 0 < size <= 8 * 1024 * 1024:
                        raise ValueError("invalid message size")
                    messages.put(json.loads(process.stdout.read(size)))
            except Exception as error:
                messages.put(error)
        threading.Thread(target=read, daemon=True).start()
        def send(message):
            payload = json.dumps({"jsonrpc": "2.0", **message}).encode()
            process.stdin.write(f"Content-Length: {len(payload)}\r\n\r\n".encode() + payload)
            process.stdin.flush()
        def response(identifier):
            import time
            deadline = time.monotonic() + 30
            while True:
                item = messages.get(timeout=max(0, deadline - time.monotonic()))
                if isinstance(item, Exception):
                    raise item
                if "method" in item and "id" in item:
                    send({"id": item["id"], "error": {"code": -32601, "message": "Unsupported client request"}})
                elif item.get("id") == identifier:
                    if "error" in item:
                        raise RuntimeError(str(item["error"]))
                    return item["result"]
        try:
            send({"id": 1, "method": "initialize", "params": {
                "processId": None, "rootUri": pathlib.Path(directory).as_uri(),
                "capabilities": {}}})
            capabilities = response(1)["capabilities"]
            send({"method": "initialized", "params": {}})
            send({"id": 2, "method": "shutdown", "params": None})
            response(2)
            send({"method": "exit"})
            code = process.wait(timeout=10)
            return {"status": "passed" if code == 0 else "failed", "exit_code": code,
                    "completion_advertised": "completionProvider" in capabilities}
        finally:
            if process.poll() is None:
                process.kill()
                process.wait()

if __name__ == "__main__":
    try:
        report = probe(sys.argv[1])
    except Exception as error:
        report = {"status": "failed", "error": repr(error)}
    pathlib.Path(sys.argv[2]).write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report, indent=2))
