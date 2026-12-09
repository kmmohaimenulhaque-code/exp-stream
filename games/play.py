import chess, chess.engine, json, sys, os
STATE=os.path.expanduser('~/workspace/berkelium-chess/games/game.json')
moves=json.load(open(STATE)) if os.path.exists(STATE) else []
board=chess.Board()
for m in moves: board.push_uci(m)
eng=chess.engine.SimpleEngine.popen_uci(os.path.expanduser('~/workspace/berkelium-chess/engine/src/stockfish'))
eng.configure({'Threads':2,'Hash':128})
for san in sys.argv[1:]:
    if board.is_game_over(): break
    try: mv=board.parse_san(san)
    except Exception as e: print('ILLEGAL',san,board.fen()); break
    print('Muse',board.san(mv)); board.push(mv); moves.append(mv.uci())
    if board.is_game_over(): break
    r=eng.play(board,chess.engine.Limit(time=1.0))
    print('Berkelium',board.san(r.move)); board.push(r.move); moves.append(r.move.uci())
json.dump(moves,open(STATE,'w'))
print(board); print(board.fen()); print('result',board.result() if board.is_game_over() else 'ongoing')
eng.quit()
