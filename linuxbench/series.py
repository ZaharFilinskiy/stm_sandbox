"""Run from the repository root while the matching board program is active."""
import subprocess,sys
from pathlib import Path
mode,board=sys.argv[1:]
assert mode in ('ascon','ccm')
cases=[(1,500,1),(40,500,1),(100,100,4),(100,50,4),(100,20,4),(100,10,4)]
for n,ms,w in cases if mode=='ascon' else [(40,100,1)]:
 subprocess.run([sys.executable,'tools/ethernet_crypto/modbus_sender.py','burst','--host',board,
  '--count',str(n),'--interval-ms',str(ms),'--window',str(w),'--csv',f'ref-{mode}-{n}-{ms}.csv'],check=True)
