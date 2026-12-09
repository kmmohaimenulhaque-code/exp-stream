#!/usr/bin/env python3
"""Berkelium Chess (Stockfish derivative) - playable web board.

Stdlib HTTP server + python-chess for rules, UCI subprocess for the engine.
GPLv3: engine is Stockfish with a rebrand patch, see README/Dockerfile.
"""
import json, os, subprocess, threading, uuid
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlparse, parse_qs
import chess

ENGINE = os.environ.get("ENGINE_PATH", "/app/stockfish")
PORT = int(os.environ.get("PORT", "7860"))

class Engine:
    def __init__(self, path):
        self.proc = subprocess.Popen([path], stdin=subprocess.PIPE,
                                     stdout=subprocess.PIPE, text=True, bufsize=1)
        self.lock = threading.Lock()
        self._send("uci"); self._until("uciok")
        self._send("setoption name Threads value 2")
        self._send("setoption name Hash value 128")
        self._send("isready"); self._until("readyok")
    def _send(self, s): self.proc.stdin.write(s + "\n"); self.proc.stdin.flush()
    def _until(self, token):
        while True:
            line = self.proc.stdout.readline()
            if not line: raise RuntimeError("engine died")
            if line.startswith(token): return line.strip()
    def best_move(self, board, elo):
        with self.lock:
            if elo:  # limited strength
                self._send("setoption name UCI_LimitStrength value true")
                self._send(f"setoption name UCI_Elo value {elo}")
                movetime = 300
            else:    # full strength
                self._send("setoption name UCI_LimitStrength value false")
                movetime = 1000
            self._send("ucinewgame")
            moves = " ".join(m.uci() for m in board.move_stack)
            self._send("position startpos" + (f" moves {moves}" if moves else ""))
            self._send(f"go movetime {movetime}")
            line = self._until("bestmove")
            return line.split()[1]

engine = Engine(ENGINE)
sessions = {}
sessions_lock = threading.Lock()

def state(s):
    b = s["board"]
    status = "playing"
    if s.get("resigned"): status = "resigned"
    elif b.is_checkmate(): status = "checkmate"
    elif b.is_stalemate(): status = "stalemate"
    elif b.is_insufficient_material(): status = "draw (insufficient material)"
    elif b.is_seventyfive_moves(): status = "draw (75-move rule)"
    elif b.is_fivefold_repetition(): status = "draw (repetition)"
    hist, tmp = [], chess.Board()
    for m in b.move_stack:
        hist.append(tmp.san(m)); tmp.push(m)
    return {
        "session": s["id"], "fen": b.fen(), "turn": "white" if b.turn else "black",
        "player_color": s["color"], "elo": s["elo"], "status": status,
        "check": b.is_check(),
        "legal_moves": [m.uci() for m in b.legal_moves] if status == "playing" else [],
        "history": hist,
        "last_move": b.peek().uci() if b.move_stack else None,
        "result": b.result() if b.is_game_over() else ("0-1" if s.get("resigned") and s["color"] == "white"
                  else "1-0" if s.get("resigned") else None),
    }

def engine_reply(s):
    b = s["board"]
    if b.is_game_over() or s.get("resigned"): return
    uci = engine.best_move(b, s["elo"])
    move = chess.Move.from_uci(uci)
    assert move in b.legal_moves, f"engine illegal move {uci} in {b.fen()}"
    b.push(move)

def new_session(color, elo):
    s = {"id": uuid.uuid4().hex, "board": chess.Board(),
         "color": color if color in ("white", "black") else "white",
         "elo": int(elo) if elo else None, "resigned": False}
    if s["elo"] is not None:
        s["elo"] = max(1320, min(3190, s["elo"]))
    with sessions_lock: sessions[s["id"]] = s
    if s["color"] == "black": engine_reply(s)
    return s

PAGE = r"""<!DOCTYPE html><html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Berkelium Chess (Stockfish derivative)</title>
<style>
body{font-family:system-ui,sans-serif;background:#161512;color:#e8e6e3;margin:0;padding:16px;text-align:center}
h1{font-size:22px;margin:4px}.sub{color:#aaa;font-size:13px;margin-bottom:12px}
#wrap{display:flex;gap:16px;justify-content:center;flex-wrap:wrap;align-items:flex-start}
#board{display:grid;grid-template-columns:repeat(8,56px);grid-template-rows:repeat(8,56px);
 border:3px solid #555;border-radius:4px;overflow:hidden;user-select:none}
.sq{display:flex;align-items:center;justify-content:center;font-size:40px;cursor:pointer;position:relative}
.light{background:#f0d9b5}.dark{background:#b58863}
.sel{outline:3px solid #e6c619;outline-offset:-3px}
.target::after{content:"";position:absolute;width:16px;height:16px;border-radius:50%;background:rgba(20,85,30,.55)}
.last{background:#e6c619 !important}
.w{color:#fff;text-shadow:0 1px 2px #000}.b{color:#111;text-shadow:0 1px 1px #888}
#side{text-align:left;min-width:220px;max-width:300px}
button,select{font-size:15px;padding:7px 12px;margin:3px;border-radius:6px;border:1px solid #555;background:#2a2926;color:#e8e6e3;cursor:pointer}
button:hover{background:#3a3936}
#status{font-size:17px;font-weight:600;margin:10px 0;min-height:22px}
#moves{font-family:monospace;font-size:14px;line-height:1.7;max-height:300px;overflow:auto}
@media(max-width:560px){#board{grid-template-columns:repeat(8,11.5vw);grid-template-rows:repeat(8,11.5vw)}.sq{font-size:8vw}}
</style></head><body>
<h1>♟️ Berkelium Chess</h1>
<div class="sub">Berkelium Chess (Stockfish derivative) · GPLv3 ·
<a href="https://github.com/official-stockfish/Stockfish" style="color:#8ab4f8">Stockfish source</a> ·
rebrand patch in this Space repo</div>
<div id="wrap"><div id="board"></div><div id="side">
<label>Play as <select id="color"><option value="white">White</option><option value="black">Black</option></select></label><br>
<label>Difficulty <select id="elo">
<option value="1320">1320</option><option value="1600">1600</option>
<option value="2000" selected>2000</option><option value="2400">2400</option>
<option value="2800">2800</option><option value="3190">3190</option>
<option value="">Full Strength 🔥</option></select></label><br>
<button onclick="newGame()">New game</button>
<button onclick="undo()">Undo</button>
<button onclick="resign()">Resign</button>
<div id="status">Loading…</div><div id="moves"></div>
</div></div>
<script>
const PIECES={k:'♚',q:'♛',r:'♜',b:'♝',n:'♞',p:'♟'};
let S=null,selected=null,busy=false;
async function api(path,body){const r=await fetch(path,{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(body||{})});return r.json()}
function parseFen(fen){const rows=fen.split(' ')[0].split('/');const b={};
 rows.forEach((row,r)=>{let f=0;for(const c of row){if(/\d/.test(c))f+=+c;else{b['abcdefgh'[f]+(8-r)]=c;f++}}});return b}
function render(){
 const board=document.getElementById('board');board.innerHTML='';
 const pieces=parseFen(S.fen),flip=S.player_color==='black';
 const targets=selected?S.legal_moves.filter(m=>m.startsWith(selected)).map(m=>m.slice(2,4)):[];
 for(let i=0;i<64;i++){let r=Math.floor(i/8),f=i%8;if(flip){r=7-r;f=7-f}
  const sq='abcdefgh'[f]+(8-r),d=document.createElement('div');
  d.className='sq '+(((f+r)%2)?'dark':'light');
  if(sq===selected)d.classList.add('sel');
  if(targets.includes(sq))d.classList.add('target');
  if(S.last_move&&(sq===S.last_move.slice(0,2)||sq===S.last_move.slice(2,4)))d.classList.add('last');
  const p=pieces[sq];if(p){d.textContent=PIECES[p.toLowerCase()];d.classList.add(p===p.toUpperCase()?'w':'b')}
  d.onclick=()=>click(sq);board.appendChild(d)}
 let st;
 if(S.status!=='playing')st='Game over: '+S.status+(S.result?' · '+S.result:'');
 else if(busy)st='Engine thinking…';
 else st=(S.turn===S.player_color?'Your move':'Engine to move')+(S.check?' · check!':'');
 document.getElementById('status').textContent=st;
 let mv='';S.history.forEach((h,i)=>{if(i%2===0)mv+=(i/2+1)+'. ';mv+=h+' ';if(i%2===1)mv+='<br>'});
 document.getElementById('moves').innerHTML=mv;
}
async function click(sq){
 if(busy||!S||S.status!=='playing'||S.turn!==S.player_color)return;
 if(selected){let cand=S.legal_moves.filter(m=>m===selected+sq);
   if(!cand.length)cand=S.legal_moves.filter(m=>m===selected+sq+'q');
   if(cand.length){busy=true;selected=null;render();
     S=await api('/api/move',{session:S.session,uci:cand[0]});busy=false;render();return}}
 selected=S.legal_moves.some(m=>m.startsWith(sq))?sq:null;render();
}
async function newGame(){busy=true;selected=null;
 S=await api('/api/new',{color:document.getElementById('color').value,
   elo:document.getElementById('elo').value||null});busy=false;render()}
async function undo(){if(busy)return;S=await api('/api/undo',{session:S.session});selected=null;render()}
async function resign(){if(busy)return;S=await api('/api/resign',{session:S.session});render()}
newGame();
</script></body></html>"""

class Handler(BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def _json(self, obj, code=200):
        body = json.dumps(obj).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers(); self.wfile.write(body)
    def do_GET(self):
        if urlparse(self.path).path in ("/", "/index.html"):
            body = PAGE.encode()
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers(); self.wfile.write(body)
        elif urlparse(self.path).path == "/health":
            self._json({"ok": True, "engine": "Berkelium Chess (Stockfish derivative)"})
        else:
            self._json({"error": "not found"}, 404)
    def do_POST(self):
        try:
            data = json.loads(self.rfile.read(int(self.headers.get("Content-Length", 0))) or b"{}")
            path = urlparse(self.path).path
            if path == "/api/new":
                return self._json(state(new_session(data.get("color"), data.get("elo"))))
            with sessions_lock: s = sessions.get(data.get("session"))
            if not s: return self._json({"error": "unknown session"}, 404)
            b = s["board"]
            if path == "/api/move":
                if s.get("resigned") or b.is_game_over():
                    return self._json({"error": "game over"}, 400)
                if (b.turn == chess.WHITE) != (s["color"] == "white"):
                    return self._json({"error": "not your turn"}, 400)
                move = chess.Move.from_uci(str(data.get("uci", "")))
                if move not in b.legal_moves:
                    return self._json({"error": "illegal move"}, 400)
                b.push(move); engine_reply(s)
            elif path == "/api/undo":
                s["resigned"] = False
                for _ in range(2):
                    if b.move_stack: b.pop()
                # if player is black and board is empty of engine reply, engine moves
                if s["color"] == "black" and not b.move_stack: engine_reply(s)
            elif path == "/api/resign":
                s["resigned"] = True
            else:
                return self._json({"error": "not found"}, 404)
            self._json(state(s))
        except Exception as e:
            self._json({"error": str(e)}, 500)

if __name__ == "__main__":
    print(f"Berkelium Chess on :{PORT}, engine {ENGINE}", flush=True)
    ThreadingHTTPServer(("0.0.0.0", PORT), Handler).serve_forever()
