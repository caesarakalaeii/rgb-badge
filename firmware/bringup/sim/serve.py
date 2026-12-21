"""The badge simulator's server: serve.py [PORT]   (then open http://127.0.0.1:8000/)

Serves sim/index.html and src/badge.h built to WebAssembly (sim/sim.cpp),
from the sources as they are on disk at each load. The page edits the
sources in src/ and sim/sim.cpp through it, and flashes the badge build
(`pio run -e badge -t upload`). Listens on 127.0.0.1 only. It writes files
and runs pio, so every POST must carry the header X-Badge-Sim (which a page
from another site cannot add without a CORS preflight, which is never
answered) and every request a Host of this machine (against DNS rebinding).
src/wifi_secret.h is never listed, read or written. Needs clang with the
wasm32 target and a WASI sysroot (WASI_SYSROOT, /usr/share/wasi-sysroot by
default); standard library only.
"""
import json, os, subprocess, sys, tempfile
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlparse

SIM = Path(__file__).resolve().parent
ROOT = SIM.parent  # firmware/bringup
SECRET = "wifi_secret.h"


def editable():
    """Editable files by name relative to firmware/bringup: src/*.h, src/*.cpp and sim/sim.cpp."""
    names = [f"src/{p.name}" for p in sorted((ROOT / "src").iterdir()) if p.suffix in (".h", ".cpp") and p.name != SECRET]
    return names + ["sim/sim.cpp"]


def build():
    """(wasm bytes or None, clang's output)."""
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp) / "sim.wasm"
        sysroot = os.environ.get("WASI_SYSROOT", "/usr/share/wasi-sysroot")
        r = subprocess.run(["clang++", "--target=wasm32-wasip1", f"--sysroot={sysroot}", "-O2", "-std=c++17",
                            "-fno-exceptions", "-mexec-model=reactor", f"-I{ROOT / 'src'}", "-o", str(out),
                            str(SIM / "sim.cpp")], capture_output=True, text=True)
        return (out.read_bytes() if r.returncode == 0 else None), r.stdout + r.stderr


class Handler(BaseHTTPRequestHandler):
    def reply(self, code, body, kind="text/plain; charset=utf-8"):
        body = body.encode() if isinstance(body, str) else body
        self.send_response(code)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def checked(self, post):
        """The path and query, or None after refusing the request."""
        port = self.server.server_address[1]
        if self.headers.get("Host") not in (f"127.0.0.1:{port}", f"localhost:{port}") or (post and self.headers.get("X-Badge-Sim") != "1"):
            self.reply(403, "refused: only from this machine's own page")
            return None
        url = urlparse(self.path)
        return url.path, {k: v[0] for k, v in parse_qs(url.query).items()}

    def file(self, query):
        name = query.get("name", "")
        if name not in editable():
            self.reply(404, f"not an editable file: {name}")
            return None
        return ROOT / name

    def do_GET(self):
        req = self.checked(False)
        if not req:
            return
        path, query = req
        if path == "/":
            self.reply(200, (SIM / "index.html").read_bytes(), "text/html; charset=utf-8")
        elif path == "/sim.wasm":
            wasm, log = build()
            self.reply(200, wasm, "application/wasm") if wasm else self.reply(500, log)
        elif path == "/files":
            self.reply(200, json.dumps(editable()), "application/json")
        elif path == "/file" and (f := self.file(query)):
            self.reply(200, f.read_bytes())
        elif path != "/file":
            self.reply(404, "not found")

    def do_POST(self):
        req = self.checked(True)
        if not req:
            return
        path, query = req
        body = self.rfile.read(int(self.headers.get("Content-Length", 0)))
        if path == "/file" and (f := self.file(query)):
            f.write_bytes(body)
            wasm, log = build()
            self.reply(200 if wasm else 500, log or "built")
        elif path == "/upload":
            cmd = ["pio", "run", "-d", str(ROOT), "-e", "badge", "-t", "upload"]
            if query.get("port", "").startswith("-"):
                return self.reply(400, "a port does not start with -")
            if query.get("port"):
                cmd += ["--upload-port", query["port"]]
            try:
                r = subprocess.run(cmd, capture_output=True, text=True)
                self.reply(200 if r.returncode == 0 else 500, " ".join(cmd) + "\n" + r.stdout + r.stderr)
            except FileNotFoundError:
                self.reply(500, "pio not found: run inside `nix develop` or install PlatformIO")
        elif path != "/file":
            self.reply(404, "not found")


if __name__ == "__main__":
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 8000
    print(f"badge simulator on http://127.0.0.1:{port}/", flush=True)
    ThreadingHTTPServer(("127.0.0.1", port), Handler).serve_forever()
