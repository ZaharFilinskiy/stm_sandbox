import socket,struct,sys,time,subprocess,csv
from pathlib import Path
root=Path('rt/study')
mode=sys.argv[1]
d=root/mode
high=mode.startswith('high')
fast=mode.startswith('fast') or high
mode=mode.removeprefix('fixed').removeprefix('high').removeprefix('fast')
d.mkdir(exist_ok=True)
ip='192.168.1.170'
def control(i):
 with socket.create_connection((ip,502),5) as s:
  s.settimeout(20)
  s.sendall(struct.pack('>HHHBBHH',i,0,6,1,3,0,1))
  if i!=60009:
   assert len(s.makefile("rb").read(11))==11
   return
  buf=bytearray()
  while True:
   b=s.recv(65536)
   if not b:break
   buf.extend(b)
  (d/'dump.bin').write_bytes(buf)
  print(struct.unpack_from('<8I',buf),len(buf))
if fast:control(60004)
control((60006 if high else 60001) if mode=='timer' else 60002)
cases={'timer':[(4000,10.3,1)],'ascon':[(1,500,1),(40,500,1),(100,100,4),(100,50,4),(100,20,4),(100,10,4)],'ccm':[(40,100,1)],'ab':[(150,10,4)]*6}
for k,(n,ms,w) in enumerate(cases[mode]):
 if mode=='ab':control(60004 if k in (1,2,5) else 60005)
 subprocess.run([sys.executable,'stm_linux/tools/ethernet_crypto/modbus_sender.py','burst','--host',ip,'--count',str(n),'--window',str(w),'--interval-ms',str(ms),'--csv',str(d/f'pc{k}.csv')],check=True,stdout=subprocess.DEVNULL)
time.sleep(.3)
control(60003)
control(60009)

