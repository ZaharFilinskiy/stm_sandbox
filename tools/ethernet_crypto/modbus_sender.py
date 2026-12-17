#!/usr/bin/env python3
"""Генератор Modbus TCP для собственного стенда. Python 3.9+, без зависимостей."""
import argparse
import csv
import math
import select
import socket
import statistics
import struct
import sys
import time
from contextlib import nullcontext

HEADER = struct.Struct(">HHHB")
REQUEST = struct.Struct(">HHHBBHH")
FIELDS = ("seq", "tid", "sent_s", "elapsed_ms", "status", "request_hex", "response_hex")


def request(tid, unit, address, quantity):
    return REQUEST.pack(tid, 0, 6, unit, 3, address, quantity)


def pop_adu(buf):
    """Извлечь ровно один ADU из TCP-потока, сохранив хвост."""
    if len(buf) < 7:
        return None
    tid, proto, length, unit = HEADER.unpack_from(buf)
    if proto != 0 or not 2 <= length <= 254:
        raise ValueError(f"Некорректный MBAP, PID={proto}, Length={length}")
    size = 6 + length
    if len(buf) < size:
        return None
    frame = bytes(buf[:size])
    del buf[:size]
    return tid, unit, frame


def check_reply(frame, unit, quantity):
    if frame[6] != unit:
        return "bad_unit"
    pdu = frame[7:]
    if len(pdu) == 2 and pdu[0] == 0x83:
        return f"exception_0x{pdu[1]:02X}"
    if (len(pdu) != 2 + 2 * quantity or pdu[0] != 3 or
            pdu[1] != 2 * quantity):
        return "bad_pdu"
    return "ok"


def options():
    p = argparse.ArgumentParser(description=__doc__,
        epilog="Enter отправляет запрос в manual, q завершает сеанс. Во всех режимах работает Ctrl+C.")
    p.add_argument("mode", choices=["manual", "periodic", "burst"])
    p.add_argument("--host", required=True, help="IP или имя тестовой платы")
    p.add_argument("--port", type=int, default=502)
    p.add_argument("--unit", type=int, default=1, help="Unit ID (1)")
    p.add_argument("--address", type=int, default=0, help="начальный адрес с нуля (0)")
    p.add_argument("--quantity", type=int, default=1, help="число регистров 1..125 (1)")
    p.add_argument("--count", type=int, help="число запросов (manual до выхода, periodic 40, burst 100)")
    p.add_argument("--interval-ms", type=float, help="период, мс (periodic 500, burst 10)")
    p.add_argument("--window", type=int, help="сколько запросов может ждать ответа (burst 4, иначе 1)")
    p.add_argument("--timeout", type=float, default=2, help="тайм-аут в секундах (2)")
    p.add_argument("--csv", metavar="PATH", help="создать новый CSV с запросами и ответами")
    p.add_argument("--verbose", action="store_true", help="вывод каждого результата, включая hex")
    a = p.parse_args()
    if a.mode == "manual" and a.interval_ms is not None:
        p.error("manual управляется нажатием Enter, уберите --interval-ms")
    if a.window is None:
        a.window = 4 if a.mode == "burst" else 1
    if a.count is None:
        a.count = {"manual": None, "periodic": 40, "burst": 100}[a.mode]
    if a.interval_ms is None:
        a.interval_ms = 10 if a.mode == "burst" else 500
    if not (1 <= a.port <= 65535 and 0 <= a.unit <= 255):
        p.error("порт 1..65535, Unit ID 0..255")
    if not (1 <= a.quantity <= 125 and 0 <= a.address <= 65536 - a.quantity):
        p.error("проверьте количество и диапазон регистров 0..65535")
    if a.count is not None and not 1 <= a.count <= 65535:
        p.error("--count должен быть от 1 до 65535")
    if not 1 <= a.window <= 16 or (a.mode != "burst" and a.window != 1):
        p.error("окно 1..16 в burst, в остальных режимах 1")
    if not (1 <= a.interval_ms <= 3600000 and 0.01 <= a.timeout <= 600):
        p.error("интервал 1..3600000 мс, тайм-аут 0.01..600 с")
    return a


def run(sock, a, output):
    writer = csv.writer(output) if output else None
    if writer:
        writer.writerow(FIELDS)
    pending = {}
    buf = bytearray()
    samples = []
    sent = failed = timeouts = 0
    start = last = next_send = None
    manual = a.mode == "manual"
    period = a.interval_ms / 1000
    code = 0
    reason = "unresolved"

    def finish(tid, status, now, reply=b""):
        nonlocal failed, timeouts
        when, data = pending.pop(tid)
        ms = 1000 * (now - when)
        if status == "ok":
            samples.append(ms)
        else:
            failed += 1
            timeouts += int(status == "timeout")
        if writer:
            writer.writerow([tid, tid, f"{when-start:.6f}", f"{ms:.3f}", status,
                             data.hex(), reply.hex()])
        if manual or a.verbose or status != "ok":
            print(f"TID={tid} {status} {ms:.3f} мс TX={data.hex(' ')} RX={reply.hex(' ')}",
                  flush=True)
        elif a.mode == "periodic":
            print(f"TID={tid} {status} RTT={ms:.3f} мс", flush=True)

    try:
        while pending or a.count is None or sent < a.count:
            now = time.perf_counter()
            if pending and now >= next(iter(pending.values()))[0] + a.timeout:
                for tid, (when, _) in list(pending.items()):
                    if now >= when + a.timeout:
                        finish(tid, "timeout", now)
                raise TimeoutError("Нет ответа в срок, серия остановлена")
            room = len(pending) < a.window and (a.count is None or sent < a.count)
            if room and manual:
                if sent == 65535:
                    print("Исчерпаны TID, начните новый сеанс.")
                    break
                try:
                    cmd = input("Enter — отправить, q — выйти > ").strip().lower()
                except EOFError:
                    break
                if cmd in ("q", "quit", "exit"):
                    break
                if cmd:
                    continue
            if room and (manual or next_send is None or now >= next_send):
                tid = sent + 1
                frame = request(tid, a.unit, a.address, a.quantity)
                when = time.perf_counter()
                sock.sendall(frame)
                if start is None:
                    start = when
                last = when
                sent += 1
                pending[tid] = (when, frame)
                next_send = when + period
                continue
            deadline = next(iter(pending.values()))[0] + a.timeout if pending else next_send
            if room:
                deadline = min(deadline, next_send)
            # Avoid coarse Windows select timeouts while no reply is pending.
            if sys.platform == "win32" and not pending:
                remain = deadline - time.perf_counter()
                if remain > 0.025:
                    time.sleep(remain - 0.020)
                while time.perf_counter() < deadline:
                    pass
                continue
            if not select.select([sock], [], [], max(0.0, deadline - time.perf_counter()))[0]:
                continue
            chunk = sock.recv(4096)
            now = time.perf_counter()
            if not chunk:
                raise ConnectionError("Плата закрыла TCP-соединение")
            buf.extend(chunk)
            while True:
                parsed = pop_adu(buf)
                if parsed is None:
                    break
                tid, _, reply = parsed
                if tid not in pending:
                    raise ValueError(f"Неожиданный или повторный TID={tid}")
                status = check_reply(reply, a.unit, a.quantity)
                if now > pending[tid][0] + a.timeout:
                    status = "timeout"
                finish(tid, status, now, reply)
                if status != "ok":
                    raise ValueError(f"TID={tid}, {status}. Серия остановлена")
    except KeyboardInterrupt:
        code = 130
    except (OSError, ValueError) as exc:
        if isinstance(exc, ConnectionError):
            reason = "disconnected"
        elif isinstance(exc, ValueError):
            reason = "protocol_error"
        print(f"Ошибка сеанса — {exc}", file=sys.stderr)
        code = 1
    finally:
        end = time.perf_counter()
        for tid in list(pending):
            finish(tid, "cancelled" if code == 130 else reason, end)
        print(f"Запросов отправлено {sent}, корректных ответов {len(samples)}, "
              f"без успешного ответа {failed}, из них тайм-аутов {timeouts}.")
        if sent > 1 and last > start:
            print(f"Темп отправки {(sent-1)/(last-start):.2f} запросов/с.")
        if samples:
            p95 = sorted(samples)[math.ceil(len(samples) * 0.95) - 1]
            print(f"Modbus RTT, мс — медиана {statistics.median(samples):.3f}, "
                  f"P95 {p95:.3f}, максимум {max(samples):.3f}.")
    return code


def main():
    a = options()
    try:
        with socket.create_connection((a.host, a.port), timeout=a.timeout) as sock:
            sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            print(f"Modbus TCP {a.host}:{a.port}, {a.mode}, FC03, Unit={a.unit}, "
                  f"адрес={a.address}, регистров={a.quantity}, окно={a.window}.")
            print("Ответ Modbus подтверждает обмен с TCP-сервером. Доставку по радио проверяйте отдельно.")
            with (open(a.csv, "x", newline="", encoding="utf-8") if a.csv else nullcontext()) as out:
                return run(sock, a, out)
    except (OSError, UnicodeError) as exc:
        print(f"Ошибка — {exc}", file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        return 130


if __name__ == "__main__":
    sys.exit(main())
