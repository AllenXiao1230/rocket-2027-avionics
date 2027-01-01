"""本機預覽：python tools/serve.py，開 http://127.0.0.1:8311/。支援分段讀取，影片才能倒帶。"""
import http.server
import os
import pathlib
import re

ROOT = str(pathlib.Path(__file__).resolve().parents[1])


class Handler(http.server.SimpleHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def __init__(self, *a, **k):
        super().__init__(*a, directory=ROOT, **k)

    def end_headers(self):
        self.send_header("Cache-Control", "no-cache")
        self.send_header("Accept-Ranges", "bytes")
        super().end_headers()

    def do_GET(self):
        m = re.match(r"bytes=(\d+)-(\d*)$", self.headers.get("Range", ""))
        path = self.translate_path(self.path)
        if not m or not os.path.isfile(path):
            return super().do_GET()
        size = os.path.getsize(path)
        a, b = int(m[1]), min(int(m[2] or size - 1), size - 1)
        if a >= size:
            return self.send_error(416)
        self.send_response(206)
        self.send_header("Content-Type", self.guess_type(path))
        self.send_header("Content-Range", f"bytes {a}-{b}/{size}")
        self.send_header("Content-Length", str(b - a + 1))
        self.end_headers()
        with open(path, "rb") as f:
            f.seek(a)
            left = b - a + 1
            while left:
                part = f.read(min(1 << 16, left))
                if not part:
                    break
                try:
                    self.wfile.write(part)
                except OSError:
                    return
                left -= len(part)


http.server.ThreadingHTTPServer.request_queue_size = 128     # 預設只排 5 個，圖多時會漏掉連線
http.server.ThreadingHTTPServer(("127.0.0.1", 8311), Handler).serve_forever()
