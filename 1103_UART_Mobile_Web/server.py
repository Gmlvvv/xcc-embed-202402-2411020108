#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""STM32 DHT11 Web Gateway
串口收 ENV/ERR/ACK -> 内存缓存 -> HTTP 8765 网页 -> 支持校时下发 TIME
"""
import argparse
import json
import threading
import time
from datetime import datetime

import serial
from serial.tools import list_ports
from flask import Flask, Response

BAUD = 115200
STALE_S = 7.0          # 超过 7 秒无有效样本 -> 过期
MAX_HIS = 180          # 历史最多 180 条，重启不保留
SYNC_TIMEOUT = 5.0     # 等待 ACK 超时

lock = threading.Lock()
S = {
    "temp": None, "humi": None, "valid": False, "sensor_err": False,
    "last_ts": 0.0, "history": [], "connected": False, "port": "",
    "sync": "idle", "sync_msg": "", "sync_ts": 0.0,
    "frames": 0, "errs": 0,
}


class Gateway:
    def __init__(self, port):
        self.port = port
        self.ser = None
        self.wlock = threading.Lock()
        self.stop = threading.Event()

    def start(self):
        threading.Thread(target=self._run, daemon=True).start()

    def _run(self):
        while not self.stop.is_set():
            try:
                ser = serial.Serial(self.port, BAUD, timeout=1)
                self.ser = ser
                with lock:
                    S["connected"] = True
                    S["port"] = self.port
                ser.reset_input_buffer()
                while not self.stop.is_set():
                    raw = ser.readline()
                    if raw:
                        self._handle(raw.decode("ascii", "ignore").strip())
            except Exception:
                with lock:
                    S["connected"] = False
                    if S["sync"] == "queued":
                        S["sync"] = "fail"
                        S["sync_msg"] = "串口断开，校时未完成"
                self.ser = None
                time.sleep(1.5)

    def _handle(self, text):
        if not text:
            return
        if text.startswith("ENV:"):
            try:
                a, b = text[4:].split(",")[:2]
                temp, humi = float(a), float(b)
            except Exception:
                return
            now = time.time()
            with lock:
                S["temp"], S["humi"] = temp, humi
                S["valid"], S["sensor_err"] = True, False
                S["last_ts"] = now
                S["frames"] += 1
                S["history"].append([now, temp, humi])
                if len(S["history"]) > MAX_HIS:
                    S["history"] = S["history"][-MAX_HIS:]
        elif "ERR:CMD" in text:
            with lock:
                S["errs"] += 1
                if S["sync"] == "queued":
                    S["sync"] = "fail"
                    S["sync_msg"] = "校时被拒绝：时间非法（板子回 ERR:CMD）"
        elif text.startswith("ERR"):
            with lock:
                S["sensor_err"] = True
                S["errs"] += 1
        elif text.startswith("ACK"):
            with lock:
                if S["sync"] == "queued":
                    S["sync"] = "ok"
                    S["sync_msg"] = "校时成功（板子已回 ACK）"

    def send_time(self):
        now = datetime.now()
        cmd = "TIME:%04d-%02d-%02d %02d:%02d:%02d\r\n" % (
            now.year, now.month, now.day, now.hour, now.minute, now.second)
        with self.wlock:
            if self.ser is None:
                return False, "设备未连接"
            self.ser.write(cmd.encode("ascii"))
        return True, cmd.strip()


app = Flask(__name__)
GW = None


@app.route("/")
def index():
    return Response(HTML, mimetype="text/html")


@app.route("/api/status")
def api_status():
    with lock:
        if S["sync"] == "queued" and time.time() - S["sync_ts"] > SYNC_TIMEOUT:
            S["sync"] = "fail"
            S["sync_msg"] = "超时未收到 ACK，校时失败"
        now = time.time()
        stale = (now - S["last_ts"] > STALE_S) if S["valid"] else True
        upd = datetime.fromtimestamp(S["last_ts"]).strftime("%H:%M:%S") if S["valid"] else "--"
        payload = {
            "temp": S["temp"], "humi": S["humi"], "valid": S["valid"],
            "stale": stale, "sensor_err": S["sensor_err"],
            "connected": S["connected"], "port": S["port"],
            "updated": upd,
            "age": round(now - S["last_ts"], 1) if S["valid"] else None,
            "history": S["history"][-60:],
            "sync": S["sync"], "sync_msg": S["sync_msg"],
            "frames": S["frames"], "errs": S["errs"],
        }
    return Response(json.dumps(payload, ensure_ascii=False), mimetype="application/json")


@app.route("/api/sync", methods=["POST"])
def api_sync():
    with lock:
        if not S["connected"]:
            return Response('{"result":"offline","msg":"设备未连接，无法校时"}',
                            status=503, mimetype="application/json")
        S["sync"], S["sync_msg"], S["sync_ts"] = "queued", "已下发，等待板子确认…", time.time()
    ok, msg = GW.send_time()
    if not ok:
        with lock:
            S["sync"], S["sync_msg"] = "fail", msg
        return Response('{"result":"error"}', status=503, mimetype="application/json")
    return Response('{"result":"queued"}', status=202, mimetype="application/json")


HTML = """<!DOCTYPE html>
<html lang="zh-CN"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>STM32 DHT11 网关</title>
<style>
*{box-sizing:border-box;margin:0;padding:0}
body{min-height:100vh;padding:16px;color:#e8f1ff;
background:radial-gradient(900px 500px at 50% -10%,#0e2338,#060a11 65%);
font-family:-apple-system,"Segoe UI","Microsoft YaHei",sans-serif}
.wrap{max-width:520px;margin:0 auto}
h1{font-size:18px;letter-spacing:2px;color:#7fd3ff;font-weight:600}
.sub{font-size:12px;color:#6d8299;margin:4px 0 16px}
.grid{display:grid;grid-template-columns:1fr 1fr;gap:12px}
.card{background:linear-gradient(180deg,#111c2b,#0c141f);border:1px solid #1c2b3e;
border-radius:14px;padding:14px 16px;box-shadow:inset 0 0 24px #0af1,0 8px 20px #0006}
.lab{font-size:12px;color:#7d93ab;letter-spacing:1px}
.big{font-size:46px;font-weight:700;line-height:1.1;margin-top:6px;
font-variant-numeric:tabular-nums;color:#eaf6ff;text-shadow:0 0 18px #21a7ff55}
.unit{font-size:16px;color:#7d93ab;margin-left:4px}
.row{margin-top:12px;background:#0c141f;border:1px solid #1c2b3e;border-radius:14px;padding:14px 16px}
.kv{display:flex;justify-content:space-between;font-size:14px;padding:5px 0}
.pill{display:inline-block;padding:3px 10px;border-radius:20px;font-size:13px;font-weight:600}
#trend{width:100%;height:90px;margin-top:8px;display:block}
button{width:100%;margin-top:14px;padding:15px;border:0;border-radius:14px;cursor:pointer;
font-size:17px;font-weight:700;letter-spacing:2px;color:#04121f;
background:linear-gradient(90deg,#48d8ff,#2f8dff);box-shadow:0 6px 20px #2f8dff55}
button:active{transform:translateY(1px)}
.msg{margin-top:10px;font-size:13px;color:#9fb4c9;min-height:18px}
.foot{margin-top:14px;font-size:11px;color:#5a708a;line-height:1.7}
</style></head><body><div class="wrap">
<h1>STM32 DHT11 MONITOR</h1>
<div class="sub">USART1 &rarr; 电脑网关 &rarr; HTTP 8765</div>
<div class="grid">
<div class="card"><div class="lab">TEMPERATURE</div>
<div class="big"><span id="t">--</span><span class="unit">&deg;C</span></div></div>
<div class="card"><div class="lab">HUMIDITY</div>
<div class="big"><span id="h">--</span><span class="unit">%</span></div></div>
</div>
<div class="row">
<div class="kv"><span>状态</span><span id="st" class="pill">连接中…</span></div>
<div class="kv"><span>数据接收时间</span><span id="up">--</span></div>
<div class="kv"><span>数据新鲜度</span><span id="age">--</span></div>
<div class="kv"><span>串口</span><span id="port">--</span></div>
<svg id="trend" viewBox="0 0 300 90" preserveAspectRatio="none">
<polyline id="line" fill="none" stroke="#31e08b" stroke-width="2" points=""></polyline></svg>
</div>
<button id="btn">校 时</button>
<div class="msg" id="msg"></div>
<div class="foot">温湿度为板载 DHT11 实测；接收时间是电脑系统时间，LCD 上是 TIM6 软件时钟，两个独立时基，校时后二者同步。</div>
</div>
<script>
var T=document.getElementById('t'),H=document.getElementById('h'),
ST=document.getElementById('st'),UP=document.getElementById('up'),
AGE=document.getElementById('age'),PORT=document.getElementById('port'),
LINE=document.getElementById('line'),MSG=document.getElementById('msg'),
BTN=document.getElementById('btn');
function paint(txt,color){ST.textContent=txt;ST.style.background=color+'22';ST.style.color=color;}
async function tick(){
 var d;
 try{var r=await fetch('/api/status',{cache:'no-store'});d=await r.json();}
 catch(e){paint('服务不可用','#ff5c5c');return;}
 T.textContent=(d.temp===null)?'--':d.temp.toFixed(0);
 H.textContent=(d.humi===null)?'--':d.humi.toFixed(0);
 UP.textContent=d.updated;PORT.textContent=d.port||'--';
 AGE.textContent=(d.age===null)?'无数据':d.age+' 秒前';
 if(!d.connected){paint('设备离线（串口断开）','#ff5c5c');}
 else if(d.stale){paint('数据过期（>7 秒无有效样本）','#ffb020');}
 else if(d.sensor_err){paint('传感器异常，保留上次读数','#ffb020');}
 else{paint('正常','#31e08b');}
 if(d.history&&d.history.length>1){
  var n=d.history.length,pts=[];
  for(var i=0;i<n;i++){
   var x=i*(300/(n-1));
   var y=90-(d.history[i][1]-10)*2;
   pts.push(x.toFixed(1)+','+Math.max(2,Math.min(88,y)).toFixed(1));
  }
  LINE.setAttribute('points',pts.join(' '));
 }else{LINE.setAttribute('points','');}
 if(d.sync==='queued'){MSG.style.color='#7fd3ff';MSG.textContent=d.sync_msg;BTN.disabled=true;}
 else if(d.sync==='ok'){MSG.style.color='#31e08b';MSG.textContent=d.sync_msg;BTN.disabled=false;}
 else if(d.sync==='fail'){MSG.style.color='#ff5c5c';MSG.textContent=d.sync_msg;BTN.disabled=false;}
 else{MSG.style.color='#9fb4c9';MSG.textContent='';BTN.disabled=false;}
}
BTN.onclick=async function(){
 MSG.style.color='#7fd3ff';MSG.textContent='已提交排队…';BTN.disabled=true;
 try{
  var r=await fetch('/api/sync',{method:'POST'});var j=await r.json();
  if(r.status===202){MSG.textContent='HTTP 202 已排队，等待 ACK…';}
  else{MSG.style.color='#ff5c5c';MSG.textContent=(j.msg||'校时失败');BTN.disabled=false;}
 }catch(e){MSG.style.color='#ff5c5c';MSG.textContent='服务不可用';BTN.disabled=false;}
};
tick();setInterval(tick,1000);
</script></body></html>
"""


def pick_port():
    for p in list_ports.comports():
        if p.vid is not None or "USB" in p.description.upper():
            return p.device
    return None


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--port")
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--host", default="0.0.0.0")
    ap.add_argument("--http-port", type=int, default=8765)
    a = ap.parse_args()

    if a.list:
        for p in list_ports.comports():
            print(p.device, "|", p.description)
        raise SystemExit(0)

    port = a.port or pick_port()
    if not port:
        print("未找到串口，请用 --port COMx 指定")
        raise SystemExit(1)

    print("串口:", port)
    print("网页: http://127.0.0.1:%d" % a.http_port)

    GW = Gateway(port)
    GW.start()
    app.run(host=a.host, port=a.http_port, threaded=True, use_reloader=False)
