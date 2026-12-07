#!/usr/bin/env python3
"""Re-apply the SensoWash httpd-stack fix to the installed ESPHome.

WHY: ESPHome's esp-idf web server (component `web_server_idf`) starts the HTTP
server task with only ~4 KB of stack -- esp-idf's hardcoded HTTPD_DEFAULT_CONFIG
(4096) plus ESPHome's +256. Under a full dashboard page-load (our DashboardHandler
serving the HTML/font/background + the /events SSE state serialization + the
socket-send call chain) that occasionally overflows, and the board panics with
"***ERROR*** A stack overflow in task httpd has been detected" (reset reason 4).
This was confirmed from a flash core dump on 2026-09-18. ESPHome hardcodes the
stack size with no YAML/sdkconfig option, so it has to be patched in the library.

WHAT: bumps that task's stack from +256 to +8192 (~12 KB total) for ample headroom.

WHEN TO RUN: once after installing OR upgrading ESPHome (an upgrade overwrites the
file and reverts the fix). Then rebuild + flash:
    python patch_httpd_stack.py
    esphome clean config.yaml && esphome compile config.yaml
    esphome upload config.yaml --device <your-port>

Idempotent and safe to re-run. Exits non-zero and explains if ESPHome changed the
target line (so you'll notice rather than silently shipping the crash again).
"""
import os
import sys

TARGET = "config.stack_size = config.stack_size + 256;"
FIXED = "config.stack_size = config.stack_size + 8192;  // SensoWash httpd-stack fix (patch_httpd_stack.py)"

try:
    import esphome
except ImportError:
    sys.exit("ERROR: ESPHome is not importable in this Python environment. "
             "Activate the same env you build with, then re-run.")

path = os.path.join(os.path.dirname(esphome.__file__),
                    "components", "web_server_idf", "web_server_idf.cpp")
if not os.path.isfile(path):
    sys.exit(f"ERROR: not found: {path}\n"
             "ESPHome layout may have changed; patch the httpd stack_size by hand.")

with open(path, encoding="utf-8") as fh:
    src = fh.read()

if "config.stack_size = config.stack_size + 8192;" in src:
    print(f"OK: already patched (httpd stack +8192): {path}")
    sys.exit(0)

if TARGET not in src:
    sys.exit(f"ERROR: expected line not found in {path}\n"
             f"       '{TARGET}'\n"
             "ESPHome may have changed it. Open the file and set the httpd\n"
             "config.stack_size to at least +8192 manually, then rebuild.")

with open(path, "w", encoding="utf-8") as fh:
    fh.write(src.replace(TARGET, FIXED))

print(f"PATCHED httpd stack (+256 -> +8192): {path}")
print("Next: esphome clean config.yaml && esphome compile config.yaml, then flash.")
