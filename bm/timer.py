import socket,time,struct,csv
with socket.create_connection(('192.168.1.170',502),3) as s,open('bm/results/network.csv','w',newline='') as f:
 s.setsockopt(socket.IPPROTO_TCP,socket.TCP_NODELAY,1)
 w=csv.writer(f);w.writerow(['tid','sent_s','rtt_us'])
 origin=time.perf_counter()
 for i in range(10000,14000):
  q=struct.pack('>HHHBBHH',i,0,6,1,3,0,1)
  t=time.perf_counter();s.sendall(q)
  r=b''
  while len(r)<11:
   b=s.recv(11-len(r));assert b;r+=b
  end=time.perf_counter()
  assert r==q[:4]+bytes.fromhex('00050103020000')
  w.writerow([i,t-origin,(end-t)*1e6])
  while time.perf_counter()-t<.0103:pass
