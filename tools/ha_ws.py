# Minimal Home Assistant websocket client for the HAOS SSH add-on shell.
# Usage:  cat tools/ha_ws.py my_script.py | ssh <user>@<ha-host> 'bash -lc "python3 -"'
# my_script.py uses:  w = WS(); w.call("get_states"); w.call("call_service", domain=..., service=..., ...)
# Auth: $SUPERVISOR_TOKEN (set in the add-on shell); no secrets in this file.
import json
import socket,os,base64,json,struct
class WS:
 def __init__(s):
  s.s=socket.create_connection(("supervisor",80),60);k=base64.b64encode(os.urandom(16)).decode()
  s.s.sendall(("GET /core/websocket HTTP/1.1\r\nHost: supervisor\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: %s\r\nSec-WebSocket-Version: 13\r\n\r\n"%k).encode())
  s.f=s.s.makefile('rb')
  h=s.f.readline()
  assert b'101' in h,h
  while s.f.readline().strip():pass
  s.i=0;s.recv();s.send({"type":"auth","access_token":os.environ["SUPERVISOR_TOKEN"]});r=s.recv();assert r["type"]=="auth_ok",r
 def send(s,o):
  d=json.dumps(o).encode();m=os.urandom(4);n=len(d)
  h=b'\x81'+(bytes([128|n]) if n<126 else bytes([254])+struct.pack('>H',n) if n<65536 else bytes([255])+struct.pack('>Q',n))
  s.s.sendall(h+m+bytes(b^m[i%4] for i,b in enumerate(d)))
 def recv(s):
  buf=b''
  while 1:
   a,b=s.f.read(2);n=b&127
   if n==126:n=struct.unpack('>H',s.f.read(2))[0]
   elif n==127:n=struct.unpack('>Q',s.f.read(8))[0]
   p=s.f.read(n)
   if a&15 in(9,10):continue
   if a&15==8:raise Exception(p)
   buf+=p
   if a&128:return json.loads(buf)
 def call(s,t,**k):
  s.i+=1;s.send(dict(id=s.i,type=t,**k))
  while 1:
   r=s.recv()
   if r.get("id")==s.i and r["type"]=="result":
    if not r["success"]:raise Exception(r)
    return r["result"]
