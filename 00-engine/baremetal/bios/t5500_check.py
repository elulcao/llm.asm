"""Check the running T5500 without rebuilding or writing removable media."""

import http.client
import ipaddress
import json
import os
import re
import sys

from qwen_build import BUILD, read_t5500_token


def request(host, port, path, expected, token=None, body=None):
    headers = {"Host": f"{host}:{port}", "Connection": "close"}
    if token:
        headers["Authorization"] = f"Bearer {token}"
    if body:
        headers["Content-Type"] = "application/json"
    connection = http.client.HTTPConnection(host, port, timeout=90 if body else 5)
    try:
        connection.request("POST" if body else "GET", path, body, headers)
        response = connection.getresponse()
        if response.status != expected:
            sys.exit(f"{path} returned HTTP {response.status}, expected {expected}")
        return response.read().decode()
    except (OSError, http.client.HTTPException):
        sys.exit(f"No complete HTTP response from {host}:{port}{path}")
    finally:
        connection.close()


def check(host, port):
    if json.loads(request(host, port, "/health", 200)).get("status") != "ok":
        sys.exit("Unexpected health response")
    print("Health check passed", flush=True)
    request(host, port, "/v1/models", 401)
    token = os.environ.get("T5500_TOKEN") or read_t5500_token(BUILD / "t5500.token")
    if not re.fullmatch(r"[A-Za-z0-9._-]{32}", token):
        sys.exit("Invalid T5500 token format")
    models = json.loads(request(host, port, "/v1/models", 200, token))
    if "qwen3-4b" not in [model["id"] for model in models["data"]]:
        sys.exit("Expected qwen3-4b")
    print("Authentication and Qwen3 4B model checks passed", flush=True)
    payload = {"model": "qwen3-4b", "max_tokens": 8, "temperature": 0,
               "messages": [{"role": "user", "content": "Reply with only the word hello."}]}
    result = json.loads(request(host, port, "/v1/chat/completions", 200, token, json.dumps(payload)))
    choice = result["choices"][0]
    if not choice["message"]["content"].strip() or choice["finish_reason"] not in ("length", "stop"):
        sys.exit("No completed chat reply")
    print("Chat generation passed")


if __name__ == "__main__":
    try:
        check(str(ipaddress.IPv4Address(sys.argv[1])), int(sys.argv[2]))
    except (OSError, ValueError, KeyError, IndexError, AttributeError, TypeError):
        sys.exit("Check the T5500 address, private token file and API response format")
