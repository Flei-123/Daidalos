#!/usr/bin/env python3
"""Daidalos as an MCP server: a thin pipe in front of `build/dai serve`.

It defines no tools of its own. The tool list is what `build/dai` reports as
its command registry (src/agent/), a call is forwarded as one JSON line, and a
command that wrote a picture gets that picture attached, so the model sees it
instead of reading a path.

    ./tools/dai_mcp.py          # stdio, speaks MCP
    DAI_BIN=...                 # another build of the agent tool
    DAI_MCP_TIMEOUT=300         # seconds before a stuck call is killed

The protocol is written out by hand (JSON-RPC 2.0, one object per line:
initialize, tools/list, tools/call) so the repository needs no Python package.
"""
import base64
import json
import os
import select
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DAI = os.environ.get("DAI_BIN", os.path.join(ROOT, "build", "dai"))
TIMEOUT = float(os.environ.get("DAI_MCP_TIMEOUT", "300"))
MAX_PICTURE_BYTES = 4 * 1024 * 1024
JSON_TYPES = {"string": "string", "number": "number", "integer": "integer",
              "boolean": "boolean", "array": "array", "object": "object"}


class Engine:
    """One `dai serve` process; restarted when it dies or hangs."""

    def __init__(self):
        self.process = None
        self.buffer = b""

    def stop(self):
        if self.process and self.process.poll() is None:
            self.process.kill()
            self.process.wait()
        self.process = None
        self.buffer = b""

    def start(self):
        if self.process and self.process.poll() is None:
            return
        if not os.path.exists(DAI):
            raise RuntimeError("%s is missing: build the engine first (./build.sh)" % DAI)
        self.stop()
        self.process = subprocess.Popen([DAI, "serve"], stdin=subprocess.PIPE,
                                        stdout=subprocess.PIPE)

    def read_line(self):
        fd = self.process.stdout.fileno()
        while b"\n" not in self.buffer:
            if not select.select([fd], [], [], TIMEOUT)[0]:
                self.stop()
                raise RuntimeError("no answer within %.0f s; the engine was restarted and the run is "
                                   "gone (an endless loop in a script?)" % TIMEOUT)
            chunk = os.read(fd, 65536)
            if not chunk:
                code = self.process.wait()
                self.stop()
                raise RuntimeError("the engine process died with code %d; the run is gone" % code)
            self.buffer += chunk
        line, self.buffer = self.buffer.split(b"\n", 1)
        return line.decode("utf-8", "replace")

    def call(self, command, args):
        self.start()
        request = json.dumps({"cmd": command, "args": args}) + "\n"
        self.process.stdin.write(request.encode("utf-8"))
        self.process.stdin.flush()
        return json.loads(self.read_line())


ENGINE = Engine()


def tool_name(command):
    return command.replace(".", "_")        # MCP tool names have no dots


def input_schema(params):
    properties = {}
    for param in params:
        spec = {"description": param["help"]}
        if param["type"] in JSON_TYPES:
            spec["type"] = JSON_TYPES[param["type"]]
        properties[param["name"]] = spec
    required = [p["name"] for p in params if p.get("required")]
    return {"type": "object", "properties": properties, "required": required}


def commands():
    return ENGINE.call("api", {})["data"]["commands"]


def list_tools():
    return [{"name": tool_name(c["name"]), "description": c["summary"],
             "inputSchema": input_schema(c["params"])} for c in commands()]


def picture_content(answer):
    path = (answer.get("data") or {}).get("image")
    if not path or not answer.get("ok") or not os.path.isfile(path):
        return []
    if os.path.getsize(path) > MAX_PICTURE_BYTES:
        return []
    with open(path, "rb") as f:
        data = base64.b64encode(f.read()).decode("ascii")
    return [{"type": "image", "data": data, "mimeType": "image/png"}]


def call_tool(name, args):
    command = next((c["name"] for c in commands() if tool_name(c["name"]) == name), None)
    if command is None:
        raise RuntimeError("no tool called %s" % name)
    answer = ENGINE.call(command, args)
    text = json.dumps(answer, separators=(",", ":"))
    return {"isError": not answer.get("ok"),
            "content": [{"type": "text", "text": text}] + picture_content(answer)}


def answer_request(method, params):
    if method == "initialize":
        return {"protocolVersion": "2024-11-05", "capabilities": {"tools": {}},
                "serverInfo": {"name": "daidalos", "version": "2.0.0"}}
    if method == "tools/list":
        return {"tools": list_tools()}
    if method == "tools/call":
        try:
            return call_tool(params.get("name"), params.get("arguments") or {})
        except (OSError, ValueError, KeyError, RuntimeError) as error:
            # A RESULT with isError, not a protocol error: the model should read it.
            return {"isError": True, "content": [{"type": "text", "text": str(error)}]}
    return None


def handle(message):
    method, mid = message.get("method") or "", message.get("id")
    if method.startswith("notifications/") or mid is None:
        return None
    reply = {"jsonrpc": "2.0", "id": mid}
    try:
        result = answer_request(method, message.get("params") or {})
    except (OSError, ValueError, KeyError, RuntimeError) as error:
        reply["error"] = {"code": -32603, "message": str(error)}
        return reply
    if result is None:
        reply["error"] = {"code": -32601, "message": "unknown method %s" % method}
    else:
        reply["result"] = result
    return reply


def main():
    try:
        for line in sys.stdin:
            try:
                message = json.loads(line)
            except ValueError:
                continue
            reply = handle(message)
            if reply:
                sys.stdout.write(json.dumps(reply) + "\n")
                sys.stdout.flush()
    finally:
        ENGINE.stop()


if __name__ == "__main__":
    main()
