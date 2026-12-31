import json
import subprocess
import base64
import signal
from pathlib import Path


class Bridge:
    def __init__(self, app):
        self.p = subprocess.Popen(
            ["lightcraft-cli", "mcp", "--connect", app],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            text=True,
        )
        self.i = 0
        self.rpc(
            "initialize",
            dict(
                protocolVersion="2025-06-18",
                capabilities={},
                clientInfo=dict(name="PhotoMasks", version="1"),
            ),
        )
        print(
            json.dumps(dict(jsonrpc="2.0", method="notifications/initialized")),
            file=self.p.stdin,
            flush=True,
        )
        self.tools = {t["name"]: t for t in self.rpc("tools/list", {})["tools"]}

    def rpc(self, m, a):
        self.i += 1
        print(
            json.dumps(dict(jsonrpc="2.0", id=self.i, method=m, params=a)),
            file=self.p.stdin,
            flush=True,
        )
        signal.alarm(300)
        for line in self.p.stdout:
            r = json.loads(line)
            if r.get("id") == self.i:
                break
        else:
            raise RuntimeError("MCP disconnected")
        signal.alarm(0)
        if "error" in r:
            raise RuntimeError(r["error"])
        return r["result"]

    def call(self, name, save=None, **args):
        r = self.rpc("tools/call", dict(name=name, arguments=args))
        if r.get("isError"):
            raise RuntimeError(str(r)[:800])
        for v in r["content"]:
            if v["type"] == "image" and save:
                Path(save).write_bytes(base64.b64decode(v["data"]))
        t = next((v["text"] for v in r["content"] if v["type"] == "text"), "{}")
        try:
            o = json.loads(t)
        except ValueError:
            o = t
        if isinstance(o, dict) and (
            o.get("refused") or o.get("ok") is False or o.get("error")
        ):
            raise RuntimeError(str(o)[:600])
        return o
