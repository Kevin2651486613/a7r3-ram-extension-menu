#!/usr/bin/env python3
r"""Minimal built-in FTP receiver for the A7R3 persistent FTP uploader.

The camera-side module (a7r3_ftp_sync) connects over Wi-Fi and uploads new
.ARW files with plain FTP in passive mode, per SD-card A7R3EXT\FTP.CFG:
host/port/user/pass/dir. This server accepts those uploads into a local
folder. Standard library only; safe paths (no escape from the root).
"""
import argparse
import socket
import socketserver
import sys
from pathlib import Path

ROOT = Path(".").resolve()
CFG_USER = ""
CFG_PASS = ""


def out_line(text: str) -> None:
    print(text, flush=True)


def _resolve(rel_ftp_path: str) -> Path | None:
    """Resolve an FTP path inside ROOT; None if it escapes the root."""
    p = (ROOT / rel_ftp_path.replace("/", "\\")).resolve()
    try:
        p.relative_to(ROOT)
    except ValueError:
        return None
    return p


class FtpHandler(socketserver.StreamRequestHandler):
    def __init__(self, *args, **kw):
        self.logged_in = False
        self.pending_user = ""
        self.cwd = "."  # relative to ROOT, forward slashes
        self.data_listener = None
        super().__init__(*args, **kw)

    def reply(self, code: int, text: str) -> None:
        self.wfile.write(f"{code} {text}\r\n".encode("utf-8", "replace"))

    def _cwd_path(self) -> Path:
        return (ROOT / self.cwd.replace("/", "\\")).resolve()

    def _open_data(self):
        self.data_listener.settimeout(30)
        conn, _addr = self.data_listener.accept()
        conn.settimeout(60)
        return conn

    def handle(self) -> None:
        self.reply(220, "A7R3 FTP receiver ready")
        try:
            while True:
                raw = self.rfile.readline(8192)
                if not raw:
                    return
                line = raw.decode("utf-8", "replace").strip()
                if not line:
                    continue
                parts = line.split(None, 1)
                cmd = parts[0].upper()
                arg = parts[1] if len(parts) > 1 else ""
                if not self._dispatch(cmd, arg):
                    return
        except (ConnectionError, OSError):
            return
        finally:
            if self.data_listener is not None:
                try:
                    self.data_listener.close()
                except OSError:
                    pass

    def _dispatch(self, cmd: str, arg: str) -> bool:
        """Return False to close the connection."""
        if cmd == "USER":
            self.pending_user = arg
            if CFG_USER and arg != CFG_USER:
                self.reply(530, "Login incorrect")
            elif not CFG_PASS:
                self.logged_in = True
                self.reply(230, "Login successful")
            else:
                self.reply(331, "Password required")
        elif cmd == "PASS":
            if CFG_USER and self.pending_user != CFG_USER:
                self.reply(530, "Login incorrect")
            elif CFG_PASS and arg != CFG_PASS:
                self.reply(530, "Login incorrect")
            else:
                self.logged_in = True
                self.reply(230, "Login successful")
        elif cmd == "QUIT":
            self.reply(221, "Bye")
            return False
        elif cmd == "NOOP":
            self.reply(200, "OK")
        elif cmd == "SYST":
            self.reply(215, "UNIX Type: L8")
        elif not self.logged_in:
            self.reply(530, "Please login first")
        elif cmd == "PWD" or cmd == "XPWD":
            self.reply(257, f'"{"/" + self.cwd if self.cwd != "." else "/"} "')
        elif cmd == "CWD":
            target = self.cwd if arg in ("", ".") else arg.strip("/")
            p = _resolve(target)
            if p is not None and p.is_dir():
                self.cwd = str(p.relative_to(ROOT)).replace("\\", "/")
                self.reply(250, "Directory changed")
            else:
                self.reply(550, "No such directory")
        elif cmd == "CDUP":
            parent = self._cwd_path().parent
            self.cwd = str(parent.relative_to(ROOT)).replace("\\", "/") if parent != ROOT else "."
            self.reply(250, "Directory changed")
        elif cmd == "TYPE":
            self.reply(200, "Type set")
        elif cmd == "PASV":
            ls = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
            ls.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            ls.bind((self.server.server_address[0], 0))
            ls.listen(1)
            if self.data_listener is not None:
                self.data_listener.close()
            self.data_listener = ls
            host, port = ls.getsockname()
            h = host.split(".")
            self.reply(227, f"Entering Passive Mode ({h[0]},{h[1]},{h[2]},{h[3]},{port // 256},{port % 256})")
        elif cmd == "EPSV":
            ls = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
            ls.bind((self.server.server_address[0], 0))
            ls.listen(1)
            if self.data_listener is not None:
                self.data_listener.close()
            self.data_listener = ls
            self.reply(229, f"Entering Extended Passive Mode (|||{ls.getsockname()[1]}|)")
        elif cmd in ("MKD", "XMKD"):
            p = _resolve(f"{self.cwd}/{arg}".replace("//", "/"))
            if p is None:
                self.reply(550, "Invalid path")
            elif p.exists():
                self.reply(550, "Already exists")
            else:
                p.mkdir(parents=True, exist_ok=True)
                self.reply(257, "Directory created")
        elif cmd == "STOR":
            if self.data_listener is None:
                self.reply(425, "Use PASV first")
                return True
            p = _resolve(f"{self.cwd}/{arg}".replace("//", "/"))
            if p is None:
                self.data_listener.close(); self.data_listener = None
                self.reply(550, "Invalid path")
                return True
            try:
                p.parent.mkdir(parents=True, exist_ok=True)
                self.reply(150, "Opening data connection")
                conn = self._open_data()
                total = 0
                with open(p, "wb") as fh:
                    while True:
                        chunk = conn.recv(65536)
                        if not chunk:
                            break
                        fh.write(chunk)
                        total += len(chunk)
                conn.close()
                out_line(f"[FTP] 已接收文件：{p.relative_to(ROOT)}（{total:,} 字节）")
                self.reply(226, "Transfer complete")
            except OSError as exc:
                self.reply(550, f"Transfer failed: {exc}")
            finally:
                self.data_listener.close()
                self.data_listener = None
        elif cmd == "RETR":
            p = _resolve(f"{self.cwd}/{arg}".replace("//", "/"))
            if self.data_listener is None or p is None or not p.is_file():
                self.reply(550, "No such file")
            else:
                self.reply(150, "Opening data connection")
                conn = self._open_data()
                conn.sendall(p.read_bytes())
                conn.close()
                self.data_listener.close(); self.data_listener = None
                self.reply(226, "Transfer complete")
        elif cmd == "SIZE":
            p = _resolve(f"{self.cwd}/{arg}".replace("//", "/"))
            if p is not None and p.is_file():
                self.reply(213, str(p.stat().st_size))
            else:
                self.reply(550, "No such file")
        elif cmd == "DELE":
            p = _resolve(f"{self.cwd}/{arg}".replace("//", "/"))
            if p is not None and p.is_file():
                p.unlink()
                self.reply(250, "Deleted")
            else:
                self.reply(550, "No such file")
        elif cmd in ("LIST", "NLST"):
            if self.data_listener is None:
                self.reply(425, "Use PASV first")
                return True
            self.reply(150, "Opening data connection")
            conn = self._open_data()
            lines = []
            for child in sorted(self._cwd_path().iterdir()):
                if cmd == "NLST":
                    lines.append(child.name)
                else:
                    kind = "d" if child.is_dir() else "-"
                    lines.append(f"{kind}rw-r--r-- 1 owner group {child.stat().st_size} {child.name}")
            conn.sendall(("\r\n".join(lines) + "\r\n").encode("utf-8"))
            conn.close()
            self.data_listener.close(); self.data_listener = None
            self.reply(226, "Transfer complete")
        else:
            self.reply(502, "Command not implemented")
        return True


class Server(socketserver.ThreadingTCPServer):
    daemon_threads = True
    allow_reuse_address = True


def main() -> int:
    global ROOT, CFG_USER, CFG_PASS
    ap = argparse.ArgumentParser(description="A7R3 built-in FTP receiver")
    ap.add_argument("--host", default="0.0.0.0")
    ap.add_argument("--port", type=int, default=2121)
    ap.add_argument("--root", type=Path, default=Path("ftp_uploads"))
    ap.add_argument("--user", default="")
    ap.add_argument("--pass", dest="password", default="")
    args = ap.parse_args()
    ROOT = args.root.resolve()
    ROOT.mkdir(parents=True, exist_ok=True)
    CFG_USER = args.user
    CFG_PASS = args.password
    with Server((args.host, args.port), FtpHandler) as srv:
        out_line(f"FTP_RECEIVER_READY port={args.port} root={ROOT}")
        out_line(f"[FTP] 接收服务器已启动：端口 {args.port}，接收目录 {ROOT}")
        try:
            srv.serve_forever(poll_interval=0.25)
        except KeyboardInterrupt:
            pass
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
