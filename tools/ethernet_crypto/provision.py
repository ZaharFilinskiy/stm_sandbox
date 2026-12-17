"""Arm a freshly booted ethernet_crypto lab build over the local ST-LINK."""
import argparse
from pathlib import Path
from rig import Rig
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('output',type=Path,help='new directory for identity, counters and UART')
p.add_argument('--build',default='ethernet_crypto',choices=['ethernet_crypto','ec-test','ec-ccm'])
args=p.parse_args()
rig=Rig(args.build,args.output)
rig.identify()
rig.provision()
print('Key staged in target RAM. It will be consumed by the first selected frame.')
