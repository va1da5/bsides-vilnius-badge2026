# Every page load rebuilds what changed first; compiler errors appear in the page.
# The argument is the address to print; https:// also turns on encryption, as phones give the motion sensor to secure pages only.
import http.server
import os
import ssl
import subprocess
import sys
import threading

os.chdir(os.path.dirname(os.path.abspath(__file__)) + "/..")

building = threading.Lock()


class Handler(http.server.SimpleHTTPRequestHandler):
    def __init__(self, *args):
        super().__init__(*args, directory="build/web")

    def do_GET(self):
        if self.path == "/":
            with building:  # two pages opened at once must not build at once
                build = subprocess.run(["make", "-j8", "web"], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            print(build.stdout.decode(errors="replace"), flush=True)
            if build.returncode:
                self.send_response(500)
                self.send_header("Content-Type", "text/plain; charset=utf-8")
                self.end_headers()
                self.wfile.write(build.stdout)
                return
        super().do_GET()

    def end_headers(self):
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

    def log_message(self, *args):
        pass


server = http.server.ThreadingHTTPServer(("", 8000), Handler)
if sys.argv[1].startswith("https:"):
    key, cert = "build/phone-key.pem", "build/phone-cert.pem"
    if not os.path.exists(cert):
        os.makedirs("build", exist_ok=True)
        subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "365", "-subj", "/CN=badge", "-keyout", key, "-out", cert],
                       check=True, stderr=subprocess.DEVNULL)
    tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    tls.load_cert_chain(cert, key)
    # The handshake waits for the request's own thread, so a silent connection cannot block the others.
    server.socket = tls.wrap_socket(server.socket, server_side=True, do_handshake_on_connect=False)
print(sys.argv[1], flush=True)
try:
    server.serve_forever()
except KeyboardInterrupt:  # Ctrl+C is how to stop it
    pass
