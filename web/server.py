#!/usr/bin/env python3
"""Website for the RISC-V Assembly Optimizer.

    python3 web/server.py [--port 8080] [--host 127.0.0.1] [--cli dist/asmopt-cli] [--kites PATH]
    make web [PORT=8080]

Serves the pages in web/static/ and a small JSON API (web/API.md) that runs the real tools:
dist/asmopt-cli for optimizing / cycle estimates, and through it kites-cli for the
equivalence check and for running a program. Python 3 standard library only.

Every request works in its own temporary folder, so several people can use it at once.
It listens on 127.0.0.1 by default: it runs programs on this machine, so do not expose it
to a network you do not trust.
"""

import argparse
import json
import os
import platform
import shutil
import subprocess
import sys
import tempfile
from http import HTTPStatus
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlparse

ROOT = Path(__file__).resolve().parent.parent          # project root
STATIC = Path(__file__).resolve().parent / "static"
MAX_SOURCE = 512 * 1024                                 # bytes of assembly accepted per request

PASSES = [
    ("unreach", "Remove unreachable code", "Drops blocks that no path from the entry can reach."),
    ("cpf", "Constant propagation and folding", "Replaces registers holding known constants and computes constant expressions at compile time."),
    ("cp", "Copy propagation", "After mv rd, rs, later reads of rd use rs directly, so the copy can become dead."),
    ("ecs", "Common subexpression elimination", "Reuses a value that was already computed instead of computing it again."),
    ("po", "Peephole optimization", "Small local rewrites: useless moves, x+0, results overwritten before they are read."),
    ("dce", "Dead code elimination", "Removes instructions whose result is never used (liveness analysis)."),
    ("licm", "Loop-invariant code motion", "Moves work that gives the same value on every iteration out of the loop."),
    ("lu", "Loop unrolling", "Repeats the body of small counted loops to save branches."),
    ("sched", "Instruction scheduling", "Reorders each basic block (list scheduling, critical path first) for the target pipeline."),
    ("schedx", "Scheduling across branches", "sched plus hoisting safe instructions above a branch inside an extended basic block. Not part of all."),
]
CPUS = [
    ("fwd", "5-stage pipeline with forwarding", "ALU 1, load 2 (1 stall), mul 3, div 20 cycles. The default."),
    ("nofwd", "5-stage pipeline without forwarding", "ALU/load 3 (2 stalls), mul 5, div 22 cycles: results go through the register file."),
]
VMS = [
    ("single-cycle", "Single-cycle"),
    ("fwd", "5-stage with forwarding"),
    ("nofwd", "5-stage without forwarding"),
]


def find_kites(explicit):
    """Same order as asmopt-cli: --kites, $ASMOPT_KITES, dist/, external/ (Linux build), $PATH."""
    candidates = [explicit, os.environ.get("ASMOPT_KITES"), ROOT / "dist" / "kites-cli", ROOT / "kites-cli"]
    if platform.system() == "Linux":
        candidates.append(ROOT / "external" / "kites-cli")
    candidates.append(shutil.which("kites-cli"))
    for c in candidates:
        if c and Path(c).is_file() and os.access(c, os.X_OK):
            return str(Path(c).resolve())
    return ""


def list_examples():
    names = []
    for folder in ("examples", "tests"):
        for path in sorted((ROOT / folder).rglob("*.s")):
            rel = path.relative_to(ROOT).as_posix()
            if "/output/" in rel or "/build/" in rel:
                continue
            names.append(rel)
    return names


class Handler(SimpleHTTPRequestHandler):
    cli = ""
    kites = ""

    def __init__(self, *args, **kwargs):
        super().__init__(*args, directory=str(STATIC), **kwargs)

    def log_message(self, fmt, *args):
        sys.stderr.write("[web] " + (fmt % args) + "\n")

    def end_headers(self):
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

    # ---- helpers
    def send_json(self, data, status=HTTPStatus.OK):
        body = json.dumps(data).encode()
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def fail(self, message, status=HTTPStatus.BAD_REQUEST):
        self.send_json({"ok": False, "error": message}, status)

    def read_body(self):
        length = int(self.headers.get("Content-Length") or 0)
        if length > MAX_SOURCE * 2:
            raise ValueError("request too large")
        data = json.loads(self.rfile.read(length) or b"{}")
        if not isinstance(data, dict):
            raise ValueError("expected a JSON object")
        source = data.get("source", "")
        if not isinstance(source, str) or not source.strip():
            raise ValueError("no assembly source given")
        if len(source.encode()) > MAX_SOURCE:
            raise ValueError("source is larger than 512 KB")
        return data

    def run_cli(self, args, timeout):
        try:
            p = subprocess.run([self.cli] + args, capture_output=True, text=True, timeout=timeout)
            return p.returncode, p.stdout, p.stderr
        except subprocess.TimeoutExpired:
            return -1, "", "the optimizer did not finish in %d s" % timeout

    # ---- routes
    def do_GET(self):
        url = urlparse(self.path)
        if url.path == "/api/info":
            return self.send_json({
                "passes": [{"key": k, "title": t, "desc": d} for k, t, d in PASSES],
                "cpus": [{"key": k, "name": n, "desc": d} for k, n, d in CPUS],
                "vms": [{"key": k, "label": l} for k, l in VMS],
                "kites": {"found": bool(self.kites), "path": self.kites},
                "cli": {"found": bool(self.cli), "path": self.cli},
                "examples": list_examples(),
            })
        if url.path == "/api/example":
            name = (parse_qs(url.query).get("name") or [""])[0]
            if name not in list_examples():
                return self.fail("unknown example", HTTPStatus.NOT_FOUND)
            return self.send_json({"name": name, "source": (ROOT / name).read_text(errors="replace")})
        if url.path.startswith("/api/"):
            return self.fail("unknown API path", HTTPStatus.NOT_FOUND)
        return super().do_GET()

    def do_POST(self):
        path = urlparse(self.path).path
        if path not in ("/api/optimize", "/api/kites/run"):
            return self.fail("unknown API path", HTTPStatus.NOT_FOUND)
        if not self.cli:
            return self.fail("dist/asmopt-cli not found: run 'make cli' first", HTTPStatus.SERVICE_UNAVAILABLE)
        try:
            data = self.read_body()
        except (ValueError, json.JSONDecodeError) as e:
            return self.fail(str(e))
        try:
            if path == "/api/optimize":
                return self.optimize(data)
            return self.kites_run(data)
        except ValueError as e:
            return self.fail(str(e))

    @staticmethod
    def option(data, key, allowed, default):
        value = str(data.get(key, default))
        if value not in allowed:
            raise ValueError("%s must be one of %s" % (key, ", ".join(allowed)))
        return value

    @staticmethod
    def number(data, key, default, low, high, cast=float):
        try:
            value = cast(data.get(key, default))
        except (TypeError, ValueError):
            raise ValueError("%s must be a number" % key)
        if not (low <= value <= high):
            raise ValueError("%s must be between %s and %s" % (key, low, high))
        return value

    def common_kites_args(self, data):
        args = ["--vm", self.option(data, "vm", [k for k, _ in VMS], "single-cycle"),
                "--timeout", str(self.number(data, "timeout", 10, 1, 60, int))]
        if self.kites:
            args += ["--kites", self.kites]
        return args

    def optimize(self, data):
        keys = [k for k, _, _ in PASSES]
        passes = data.get("passes", "all")
        if passes != "all":
            if not isinstance(passes, list) or any(p not in keys for p in passes):
                raise ValueError("passes must be \"all\" or a list of: " + ", ".join(keys))
            passes = ",".join(p for p in keys if p in passes)   # roadmap order
        cpu = self.option(data, "cpu", [k for k, _, _ in CPUS], "fwd")
        check = self.option(data, "check", ["none", "final", "each"], "none")
        clock = self.number(data, "clock", 100, 0.001, 100000)
        loops = self.number(data, "loopIters", 10, 1, 1000000, int)
        regs = str(data.get("regs", "ret")).replace(" ", "") or "ret"

        with tempfile.TemporaryDirectory(prefix="asmopt-web-") as tmp:
            src, out, js = Path(tmp, "input.s"), Path(tmp, "output.s"), Path(tmp, "report.json")
            src.write_text(data["source"])
            args = [str(src), str(out)] + ([passes] if passes else []) + \
                   ["--cpu", cpu, "--clock", repr(clock), "--loop-iters", str(loops), "--json", str(js)]
            if check != "none":
                if not self.kites:
                    raise ValueError("kites-cli was not found: build it with 'make kites KITES_SRC=path/to/Kites'")
                args += ["--verify" if check == "final" else "--verify-each", "--regs", regs] + self.common_kites_args(data)
            timeout = 30 + (self.number(data, "timeout", 10, 1, 60, int) * (60 if check == "each" else 3))
            code, stdout, stderr = self.run_cli(args, timeout)
            if js.is_file():
                result = json.loads(js.read_text())
            else:
                result = {"ok": False, "error": (stderr or stdout).strip() or "optimizer failed",
                          "input": data["source"], "output": "", "cycles": None,
                          "equivalence": None, "steps": None, "failedPass": "", "failedCode": ""}
            if code == 1 and not result.get("error"):
                result["error"] = stderr.strip() or "optimizer failed"
            result["exitCode"] = code
            result["log"] = stdout.replace(str(tmp) + "/", "")
            result["stderr"] = stderr.replace(str(tmp) + "/", "")
            return self.send_json(result)

    def kites_run(self, data):
        if not self.kites:
            raise ValueError("kites-cli was not found: build it with 'make kites KITES_SRC=path/to/Kites'")
        with tempfile.TemporaryDirectory(prefix="asmopt-web-") as tmp:
            src, js = Path(tmp, "program.s"), Path(tmp, "run.json")
            src.write_text(data["source"])
            code, stdout, stderr = self.run_cli(["--kites-run", str(src), "--json", str(js)] + self.common_kites_args(data), 90)
            if js.is_file():
                result = json.loads(js.read_text())
            else:
                result = {"ok": False, "error": (stderr or stdout).strip() or "kites-cli failed", "output": "", "registers": {}}
            result["error"] = result.get("error", "").replace(str(tmp) + "/", "")
            return self.send_json(result)


def main():
    ap = argparse.ArgumentParser(description="Website for the RISC-V Assembly Optimizer")
    ap.add_argument("--port", type=int, default=8080)
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--cli", default=str(ROOT / "dist" / "asmopt-cli"))
    ap.add_argument("--kites", default="")
    a = ap.parse_args()

    Handler.cli = str(Path(a.cli).resolve()) if Path(a.cli).is_file() else ""
    Handler.kites = find_kites(a.kites)
    print("asmopt-cli : " + (Handler.cli or "NOT FOUND - run 'make cli'"))
    print("kites-cli  : " + (Handler.kites or "not found - equivalence check off (make kites KITES_SRC=path/to/Kites)"))
    server = ThreadingHTTPServer((a.host, a.port), Handler)
    print("Website    : http://%s:%d   (Ctrl+C to stop)" % ("localhost" if a.host in ("127.0.0.1", "0.0.0.0") else a.host, a.port))
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
