from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import ssl

BASE = Path(__file__).resolve().parent

class FirmwareHandler(SimpleHTTPRequestHandler):
    def list_directory(self, path):
        self.send_error(403, "Directory listing disabled")
        return None

context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
context.minimum_version = ssl.TLSVersion.TLSv1_2
context.load_cert_chain(
    str(BASE / "server-cert.pem"),
    str(BASE / "server-key.pem"),
)

handler = partial(FirmwareHandler, directory=str(BASE / "firmware"))

with ThreadingHTTPServer(("0.0.0.0", 8443), handler) as server:
    server.socket = context.wrap_socket(server.socket, server_side=True)
    print("HTTPS server running on port 8443. Leave this terminal open.", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("Server stopped.")