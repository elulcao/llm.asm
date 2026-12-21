"""Protocol tests and an optional isolated Claude Code smoke test."""

import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import unittest
from http.server import BaseHTTPRequestHandler, HTTPServer

import claude_t5500 as bridge


def message(text):
    return {"type": "message", "id": "msg_asm", "model": bridge.MODEL, "role": "assistant",
            "content": [{"type": "text", "text": text}], "stop_reason": "end_turn",
            "stop_sequence": None, "usage": {"input_tokens": 400, "output_tokens": 20}}


def call(name, args):
    return '<tool_call>\n' + json.dumps({"name": name, "arguments": args}) + '\n</tool_call>'


class Protocol(unittest.TestCase):
    def setUp(self):
        self.request = {"messages": [{"role": "user", "content": "hello"}], "tools": [
            {"name": name, "input_schema": {"type": "object", "properties": {
                key: {"type": "string"} for key in args}, "required": list(args)}}
            for name, args in [("Read", ["file_path"]), ("Edit", ["file_path", "old_string", "new_string"]),
                               ("Write", ["file_path", "content"]), ("Bash", ["command"])]]}
        _, self.tools = bridge.prepare(self.request)

    def test_roundtrip(self):
        for name, schema in self.tools.items():
            args = {key: 'x\n"é' for key in schema["required"]}
            response = bridge.translate(message(call(name, args)), self.tools)
            events = list(bridge.events(response))
            self.assertEqual(events[1]["content_block"]["name"], name)
            self.assertEqual(json.loads(events[2]["delta"]["partial_json"]), args)
            self.assertEqual(events[-2]["delta"]["stop_reason"], "tool_use")
            result = {"type": "tool_result", "tool_use_id": response["content"][0]["id"],
                      "content": [{"type": "text", "text": "permission denied"}], "is_error": True}
            body, _ = bridge.prepare(dict(self.request, messages=[
                {"role": "assistant", "content": response["content"]}, {"role": "user", "content": [result]}]))
            history = json.loads(body)["messages"]
            self.assertIn("<tool_call>", history[0]["content"])
            self.assertIn('"error":true', history[1]["content"])
            self.assertIn("permission denied", history[1]["content"])

    def test_only_offered_tools(self):
        body, tools = bridge.prepare(dict(self.request, tools=self.request["tools"][:1]))
        self.assertEqual(list(tools), ["Read"])
        self.assertNotIn("Bash", json.loads(body)["system"])
        text = call("Bash", {"command": "pwd"})
        reply = bridge.translate(message(text), tools)
        self.assertEqual(list(bridge.events(reply))[2]["delta"]["text"], text)
        with self.assertRaises(ValueError):
            bridge.translate(dict(message(text), content=[{"type": "tool_use"}]), tools)

    def test_rejected_calls_remain_text(self):
        valid = call("Bash", {"command": "pwd"})
        for text in [valid[:-1], valid + valid, "example: " + valid, call("Unknown", {}),
                     call("Bash", {}), call("Bash", {"command": 2}), call("Bash", {"command": "pwd", "x": 1}),
                     valid.replace('"command":', '"command":"duplicate","command":')]:
            self.assertEqual(bridge.translate(message(text), self.tools)["stop_reason"], "end_turn")
        _, disabled = bridge.prepare(dict(self.request, tool_choice={"type": "none"}))
        self.assertFalse(disabled)
        self.assertEqual(bridge.translate(message(valid), disabled)["stop_reason"], "end_turn")
        truncated = dict(message(valid), stop_reason="max_tokens")
        self.assertEqual(bridge.translate(truncated, self.tools)["stop_reason"], "max_tokens")


class FakeBIOS(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_POST(self):
        body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        if self.path == bridge.COUNT:
            data = {"input_tokens": 400}
        else:
            self.server.requests.append(body)
            text = self.server.answers.pop(0) if self.server.answers else "done"
            data = message(text)
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.end_headers()
        self.wfile.write(json.dumps(data).encode())


@unittest.skipUnless(os.environ.get("TEST_CLAUDE_CLI"), "Requires Claude Code")
class Client(unittest.TestCase):
    def test_session(self):
        with tempfile.TemporaryDirectory() as directory, HTTPServer(("127.0.0.1", 0), FakeBIOS) as server:
            path = Path(directory).resolve() / "sample.txt"
            server.requests = []
            server.answers = [call("Write", {"file_path": str(path), "content": "before\n"}),
                              call("Read", {"file_path": str(path)}),
                              call("Edit", {"file_path": str(path), "old_string": "before", "new_string": "after"}),
                              call("Bash", {"command": "pwd"}), "done"]
            threading.Thread(target=server.serve_forever, daemon=True).start()
            try:
                result = subprocess.run([sys.executable, str(Path(bridge.__file__).resolve()), "-p",
                                         "--allowedTools", "Read,Write,Edit,Bash(pwd)", "--max-turns", "6",
                                         "Test the sample file."], cwd=directory, capture_output=True, text=True,
                                        timeout=60, env=dict(os.environ, T5500_TOKEN="test",
                                                             T5500_HOST=f"127.0.0.1:{server.server_port}"))
            finally:
                server.shutdown()
            self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
            self.assertEqual(len(server.requests), 5, result.stderr + result.stdout)
            for req in server.requests[1:]:
                self.assertIn('"error":false', req["messages"][-1]["content"])
            self.assertEqual(path.read_text().strip(), "after")
            self.assertIn(str(path.parent), server.requests[-1]["messages"][-1]["content"])
            self.assertIn("done", result.stdout)


if __name__ == "__main__":
    unittest.main()
