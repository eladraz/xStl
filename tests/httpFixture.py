"""Run xStl transport checks against ephemeral loopback HTTP and TLS servers."""
import gzip
import pathlib
import socketserver
import ssl
import subprocess
import sys
import tempfile
import threading
import time
import zlib

CLIENT = sys.argv[1]
def encoded(coding, data):
    return (b"Content-Encoding: " + coding + b"\r\nContent-Length: " +
            str(len(data)).encode() + b"\r\n\r\n" + data)


def chunked(data):
    return (b"Content-Encoding: GZip\r\nTransfer-Encoding: chunked\r\n\r\n" +
            b"".join(b"1\r\n" + bytes([byte]) + b"\r\n" for byte in data) +
            b"0\r\nX-Test: yes\r\n\r\n")


HELLO = gzip.compress(b"hello", mtime=0)
DEFLATE = zlib.compress(b"hello")
OPTIONAL = HELLO[:3] + b"\x1e" + HELLO[4:10] + b"\x02\x00abname\x00comment\x00"
OPTIONAL += (zlib.crc32(OPTIONAL) & 0xffff).to_bytes(2, "little") + HELLO[10:]
REPEATED = bytes(range(256)) * 256
RESPONSES = {
    "/": b"Content-Length: 5\r\n\r\nhello",
    "/chunk": b"Transfer-Encoding: chunked\r\n\r\n2\r\nhe\r\n3;x=y\r\nllo\r\n0\r\nX-Test: yes\r\n\r\n",
    "/conflict": b"Transfer-Encoding: chunked\r\nContent-Length: 5\r\n\r\n",
    "/large": b"Content-Length: 4194305\r\n\r\n",
    "/short": b"Content-Length: 6\r\n\r\nhello",
    "/gzip": encoded(b"gzip", HELLO),
    "/deflate": encoded(b"deflate", DEFLATE),
    "/stored": encoded(b"deflate", zlib.compress(b"hello", 0)),
    "/chunk-gzip": chunked(OPTIONAL),
    "/close-gzip": b"Content-Encoding: gzip\r\n\r\n" + HELLO,
    "/members": encoded(b"gzip", gzip.compress(b"he") + gzip.compress(b"llo")),
    "/small-limit": encoded(b"gzip", gzip.compress(b"x" * 50) + gzip.compress(b"x" * 51)),
    "/small-exact": encoded(b"gzip", gzip.compress(b"x" * 50) + gzip.compress(b"x" * 50)),
    "/empty-gzip": encoded(b"gzip", gzip.compress(b"")),
    "/dynamic": encoded(b"deflate", zlib.compress(REPEATED)),
    "/exact": encoded(b"gzip", gzip.compress(b"x" * 4194304)),
    "/bomb": encoded(b"gzip", gzip.compress(b"x" * 4194305)),
    "/wire-limit": b"Content-Encoding: gzip\r\nContent-Length: 4194305\r\n\r\n",
    "/invalid-gzip": encoded(b"gzip", b""),
    "/truncated-gzip": encoded(b"gzip", HELLO[:-1]),
    "/bad-flags": encoded(b"gzip", HELLO[:3] + b"\x80" + HELLO[4:]),
    "/bad-header-crc": encoded(b"gzip", OPTIONAL[:12] + b"xy" + OPTIONAL[14:]),
    "/bad-crc": encoded(b"gzip", HELLO[:-8] + b"\x00" * 4 + HELLO[-4:]),
    "/bad-size": encoded(b"gzip", HELLO[:-4] + b"\x04\x00\x00\x00"),
    "/bad-adler": encoded(b"deflate", DEFLATE[:-1] + b"\x00"),
    "/bad-zlib": encoded(b"deflate", b"\x78\x00" + DEFLATE[2:]),
    "/bad-block": encoded(b"deflate", DEFLATE[:2] + b"\x07" + DEFLATE[3:]),
    "/trailing": encoded(b"deflate", DEFLATE + b"x"),
    "/stacked": encoded(b"gzip, deflate", HELLO),
    "/duplicate": b"Content-Encoding: gzip\r\n" + encoded(b"gzip", HELLO),
    "/br": encoded(b"br", HELLO),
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
        raw = request
        while True:
            line = self.rfile.readline()
            raw += line
            if line in (b"\r\n", b""):
                break
            name, value = line.split(b":", 1)
            headers[name.strip().lower()] = value.strip()
        if headers.get(b"accept-encoding") != b"gzip, deflate":
            self.wfile.write(b"HTTP/1.1 400 Bad Request\r\nContent-Length: 0\r\n\r\n")
            return
        if path in ("/wire-get?a=1", "/wire-post"):
            # The exact bytes which callers of get() and post() have always sent.
            host = b"Host: localhost:" + str(self.server.server_address[1]).encode() + b"\r\n"
            tail = b"Accept-Encoding: gzip, deflate\r\nConnection: keep-alive\r\n\r\n"
            if path == "/wire-get?a=1":
                expected = (b"GET /wire-get?a=1 HTTP/1.1\r\n" + host +
                            b"User-Agent: Chevron/1.0\r\n" +
                            b"Accept: text/html,text/plain,*/*;q=0.5\r\n" + tail)
                ok = raw == expected
            else:
                expected = (b"POST /wire-post HTTP/1.1\r\n" + host +
                            b"User-Agent: Chevron/1.0\r\nAccept: image/*,*/*;q=0.8\r\n" +
                            b"Cookie: a=1\r\nAccept-Language: en\r\n" +
                            b"Content-Type: application/x-www-form-urlencoded\r\n" +
                            b"Content-Length: 9\r\n" + tail)
                ok = raw == expected and self.rfile.read(9) == b"q=1&r=%20"
            self.wfile.write(b"HTTP/1.1 " + (b"204 No Content" if ok else b"400 Bad Request") +
                             b"\r\nContent-Length: 0\r\n\r\n")
            return
        if path.startswith("/head-"):
            fields = {"/head-length": b"Content-Length: 5000000\r\n",
                      "/head-chunked": b"Transfer-Encoding: chunked\r\n",
                      "/head-coded": b"Content-Encoding: br\r\nContent-Length: 3\r\n"}[path]
            status = b"200 OK" if request.startswith(b"HEAD ") else b"400 Bad Request"
            self.wfile.write(b"HTTP/1.1 " + status + b"\r\n" + fields + b"\r\n")
            return
        if path == "/no-extra":
            ok = b"x-old" not in headers and b"origin" not in headers
            self.wfile.write(b"HTTP/1.1 " + (b"204 No Content" if ok else b"400 Bad Request") +
                             b"\r\nContent-Length: 0\r\n\r\n")
            return
        if path.startswith("/echo-"):
            body = self.rfile.read(int(headers[b"content-length"]))
            if path == "/echo-headers":
                ok = (headers.get(b"accept") == b"application/json" and
                      headers.get(b"x-test") == b"a\tb c" and
                      headers.get(b"origin") == b"http://page.example" and
                      headers.get(b"referer") == b"http://page.example/a?b" and
                      headers.get(b"content-type") == b"application/json; charset=UTF-8" and
                      raw.lower().count(b"\r\naccept:") == 1 and
                      raw.lower().count(b"\r\ncontent-type:") == 1)
            elif path == "/echo-binary":
                ok = (headers.get(b"content-type") == b"application/octet-stream" and
                      b"origin" not in headers and b"x-test" not in headers and
                      b"referer" not in headers)
            else:
                ok = b"content-type" not in headers and not body
            self.wfile.write(b"HTTP/1.1 " + (b"200 OK" if ok else b"400 Bad Request") +
                             b"\r\nContent-Length: " + str(len(body)).encode() +
                             b"\r\n\r\n" + body)
            return
        if path == "/must-not-arrive":
            self.server.unwanted += 1
            return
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
        server.unwanted = 0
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
                check("/wire-test", "")
            check("/extended-test", "")
            assert server.unwanted == 0
            check("/post-test", "")
            check("/chunk", "0 200 5")
            check("/empty", "0 204 0")
            check("/redirect", "0 302 0 /next")
            check("/conflict", "4008 0 0", verdict="trusted" if cert else "not-checked")
            check("/large", "4009 0 0")
            check("/short", "4006 0 0")
            for path in ("/gzip", "/deflate", "/stored", "/chunk-gzip", "/members"):
                check(path, "0 200 5")
            check("/small-limit", "4009 0 0")
            check("/small-exact", "0 200 100")
            check("/empty-gzip", "0 200 0")
            check("/dynamic", "0 200 65536")
            check("/exact", "0 200 4194304")
            check("/bomb", "4009 0 0")
            check("/wire-limit", "4009 0 0")
            for path in ("/invalid-gzip", "/truncated-gzip", "/bad-flags", "/bad-header-crc",
                         "/bad-crc", "/bad-size", "/bad-adler", "/bad-zlib", "/bad-block",
                         "/trailing", "/stacked", "/duplicate", "/br"):
                check(path, "4010 0 0", verdict="trusted" if cert else "not-checked")
            if not cert:
                check("/close-gzip", "0 200 5")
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
