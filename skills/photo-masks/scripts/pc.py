import json
import sys
import os
import subprocess


def request(method, params):
    global i
    i += 1
    p.stdin.write(
        json.dumps(dict(jsonrpc="2.0", id=i, method=method, params=params)) + "\n"
    )
    p.stdin.flush()
    while True:
        line = p.stdout.readline()
        if not line:
            raise RuntimeError("MCP disconnected")
        r = json.loads(line)
        if r.get("id") == i:
            if "error" in r:
                raise RuntimeError(r["error"])
            return r["result"]


def connect():
    global p, i
    i = 0
    p = subprocess.Popen(
        [
            "photocraft-cli",
            "mcp",
            "--bridge",
            os.getenv("PC_PORT", "17984"),
            "--control-token-file",
            os.getenv(
                "PC_TOKEN", os.environ["XDG_RUNTIME_DIR"] + "/photo-masks-pc/token"
            ),
        ],
        text=True,
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
    )
    request(
        "initialize",
        dict(
            protocolVersion="2025-03-26",
            capabilities={},
            clientInfo=dict(name="PhotoMasks", version="1"),
        ),
    )
    p.stdin.write('{"jsonrpc":"2.0","method":"notifications/initialized"}\n')


def call(name, **args):
    r = request("tools/call", dict(name=name, arguments=args))
    if r.get("isError"):
        raise RuntimeError(str(r["content"])[:600])
    return r["content"]


if __name__ == "__main__":
    connect()
    if len(sys.argv) == 1:
        print(json.dumps(request("tools/list", {})["tools"]))
    else:
        print(
            json.dumps(call(sys.argv[1], **json.loads(sys.argv[2])), ensure_ascii=False)
        )
