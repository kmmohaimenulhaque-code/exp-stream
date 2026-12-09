#!/usr/bin/env python3
import json, sys, urllib.request
sys.path.insert(0, "/opt/muse/skills/custom-connector-setup/bin")
from dynamic_credentials import add_surrogate_to_request, read_json_response
BASE="https://www.kaggle.com/api/v1"
path=sys.argv[1]; out=sys.argv[2] if len(sys.argv)>2 else None
req=urllib.request.Request(BASE+path, method="GET")
add_surrogate_to_request(req,"custom.kaggle",allowed_hosts=["www.kaggle.com"])
with urllib.request.urlopen(req,timeout=120) as r:
    print("status",r.status,"ctype",r.headers.get("Content-Type"),"len",r.headers.get("Content-Length"),"final",r.geturl()[:200])
    data=r.read()
print("bytes",len(data))
if out:
    open(out,"wb").write(data)
    print("wrote",out)
