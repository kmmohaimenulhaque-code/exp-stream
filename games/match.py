import chess, chess.engine, sys, os
BIN=os.path.expanduser('~/workspace/berkelium-chess/engine/src/stockfish')
opening=sys.argv[1].split(',') if sys.argv[1] else []
me=chess.engine.SimpleEngine.popen_uci(BIN); me.configure({'Threads':4,'Hash':256})
berk=chess.engine.SimpleEngine.popen_uci(BIN); berk.configure({'Threads':1,'Hash':64})
board=chess.Board(); sans=[]
for san in opening:
    mv=board.parse_san(san); sans.append(board.san(mv)); board.push(mv)
while not board.is_game_over(claim_draw=True) and len(sans)<200:
    mine=(board.turn==chess.WHITE)==(sys.argv[2]=='white'); eng,t=(me,1.0) if mine else (berk,0.3)
    r=eng.play(board,chess.engine.Limit(time=t))
    sans.append(board.san(r.move)); board.push(r.move)
print('RESULT',board.result(claim_draw=True),'moves',(len(sans)+1)//2)
print(' '.join(f"{i//2+1}.{s}" if i%2==0 else s for i,s in enumerate(sans)))
me.quit(); berk.quit()
