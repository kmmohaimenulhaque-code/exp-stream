#!/usr/bin/env python3
"""Berkelium Chess engine API (Stockfish derivative, GPLv3).
GET /health, GET / (credit), POST /move {fen, elo|null, movetime_ms}
-> {bestmove, san, eval_cp, mate, engine}
Stdlib only. One engine process, lock-serialised. Threads=1 Hash=64 for 512MB.
"""
import json, os, subprocess, threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ENGINE = os.environ.get("ENGINE_PATH", "/app/stockfish")
PORT = int(os.environ.get("PORT", "10000"))
LOCK = threading.Lock()
PROC = None

def start_engine():
    global PROC
    PROC = subprocess.Popen([ENGINE], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                            text=True, bufsize=1)
    send("uci"); read_until("uciok")
    send("setoption name Threads value 1")
    send("setoption name Hash value 64")
    send("isready"); read_until("readyok")

def send(cmd):
    PROC.stdin.write(cmd + "\n"); PROC.stdin.flush()

def read_until(prefix):
    lines = []
    while True:
        line = PROC.stdout.readline()
        if not line:
            raise RuntimeError("engine died")
        lines.append(line.strip())
        if line.startswith(prefix):
            return lines

def best_move(fen, elo, movetime_ms):
    with LOCK:
        if PROC is None or PROC.poll() is not None:
            start_engine()
        if elo:
            send("setoption name UCI_LimitStrength value true")
            send(f"setoption name UCI_Elo value {int(elo)}")
        else:
            send("setoption name UCI_LimitStrength value false")
        send(f"position fen {fen}")
        send(f"go movetime {int(movetime_ms)}")
        eval_cp, mate = None, None
        while True:
            line = PROC.stdout.readline()
            if not line:
                raise RuntimeError("engine died during search")
            parts = line.split()
            if line.startswith("info") and "score" in parts:
                i = parts.index("score")
                if i + 2 < len(parts):
                    if parts[i+1] == "cp":
                        eval_cp = int(parts[i+2]); mate = None
                    elif parts[i+1] == "mate":
                        mate = int(parts[i+2]); eval_cp = None
            if line.startswith("bestmove"):
                return parts[1], eval_cp, mate

class H(BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass
    def reply(self, code, obj):
        body = json.dumps(obj).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Access-Control-Allow-Origin", "*")
        self.send_header("Access-Control-Allow-Headers", "Content-Type")
        self.send_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)
    def do_OPTIONS(self):
        self.reply(204, {})
    def do_GET(self):
        if self.path.startswith("/health"):
            self.reply(200, {"ok": True, "engine": "Berkelium Chess (Stockfish derivative)"})
        else:
            self.reply(200, {"name": "Berkelium Chess (Stockfish derivative)",
                             "license": "GPLv3",
                             "source": "https://github.com/official-stockfish/Stockfish",
                             "usage": "POST /move {fen, elo|null, movetime_ms}"})
    def do_POST(self):
        if not self.path.startswith("/move"):
            return self.reply(404, {"error": "not found"})
        try:
            data = json.loads(self.rfile.read(int(self.headers.get("Content-Length", 0))))
            fen = str(data["fen"])
            elo = data.get("elo")
            if elo is not None:
                elo = max(1320, min(3190, int(elo)))
            movetime = max(50, min(5000, int(data.get("movetime_ms", 1000))))
            if len(fen) > 200 or any(c in fen for c in "\n\r;"):
                return self.reply(400, {"error": "bad fen"})
            move, eval_cp, mate = best_move(fen, elo, movetime)
            self.reply(200, {"bestmove": move, "eval_cp": eval_cp, "mate": mate,
                             "elo": elo, "engine": "Berkelium Chess (Stockfish derivative)"})
        except Exception as e:
            self.reply(500, {"error": str(e)})

if __name__ == "__main__":
    start_engine()
    print(f"listening on {PORT}", flush=True)
    ThreadingHTTPServer(("0.0.0.0", PORT), H).serve_forever()
