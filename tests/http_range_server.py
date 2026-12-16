import http.server
import os
import sys

path, port_file, poster = sys.argv[1:]


class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        source_path = poster if self.path == "/poster.png" else path
        length = os.path.getsize(source_path)
        header = self.headers.get("Range", "")
        if header:
            try:
                start_text, end_text = header.removeprefix("bytes=").split("-", 1)
                start = int(start_text)
                end = min(int(end_text) if end_text else length - 1, length - 1)
                if not header.startswith("bytes=") or start > end:
                    raise ValueError()
            except ValueError:
                self.send_error(416)
                return
        else:
            start, end = 0, length - 1
        self.send_response(206 if header else 200)
        self.send_header("Content-Length", str(end - start + 1))
        if header:
            self.send_header("Content-Range", f"bytes {start}-{end}/{length}")
        self.end_headers()
        try:
            with open(source_path, "rb") as source:
                source.seek(start)
                remaining = end - start + 1
                while remaining:
                    chunk = source.read(min(65536, remaining))
                    if not chunk:
                        break
                    self.wfile.write(chunk)
                    remaining -= len(chunk)
        except (BrokenPipeError, ConnectionResetError):
            pass

    def log_message(self, *_):
        pass


server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
server.daemon_threads = True
with open(port_file, "w", encoding="ascii") as output:
    output.write(str(server.server_port))
server.serve_forever()
