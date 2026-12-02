#!/usr/bin/env python
# -*- coding: utf-8 -*-
"""Spark_DHT11_Web 上位机：串口接收 → 解析 → 缓存 → HTTP 8765 给手机浏览器。

职责（与课件“上位机持续接收串口 / 一个程序拥有串口连接”一致）：
    1. 后台线程独占串口，持续读、按 LF 切行，解析 ENV / ERR / ACK / TIME / Hello World；
    2. 保存“最新有效样本 + 电脑收到它的时间 + 最近 180 条历史”，超过 7 s 没有新有效样本标为过期；
    3. 主服务只读缓存，响应 GET /、GET /api/data、POST /api/sync；
    4. 校时是一个串口事务：先发 7 个 0xFF 探测分组边界，按 N 补齐 N%7 个 0xFF，
       再发真实的 7 字节日期包，只采用实际包的 TIME 结果（HTTP 只排队并回 202）。

用法：
    py -m pip install -r requirements.txt
    py server.py --list                          # 列出可用 COM
    py server.py --port COM5 --http 8765         # 接实板
    py server.py --simulate --http 8765          # 无硬件时自测（数据标 SIMULATE）
"""
from __future__ import annotations

import argparse
import datetime as dt
import json
import math
import os
import queue
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

try:
    import serial
    from serial.tools import list_ports
except ImportError:  # pragma: no cover
    serial = None
    list_ports = None

BASE = os.path.dirname(os.path.abspath(__file__))
STATIC = os.path.join(BASE, "static")

STALE_SECONDS = 7.0          # 超过它没有有效样本 → 过期（课件 §12）
HISTORY_MAX = 180            # 课件 §10：历史最多 180 个样本
SYNC_DEADLINE = 3.0          # 整次校时事务共用 3 s 截止（课件 §14）
TEMP_RANGE = (-20.0, 80.0)   # 允许范围，超出当异常，不进界面
HUMI_RANGE = (0.0, 100.0)


# --------------------------------------------------------------------------
# 共享状态
# --------------------------------------------------------------------------
class State:
    def __init__(self, http_port=8765):
        self.lock = threading.Lock()
        self.connected = False
        self.port = ""
        self.simulated = False
        self.sensor_status = "NEVER"          # NEVER / OK / ERROR
        self.temp = None
        self.humi = None
        self.seq = None
        self.sample_time = None               # 最近有效样本的电脑接收时间
        self.rx_time = None                   # 最近一条上行消息的时间
        self.history = []                     # [(iso, temp, humi)]
        self.env_count = 0
        self.err_count = 0
        self.last_err = None
        self.ack = None
        self.sync = {"state": "idle", "detail": "", "at": None}
        self.boot_count = 0
        self.start = dt.datetime.now()
        self.http_port = http_port
        self.last_line = ""

    # ---- 给 /api/data 的快照 ----
    def snapshot(self):
        now = dt.datetime.now()
        with self.lock:
            age = None
            if self.sample_time is not None:
                age = round((now - self.sample_time).total_seconds(), 1)
            stale = (self.sample_time is None) or (age is not None and age > STALE_SECONDS)
            return {
                "connected": self.connected,
                "port": self.port,
                "simulated": self.simulated,
                "sensor_status": self.sensor_status,
                "temp": self.temp,
                "humi": self.humi,
                "seq": self.seq,
                "sample_time": self.sample_time.strftime("%Y-%m-%d %H:%M:%S") if self.sample_time else None,
                "rx_time": self.rx_time.strftime("%Y-%m-%d %H:%M:%S") if self.rx_time else None,
                "age_s": age,
                "stale": stale,
                "stale_after_s": STALE_SECONDS,
                "env_count": self.env_count,
                "err_count": self.err_count,
                "last_err": self.last_err,
                "ack": self.ack,
                "boot_count": self.boot_count,
                "sync": dict(self.sync),
                "history": self.history,
                "history_max": HISTORY_MAX,
                "last_line": self.last_line,
                "server": {
                    "http_port": self.http_port,
                    "start": self.start.strftime("%Y-%m-%d %H:%M:%S"),
                    "uptime_s": round((now - self.start).total_seconds(), 1),
                },
            }

    def set_sync(self, state, detail=""):
        with self.lock:
            self.sync = {"state": state, "detail": detail,
                         "at": dt.datetime.now().strftime("%H:%M:%S")}

    def reset_for_boot(self):
        with self.lock:
            self.boot_count += 1
            self.sync = {"state": "idle", "detail": "设备复位，旧校时结果已清除",
                         "at": dt.datetime.now().strftime("%H:%M:%S")}


# --------------------------------------------------------------------------
# 串口收发（实板 / 模拟两种实现，接口一致：read(n) / write(bytes) / close()）
# --------------------------------------------------------------------------
class RealLink:
    def __init__(self, port, baud=115200):
        self.ser = serial.Serial(port, baud, timeout=0.2)
        self.name = port

    def read(self, n=1):
        return self.ser.read(n)

    def write(self, data):
        self.ser.write(data)

    def close(self):
        try:
            self.ser.close()
        except Exception:
            pass


class SimLink:
    """无硬件自测：每 2 s 产生一条 ENV；收到 7 字节下行时回 7 条 ACK + TIME。

    只用于验证解析 / 缓存 / HTTP / 校时流程，界面上会标注 SIMULATE。
    """

    def __init__(self):
        self.name = "SIMULATE"
        self.t0 = time.time()
        self.out = queue.Queue()
        self.pos = 0
        self.bytes = bytearray()
        self.stop = False
        threading.Thread(target=self._tick, daemon=True).start()

    def _tick(self):
        seq = 0
        while not self.stop:
            seq = (seq + 1) % 256
            t = 24.0 + 2.0 * math.sin(seq / 6.0)
            h = 55.0 + 6.0 * math.cos(seq / 8.0)
            self._push("ENV,%d,%.1f,%.1f,OK\r\n" % (seq, t, h))
            time.sleep(2.0)

    def _push(self, text):
        for ch in text.encode("ascii"):
            self.out.put(bytes([ch]))

    def read(self, n=1):
        try:
            return self.out.get(timeout=0.2)
        except queue.Empty:
            return b""

    def write(self, data):
        for b in data:
            self.bytes.append(b)
            self.pos += 1
            self._push("ACK,%d\r\n" % (self.pos % 256))
            if len(self.bytes) >= 7:
                grp, self.bytes = bytes(self.bytes[:7]), bytearray()
                year = 2000 + grp[0]
                ok = (2000 <= year <= 2099 and 1 <= grp[1] <= 12 and 1 <= grp[2] <= 31
                      and 1 <= grp[3] <= 7 and grp[4] <= 23 and grp[5] <= 59 and grp[6] <= 59)
                self._push("TIME,%s\r\n" % ("OK" if ok else "INVALID"))

    def close(self):
        self.stop = True


# --------------------------------------------------------------------------
# 解析与缓存
# --------------------------------------------------------------------------
def _f(x):
    try:
        v = float(x)
    except (TypeError, ValueError):
        return None
    return v if math.isfinite(v) else None


def handle_line(state: State, line: str, events: queue.Queue):
    line = line.strip()
    if not line:
        return
    with state.lock:
        state.last_line = line
        state.rx_time = dt.datetime.now()

    if line.startswith("Hello World"):
        state.reset_for_boot()
        events.put(("BOOT", None))
        return

    parts = line.split(",")
    tag = parts[0].upper()

    if tag == "ENV":
        # ENV,<seq>,<temp>,<humi>,OK
        if len(parts) < 4:
            return
        seq = int(parts[1]) if parts[1].isdigit() else None
        temp, humi = _f(parts[2]), _f(parts[3])
        ok_flag = len(parts) >= 5 and parts[4].upper() == "OK"
        good = (ok_flag and temp is not None and humi is not None
                and TEMP_RANGE[0] <= temp <= TEMP_RANGE[1]
                and HUMI_RANGE[0] <= humi <= HUMI_RANGE[1])
        with state.lock:
            state.env_count += 1
            if good:
                now = dt.datetime.now()
                state.temp, state.humi, state.seq = temp, humi, seq
                state.sample_time = now
                state.sensor_status = "OK"
                state.history.append([now.strftime("%H:%M:%S"), temp, humi])
                if len(state.history) > HISTORY_MAX:
                    state.history = state.history[-HISTORY_MAX:]
            else:
                # 字段不合法：不进界面，但记录异常状态（不伪造读数）
                state.sensor_status = "ERROR"
        return

    if tag == "ERR":
        # ERR,DHT11,<code>
        code = parts[2] if len(parts) >= 3 else "?"
        with state.lock:
            state.err_count += 1
            state.last_err = code
            state.sensor_status = "ERROR"
        # 保留已有读数与 sample_time，不刷新“最后有效时间”
        return

    if tag == "ACK":
        with state.lock:
            try:
                state.ack = int(parts[1])
            except (IndexError, ValueError):
                pass
        events.put(("ACK", None))
        return

    if tag == "TIME":
        result = parts[1].upper() if len(parts) >= 2 else "?"
        events.put(("TIME", result))
        return


# --------------------------------------------------------------------------
# 校时事务
# --------------------------------------------------------------------------
class Syncer:
    def __init__(self, state: State, link_getter, events: queue.Queue):
        self.state = state
        self.link_getter = link_getter
        self.events = events
        self.busy = False
        self.lock = threading.Lock()

    def request(self) -> bool:
        with self.lock:
            if self.busy:
                return False
            self.busy = True
        self.state.set_sync("pending", "已排队，等待串口事务")
        threading.Thread(target=self._run, daemon=True).start()
        return True

    def _wait(self, kinds, deadline):
        """等待事件；返回 (kind, value) 或 (None, None) 超时。"""
        while True:
            if time.time() > deadline:
                return None, None
            try:
                kind, val = self.events.get(timeout=0.1)
            except queue.Empty:
                continue
            if kind in kinds:
                return kind, val

    def _run(self):
        link = self.link_getter()
        try:
            if link is None:
                self.state.set_sync("timeout", "串口未连接")
                return
            deadline = time.time() + SYNC_DEADLINE

            # 1) 探测：7 个 0xFF 在每个字段都非法，必然整组被拒
            n_ack = 0
            link.write(bytes([0xFF] * 7))
            got_time = None
            while time.time() < deadline:
                kind, val = self._wait(("ACK", "TIME"), deadline)
                if kind == "ACK":
                    n_ack += 1
                elif kind == "TIME":
                    got_time = val
                    break
            if got_time is None:
                self.state.set_sync("timeout", "探测阶段没有收到 TIME")
                return
            n = n_ack                       # INVALID 出现在第 N 个 ACK 之后
            if got_time != "INVALID":
                # 探测包本应被拒；若意外 OK，说明设备端状态与预期不符
                self.state.set_sync("invalid", "探测包异常：%s" % got_time)
                return

            # 2) 补齐边界：补发 N mod 7 个 0xFF
            extra = n % 7
            if extra:
                link.write(bytes([0xFF] * extra))
                time.sleep(0.05)

            # 3) 真实日期包（读取“发送时刻”的电脑时间）
            now = dt.datetime.now()
            pkt = bytes([now.year - 2000, now.month, now.day, now.isoweekday(),
                         now.hour, now.minute, now.second])
            link.write(pkt)

            # 4) 只采用本次实际包的 TIME 结果：先数满 7 个 ACK，再看 TIME
            n_ack = 0
            result = None
            while time.time() < deadline:
                kind, val = self._wait(("ACK", "TIME"), deadline)
                if kind == "ACK":
                    n_ack += 1
                elif kind == "TIME":
                    if n_ack >= 7:
                        result = val
                        break
                    # 早于 7 个 ACK 的 TIME 属于残留分组，忽略
            if result is None:
                self.state.set_sync("timeout", "实际日期包没有确认")
            elif result == "OK":
                self.state.set_sync("ok", "板上时钟已同步为 %s" % now.strftime("%H:%M:%S"))
            else:
                self.state.set_sync("invalid", "整组被拒（日期或时间非法）")
        except Exception as exc:                     # 串口异常也要给网页明确结论
            self.state.set_sync("timeout", "串口异常：%s" % exc)
        finally:
            with self.lock:
                self.busy = False


# --------------------------------------------------------------------------
# 链路管理：一个程序独占串口，读线程与校时事务共用同一个连接
# --------------------------------------------------------------------------
class LinkManager:
    def __init__(self, make):
        self.make = make
        self.link = None
        self.lock = threading.Lock()

    def get(self):
        with self.lock:
            return self.link

    def ensure(self):
        """读线程调用：没有连接就建一条；失败返回 None（由调用方退避重试）。"""
        with self.lock:
            if self.link is None:
                try:
                    self.link = self.make()
                except Exception:
                    self.link = None
            return self.link

    def drop(self):
        with self.lock:
            if self.link is not None:
                try:
                    self.link.close()
                except Exception:
                    pass
            self.link = None


# --------------------------------------------------------------------------
# 链路守护：持续读串口，断线自动重连
# --------------------------------------------------------------------------
def reader_loop(state: State, mgr: LinkManager, events: queue.Queue):
    buf = bytearray()
    while True:
        link = mgr.ensure()
        if link is None:
            with state.lock:
                state.connected = False
            time.sleep(2.0)
            continue

        with state.lock:
            state.connected = True
            state.port = getattr(link, "name", "")
            state.simulated = isinstance(link, SimLink)

        try:
            chunk = link.read(1)
        except Exception:
            with state.lock:
                state.connected = False
            mgr.drop()
            buf.clear()
            continue

        if not chunk:
            continue
        buf.extend(chunk)
        while b"\n" in buf:
            raw, _, rest = buf.partition(b"\n")
            buf = bytearray(rest)
            try:
                text = raw.decode("ascii", "replace").rstrip("\r")
            except Exception:
                continue
            handle_line(state, text, events)


# --------------------------------------------------------------------------
# HTTP
# --------------------------------------------------------------------------
def make_handler(state: State, syncer: Syncer):
    class Handler(BaseHTTPRequestHandler):
        server_version = "SparkDHT11/1.0"

        def log_message(self, fmt, *args):          # 静默，避免刷屏
            pass

        def _send(self, code, body, ctype="application/json; charset=utf-8"):
            data = body.encode("utf-8") if isinstance(body, str) else body
            self.send_response(code)
            self.send_header("Content-Type", ctype)
            self.send_header("Content-Length", str(len(data)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            try:
                self.wfile.write(data)
            except BrokenPipeError:
                pass

        def do_GET(self):
            path = self.path.split("?")[0]
            if path in ("/", "/index.html"):
                page = os.path.join(STATIC, "index.html")
                if not os.path.exists(page):
                    self._send(500, "static/index.html 缺失", "text/plain; charset=utf-8")
                    return
                with open(page, "rb") as f:
                    self._send(200, f.read(), "text/html; charset=utf-8")
                return
            if path == "/api/data":
                self._send(200, json.dumps(state.snapshot(), ensure_ascii=False))
                return
            if path == "/api/health":
                self._send(200, json.dumps({"ok": True}))
                return
            self._send(404, json.dumps({"error": "not found"}))

        def do_POST(self):
            path = self.path.split("?")[0]
            if path == "/api/sync":
                queued = syncer.request()
                body = {"queued": queued,
                        "state": "pending" if queued else state.snapshot()["sync"]["state"]}
                self._send(202, json.dumps(body, ensure_ascii=False))   # 202：只表示已排队
                return
            self._send(404, json.dumps({"error": "not found"}))

    return Handler


# --------------------------------------------------------------------------
def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description="Spark_DHT11_Web 上位机（串口 → HTTP 8765）")
    ap.add_argument("--port", default="", help="串口号，例如 COM5")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--http", type=int, default=8765, help="HTTP 端口，默认 8765")
    ap.add_argument("--host", default="0.0.0.0", help="监听地址，0.0.0.0 = 所有 IPv4 接口")
    ap.add_argument("--list", action="store_true", help="列出可用串口后退出")
    ap.add_argument("--simulate", action="store_true", help="无硬件自测（界面标注 SIMULATE）")
    args = ap.parse_args(argv)

    if args.list:
        if list_ports is None:
            print("缺少 pyserial：py -m pip install -r requirements.txt")
            return 2
        ports = list(list_ports.comports())
        if not ports:
            print("没有找到串口设备")
        for p in ports:
            print("%-8s %s" % (p.device, p.description))
        return 0

    if not args.simulate and not args.port:
        print("请用 --port COMx 指定串口，或用 --simulate 自测；--list 查看可用串口")
        return 2
    if not args.simulate and serial is None:
        print("缺少 pyserial：py -m pip install -r requirements.txt")
        return 2

    state = State(http_port=args.http)
    events: queue.Queue = queue.Queue()

    if args.simulate:
        make_link = SimLink
    else:
        make_link = lambda: RealLink(args.port, args.baud)

    mgr = LinkManager(make_link)
    syncer = Syncer(state, mgr.get, events)
    threading.Thread(target=reader_loop, args=(state, mgr, events), daemon=True).start()

    httpd = ThreadingHTTPServer((args.host, args.http), make_handler(state, syncer))
    httpd.daemon_threads = True

    print("Spark_DHT11_Web 上位机已启动")
    print("  串口     : %s" % ("SIMULATE" if args.simulate else args.port))
    print("  HTTP     : http://127.0.0.1:%d/   (手机: http://电脑局域网IP:%d/)" % (args.http, args.http))
    print("  监听地址 : %s（0.0.0.0 表示所有 IPv4 接口）" % args.host)
    print("  停止服务 : Ctrl+C")
    try:
        httpd.serve_forever()
    except KeyboardInterrupt:
        print("\n正在停止…")
    finally:
        httpd.server_close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
