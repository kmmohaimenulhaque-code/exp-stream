#!/usr/bin/env python3
"""Generate kaggle_train_run1.ipynb + push payload."""
import json, pathlib
HERE = pathlib.Path(__file__).parent

CODE = r'''
import hashlib, json, os, shutil, subprocess, sys, time, urllib.request
T0 = time.time()
OUT = "/kaggle/working/berkelium_nnue_run1"
os.makedirs(OUT, exist_ok=True)
summary = {"stage": "start"}
def save():
    summary["elapsed_s"] = round(time.time() - T0, 1)
    with open(f"{OUT}/summary.json", "w") as f: json.dump(summary, f, indent=2)
    print("SUMMARY", json.dumps(summary), flush=True)
def run(cmd, cwd=None, check=True):
    print("+", " ".join(cmd), flush=True)
    p = subprocess.run(cmd, cwd=cwd, text=True)
    if check and p.returncode != 0:
        summary.update(stage="failed", failed_cmd=" ".join(cmd), returncode=p.returncode); save()
        raise SystemExit(f"command failed {p.returncode}: {cmd}")
    return p.returncode
def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 22), b""): h.update(chunk)
    return h.hexdigest()
def download(url, path):
    if os.path.exists(path) and os.path.getsize(path) > 0:
        print("exists", path, os.path.getsize(path)); return
    print("downloading", url, "->", path, flush=True)
    run(["curl","-L","--fail","--retry","3","-A","Mozilla/5.0","-o",path,url])
    print("downloaded", path, os.path.getsize(path), flush=True)

print(subprocess.run(["nvidia-smi","-L"], capture_output=True, text=True).stdout)
import torch
print("torch", torch.__version__, "cuda", torch.cuda.is_available(), torch.cuda.device_count())
assert torch.cuda.is_available()
summary["gpus"] = [torch.cuda.get_device_name(i) for i in range(torch.cuda.device_count())]

# deps (torch already in image)
run([sys.executable,"-m","pip","install","-q","tyro","schedulefree","psutil","matplotlib","tensorboard","scipy","torchmetrics>=1.8.2","python-chess==0.31.4"])

# trainer pinned
if not os.path.exists("/kaggle/working/nnue-pytorch"):
    run(["git","clone","-q","https://github.com/official-stockfish/nnue-pytorch.git","/kaggle/working/nnue-pytorch"])
run(["git","checkout","-q","4582ecc6542b10e603db24b5c930abc2018e6271"], cwd="/kaggle/working/nnue-pytorch")
NN = "/kaggle/working/nnue-pytorch"
FEAT = "Full_Threats+PP_3Wide+K32H3^"

# ---- Gate 0: round-trip shipped net ----
summary["stage"] = "gate0"; save()
net = f"{OUT}/nn-6abd563d6cfa.nnue"
try:
    download("https://data.stockfishchess.org/nn/nn-6abd563d6cfa.nnue", net)
except SystemExit:
    if os.path.exists(net): os.remove(net)
    download("https://tests.stockfishchess.org/api/nn/nn-6abd563d6cfa.nnue", net)
h = sha256(net); print("base net sha256", h, "size", os.path.getsize(net))
assert h.startswith("6abd563d6cfa"), "base net hash mismatch"
run([sys.executable,"serialize.py",net,f"{OUT}/base.pt","--features",FEAT], cwd=NN)
run([sys.executable,"serialize.py",f"{OUT}/base.pt",f"{OUT}/roundtrip.nnue","--features",FEAT], cwd=NN)
rt = f"{OUT}/roundtrip.nnue"
a, b = open(net,"rb").read(), open(rt,"rb").read()
diff = sum(1 for x,y in zip(a,b) if x!=y)
summary["gate0"] = {"base_size": len(a), "roundtrip_size": len(b),
  "base_sha256": h, "roundtrip_sha256": sha256(rt),
  "byte_diff": diff, "byte_diff_frac": diff/max(len(a),1),
  "exact_match": a==b}
print("GATE0", summary["gate0"], flush=True)
if abs(len(a)-len(b)) > 0.01*len(a):
    summary["stage"]="gate0_failed_size"; save(); raise SystemExit("Gate 0 FAILED: size mismatch, not training")
summary["stage"]="gate0_passed"; save()

# ---- compile data loader ----
run(["bash","./setup_script.sh"], cwd=NN)
summary["stage"]="loader_built"; save()

# ---- data: fishpack32 (official-stockfish/master-binpacks, ODbL) ----
os.makedirs("/kaggle/working/data", exist_ok=True)
data = "/kaggle/working/data/fishpack32.binpack"
download("https://huggingface.co/datasets/official-stockfish/master-binpacks/resolve/main/fishpack32.binpack", data)
data2 = "/kaggle/working/data/farseerT76.binpack"
download("https://huggingface.co/datasets/official-stockfish/master-binpacks/resolve/main/farseerT76.binpack", data2)
summary["data"] = {"source":"huggingface.co/datasets/official-stockfish/master-binpacks fishpack32+farseerT76 (ODbL-1.0)",
                   "bytes": os.path.getsize(data)+os.path.getsize(data2)}
assert os.path.getsize(data) > 5_000_000_000 and os.path.getsize(data2) > 5_000_000_000
summary["stage"]="data_ready"; save()

# ---- train / fine-tune, capped ~80 min ----
summary["stage"]="training"; save()
cmd = [sys.executable,"train.py",data,data2,
  "--gpus","0,1","--batch-size","65536","--epoch-size","67108864",
  "--max-epochs","80","--max-time","00:07:00:00","--save-top-k","2","--num-workers","2",
  "--validation-size","1048576","--network-save-period","4",
  "--default-root-dir",f"{OUT}/train",
  "--resume-from-model",f"{OUT}/base.pt",
  "--features",FEAT,"--l1","1024","--l2","32","--l3","32",
  "--seed","42","--lr","0.0001","--start-lambda","1.0","--end-lambda","0.7"]
summary["train_cmd"] = " ".join(cmd); save()
with open(f"{OUT}/train.log","w") as log:
    p = subprocess.run(cmd, cwd=NN, stdout=log, stderr=subprocess.STDOUT, text=True)
summary["train_returncode"] = p.returncode
print(open(f"{OUT}/train.log").read()[-6000:], flush=True)

# ---- export final net from newest checkpoint / snapshot ----
import glob
cands = sorted(glob.glob(f"{OUT}/train/**/*.nnue", recursive=True) + glob.glob(f"{OUT}/train/**/*.ckpt", recursive=True),
               key=lambda p: os.path.getmtime(p))
print("train artifacts:", cands)
summary["train_artifacts"] = cands
final = f"{OUT}/berkelium-run1.nnue"
ckpts = [c for c in cands if c.endswith(".ckpt")]
nnues = [c for c in cands if c.endswith(".nnue")]
if ckpts:
    run([sys.executable,"serialize.py",ckpts[-1],final,"--features",FEAT,
         "--description","Berkelium Chess run1 fine-tune of nn-6abd563d6cfa on fishpack32 (nnue-pytorch 4582ecc, Kaggle T4x2)"], cwd=NN, check=False)
if not os.path.exists(final) and nnues:
    shutil.copy(nnues[-1], final)
if os.path.exists(final):
    summary["final_net"] = {"path": final, "bytes": os.path.getsize(final), "sha256": sha256(final)}
    summary["stage"] = "complete"
else:
    summary["stage"] = "no_net_exported"
save()
print("DONE", summary["stage"])
'''

nb = {"cells":[
 {"cell_type":"markdown","id":"md1","metadata":{},"source":[
   "# Berkelium Chess NNUE run 1 (Kaggle T4x2)\n","\n",
   "Gate 0 round-trip of shipped net, then fine-tune on fishpack32.binpack\n",
   "(official-stockfish/master-binpacks, ODbL-1.0) with nnue-pytorch @4582ecc.\n",
   "Up to 7h training (Kaggle 12h session), checkpoints every 4 epochs. No Elo claim; SPRT gate after."]},
 {"cell_type":"code","id":"code1","metadata":{},"execution_count":None,"outputs":[],
  "source":[l+"\n" for l in CODE.strip().splitlines()]}],
 "metadata":{"kernelspec":{"display_name":"Python 3","language":"python","name":"python3"},
             "language_info":{"name":"python","version":"3.13"}},
 "nbformat":4,"nbformat_minor":5}

(HERE/"kaggle_train_run1.ipynb").write_text(json.dumps(nb, indent=1))
payload = {"slug":"kmmohaimenulhaque/berkelium-nnue-train-run1",
 "newTitle":"Berkelium NNUE train run1",
 "text":json.dumps(nb), "language":"python","kernelType":"notebook",
 "isPrivate":True,"enableGpu":True,"enableInternet":True,
 "datasetDataSources":[],"competitionDataSources":[],"kernelDataSources":[],"modelDataSources":[]}
(HERE/"kaggle_train_push_payload.json").write_text(json.dumps(payload))
print("wrote notebook + payload", len(json.dumps(nb)))
