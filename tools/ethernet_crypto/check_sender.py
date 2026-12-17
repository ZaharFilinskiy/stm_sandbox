"""Локальная проверка modbus_sender.py без платы. Запуск — python3 check_sender.py."""
import socket, subprocess, threading, struct, tempfile, time, csv, sys
from pathlib import Path
SENDER = str(Path(__file__).resolve().with_name('modbus_sender.py'))
BAD = dict(timeout='timeout', close='disconnected', exception='exception_0x02', bad_tid='protocol_error', bad_length='protocol_error', bad_unit='bad_unit', bad_pdu='bad_pdu')

def run(mode, scenario, n, args=(), expect=0, stdin=''):
    with tempfile.TemporaryDirectory() as tmp, socket.socket() as server:
        server.bind(('127.0.0.1', 0))
        server.listen(1)
        server.settimeout(2)
        buf = []
        stamps = []
        errors = []

        def worker():
            try:
                with server.accept()[0] as s:
                    s.settimeout(2)
                    for i in range(1, n + 1):
                        req = b''
                        while len(req) < 12:
                            data = s.recv(12 - len(req))
                            assert data
                            req += data
                        stamps.append(time.monotonic())
                        quantity = 125 if scenario == 'max' else 1
                        assert req == struct.pack('>H', i) + bytes.fromhex('0000 0006 01 03 0000') + struct.pack('>H', quantity), req
                        reply = req[:4] + struct.pack('>HBBB', 3 + 2 * quantity, 1, 3, 2 * quantity) + b'\xab\xcd' * quantity
                        if scenario == 'timeout':
                            time.sleep(0.14)
                            break
                        if scenario == 'close':
                            return
                        if scenario == 'exception':
                            reply = bytes.fromhex('0001 0000 0003 01 83 02')
                        if scenario == 'bad_tid':
                            reply = b'\x01' + reply[1:]
                        if scenario == 'bad_length':
                            reply = reply[:4] + b'\x00\x00' + reply[6:]
                        if scenario == 'bad_unit':
                            reply = reply[:6] + b'\x02' + reply[7:]
                        if scenario == 'bad_pdu':
                            reply = reply[:7] + b'\x04' + reply[8:]
                        if scenario == 'split':
                            s.sendall(reply[:3])
                            time.sleep(0.003)
                            reply = reply[3:]
                        if scenario == 'reverse':
                            buf.append(reply)
                            if len(buf) < 4:
                                continue
                            reply = b''.join(reversed(buf))
                            buf.clear()
                        s.sendall(reply)
                    while s.recv(1024):
                        pass
            except Exception as e:
                errors.append(e)
        t = threading.Thread(target=worker)
        t.start()
        path = Path(tmp) / 'log.csv'
        cp = subprocess.run(
            [sys.executable, SENDER, mode, '--host', '127.0.0.1', '--port', str(server.getsockname()[1]),
             '--csv', str(path), *args],
            input=stdin, capture_output=True, text=True, timeout=5)
        t.join()
        assert not errors, errors
        assert cp.returncode == expect, (cp.stdout, cp.stderr)
        with path.open(encoding='utf-8') as f:
            rows = list(csv.DictReader(f))
        assert len(rows) == n and len(stamps) == n
        if not expect:
            assert all((r['status'] == 'ok' for r in rows))
        else:
            assert rows[0]['status'] == BAD[scenario]
        if scenario == 'split':
            assert float(rows[-1]['sent_s']) >= 0.059
        if scenario == 'reverse':
            assert rows[0]['tid'] == '4'
        print(mode, scenario, len(rows), rows[0]['status'], 'PASS')
if __name__ == '__main__':
    run('manual', 'normal', 2, stdin='\n\nq\n')
    run('periodic', 'split', 4, ['--count', '4', '--interval-ms', '20'])
    run('burst', 'reverse', 100)
    run('burst', 'max', 3, ['--quantity', '125', '--count', '3', '--window', '1'])
    for name in ('timeout', 'close', 'exception', 'bad_tid', 'bad_length', 'bad_unit', 'bad_pdu'):
        run('periodic', name, 1, ['--count', '1', '--timeout', '0.08'], 1)
    for args in (['--quantity', '126'], ['--address', '65535', '--quantity', '2'], ['--interval-ms', '0'], ['--count', '0'], ['--window', '17']):
        assert subprocess.run([sys.executable, SENDER, 'burst', '--host', '127.0.0.1', *args], capture_output=True).returncode == 2
    print('5 argument checks PASS')
