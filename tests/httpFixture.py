"""Run xStl transport checks against ephemeral loopback HTTP and TLS servers."""
import pathlib
import socketserver
import ssl
import subprocess
import sys
import tempfile
import threading
import time

CLIENT = sys.argv[1]
RESPONSES = {
    "/": b"Content-Length: 5\r\n\r\nhello",
    "/chunk": b"Transfer-Encoding: chunked\r\n\r\n2\r\nhe\r\n3;x=y\r\nllo\r\n0\r\nX-Test: yes\r\n\r\n",
    "/conflict": b"Transfer-Encoding: chunked\r\nContent-Length: 5\r\n\r\n",
    "/large": b"Content-Length: 4194305\r\n\r\n",
    "/short": b"Content-Length: 6\r\n\r\nhello",
    "/gzip": b"Content-Encoding: gzip\r\n\r\n",
    "/close": b"\r\nhello",
}


class Handler(socketserver.StreamRequestHandler):
    def handle(self):
        request = self.rfile.readline()
        if not request:
            return
        self.server.requests += 1
        path = request.split()[1].decode()
        headers = {}
        while True:
            line = self.rfile.readline()
            if line in (b"\r\n", b""):
                break
            name, value = line.split(b":", 1)
            headers[name.strip().lower()] = value.strip()
        if path in ("/submit?keep=1", "/empty-form", "/after-post"):
            if path == "/after-post":
                ok = (request.startswith(b"GET ") and b"content-length" not in headers and
                      b"content-type" not in headers)
            else:
                body = b"q=a+b&item=%D7%90&item=%2B" if path == "/submit?keep=1" else b""
                ok = (request.startswith(b"POST ") and
                      headers.get(b"content-type") == b"application/x-www-form-urlencoded" and
                      headers.get(b"cookie") == b"a=1" and
                      headers.get(b"content-length") == str(len(body)).encode() and
                      self.rfile.read(len(body)) == body)
            status = b"204 No Content" if ok else b"400 Bad Request"
            if ok and path == "/submit?keep=1":
                status = b"303 See Other\r\nLocation: /next"
            self.wfile.write(b"HTTP/1.1 " + status + b"\r\nContent-Length: 0\r\n\r\n")
            return
        if path in ("/header-values", "/header-empty"):
            if path == "/header-values":
                ok = (headers.get(b"cookie") == b"a=1; b=two" and
                      headers.get(b"accept-language") == b"en-US,en;q=0.9" and
                      headers.get(b"accept") == b"image/*,*/*;q=0.8")
            else:
                ok = (b"cookie" not in headers and b"accept-language" not in headers and
                      b"injected" not in headers and
                      headers.get(b"accept") == b"text/html,text/plain,*/*;q=0.5")
            self.wfile.write((b"HTTP/1.1 200 OK" if ok else b"HTTP/1.1 400 Bad Request") +
                             b"\r\nContent-Length: 0\r\n\r\n")
            return
        if path in ("/timeout", "/interrupt"):
            time.sleep(0.4)
            return
        if path == "/redirect":
            self.wfile.write(b"HTTP/1.1 302 Found\r\nLocation: /next\r\nContent-Length: 0\r\n\r\n")
            return
        if path == "/empty":
            self.wfile.write(b"HTTP/1.1 204 No Content\r\n\r\n")
            return
        self.wfile.write(b"HTTP/1.1 200 OK\r\n")
        self.wfile.write(RESPONSES[path])


def issue(directory, name, *key):
    path = directory / name
    subprocess.run(["openssl", "req", "-x509", "-newkey", *key, "-nodes", "-days", "1",
                    "-subj", "/CN=localhost", "-addext", "subjectAltName=DNS:localhost",
                    "-addext", "extendedKeyUsage=serverAuth", "-out", str(path),
                    "-keyout", str(path) + ".key"], check=True, stderr=subprocess.PIPE)
    return str(path)


def run(cert=None):
    with socketserver.ThreadingTCPServer(("127.0.0.1", 0), Handler) as server:
        server.requests = 0
        names = []
        if cert:
            ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            ctx.load_cert_chain(cert, cert + ".key")
            ctx.set_servername_callback(lambda sock, name, context: names.append(name))
            server.socket = ctx.wrap_socket(server.socket, server_side=True)
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()

        def check(target, expected, host="localhost", roots=cert, verdict=None):
            args = [CLIENT, host, str(server.server_address[1]), target, str(int(bool(cert))), expected]
            if roots:
                args.append(roots)
            if verdict is not None:
                args.extend([roots or "", str(verdict)] if not roots else [str(verdict)])
            subprocess.run(args, timeout=45 if target == "/repeat" else 10, check=True)

        try:
            check("/", "0 200 5", verdict="trusted" if cert else "not-checked")
            if not cert:
                check("/header-test", "")
            check("/post-test", "")
            check("/chunk", "0 200 5")
            check("/empty", "0 204 0")
            check("/redirect", "0 302 0 /next")
            check("/conflict", "4008 0 0", verdict="trusted" if cert else "not-checked")
            check("/large", "4009 0 0")
            check("/short", "4006 0 0")
            check("/gzip", "4010 0 0")
            check("/cancel", "4000 0 0")
            check("/interrupt", "4000 0 0")
            check("/timeout", "4001 0 0")
            check("/close", "4006 0 0" if cert else "0 200 5")
            if cert:
                assert names[0] == "localhost"
                with socketserver.ThreadingTCPServer(("127.0.0.1", 0), Handler) as plain:
                    plain.requests = 0
                    plain_thread = threading.Thread(target=plain.serve_forever, daemon=True)
                    plain_thread.start()
                    try:
                        subprocess.run([CLIENT, "localhost", str(server.server_address[1]),
                                        "/diagnostic-sequence", "1", "", cert, "",
                                        str(plain.server_address[1])], check=True, timeout=10)
                    finally:
                        plain.shutdown()
                        plain_thread.join()
                before = server.requests
                check("/repeat", "0 200 5")
                assert server.requests == before + 140
                before = server.requests
                check("/", "4005 0 0", host="127.0.0.1", verdict="wrong-host")
                check("/", "4005 0 0", roots=None, verdict="untrusted")
                check("/", "4005 0 0", roots="/missing-xstl-roots.pem", verdict="unavailable")
                assert server.requests == before
        finally:
            server.shutdown()
            thread.join()


with tempfile.TemporaryDirectory() as tmp:
    base = pathlib.Path(tmp)
    run()
    rsa = issue(base, "rsa.pem", "rsa:2048")
    alternate = issue(base, "other.pem", "rsa:2048")
    der = str(base / "leaf.der")
    subprocess.run(["openssl", "x509", "-in", rsa, "-outform", "DER", "-out", der], check=True)
    cache = str(base / "cache.pem")
    pathlib.Path(cache).write_bytes(pathlib.Path(rsa).read_bytes())
    subprocess.run([CLIENT, "localhost", "0", "/cache-test", "1", "", cache, "0",
                    alternate, der, rsa], check=True, timeout=10)
    run(rsa)
    run(issue(base, "ec.pem", "ec", "-pkeyopt", "ec_paramgen_curve:P-256"))
