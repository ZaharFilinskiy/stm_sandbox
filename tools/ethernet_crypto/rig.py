"""SWD helpers for the local NUCLEO bench. Never persist or print session keys."""
import subprocess as sp
import os,struct,tempfile,time,tty,termios,select,secrets,socket,csv
from pathlib import Path
from decoder import Receiver
from modbus_sender import request
if not __debug__:
    raise RuntimeError("Run bench tests without -O to enable validation")
HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[2]
HOST='192.168.1.123'
NAMES='adu selected large vlan fragment invalid overflow peak no_key aead_error ok failed packets timeouts bad_mbap connections done armed listener clock_hz maccr cache_on rf_config rf_channel rf_autoack rf_dynamic rf_feature rf_setup rf_width rf_aw'.split()
FIELDS='id tid len rx queued start end spi tx sent result'.split()
class Rig:
    def __init__(self,build,out):
        self.elf=ROOT/'stm_sandbox/build'/build/'stm32h755_cm7.elf'
        if build.startswith('bare-'):
            self.elf=ROOT/'stm_bare/build'/build[5:]/'stm32h755_cm7.elf'
        if build.startswith('zephyr-'):
            self.elf=ROOT/'stm_zephyr/build'/build[7:]/'zephyr/zephyr.elf'
        self.out=out
        self.out.mkdir()
        nm=sp.check_output(['arm-none-eabi-nm','-S',self.elf],text=True)
        self.sym={a[3]:(int(a[0],16),int(a[1],16)) for l in nm.splitlines() if len(a:=l.split())==4}
        self.key=None

    def oc(self,cmd):
        cfg=['-f','interface/stlink-dap.cfg','-c','transport select dapdirect_swd; set DUAL_CORE 0; set USE_CTI 0','-f','target/stm32h7x_dual_bank.cfg']
        if self.elf.name=='zephyr.elf':
            # Access SRAM without examining the sleeping CM7 or cross-halting the cores.
            cfg=['-f','interface/stlink-dap.cfg','-c',
                'transport select dapdirect_swd; adapter speed 4000; swd newdap lab cpu -expected-id 0x6ba02477; dap create lab.dap -chain-position lab.cpu; target create lab.mem mem_ap -dap lab.dap -ap-num 3']
        if 'program ' in cmd: cfg=['-f','board/st_nucleo_h745zi.cfg']
        result=sp.run(['openocd',*cfg,'-c',
            'gdb_port disabled; tcl_port disabled; telnet_port disabled; '+cmd],
            capture_output=True,timeout=35)
        if result.returncode:
            raise RuntimeError(result.stderr.decode()[-800:])
        return result.stderr

    def flash(self):
        self.key=None
        log=self.oc('reset_config srst_only srst_nogate connect_assert_srst; program '+str(self.elf)+' verify reset exit')
        (self.out/'flash.log').write_bytes(log)
        if b'Verified OK' not in log: raise RuntimeError('verify')
        time.sleep(3)
        self.identify()

    def access(self,read=(),cmd=''):
        with tempfile.TemporaryDirectory() as tmp:
            line='init; targets '+('lab.mem' if self.elf.name=='zephyr.elf' else 'stm32h7x.cpu0')+'; '+cmd
            for name in read:
                addr,size=self.sym[name]
                line+=f'dump_image {tmp}/{name} {addr} {size}; '
            self.oc(line+'shutdown')
            result={n:(Path(tmp)/n).read_bytes() for n in read}
            assert all(len(v)==self.sym[n][1] for n,v in result.items())
            return result

    def identify(self):
        sp.run(['ping','-c','1','-W','2',HOST],check=True,stdout=sp.DEVNULL)
        arp=sp.check_output(['ip','neigh','show',HOST],text=True)
        d=self.access(['gnetif','ec_stats'])
        mac=d['gnetif'][42:48].hex(':')
        assert mac=='00:12:6d:00:01:02' and mac in arp and d['gnetif'][4:8]==socket.inet_aton(HOST)
        (self.out/'identity.txt').write_text(arp)
        print(self.stats(d),flush=True)

    def stats(self,d):
        return dict(zip(NAMES,struct.unpack('<30I',d['ec_stats']),strict=True))

    def provision(self):
        assert self.key is None
        assert self.stats(self.access(['ec_stats']))['armed']==0
        addr=self.sym['ec_key'][0]
        self.key=secrets.token_bytes(16)
        # RAM-backed, mode 0600; write the ready flag only after a complete load.
        with tempfile.NamedTemporaryFile(dir='/dev/shm') as f:
            f.write(self.key)
            f.flush()
            self.access(cmd=f'load_image {f.name} {addr} bin; mww {addr+16} 0x4b455931; ')

    def fault(self,mode):
        self.access(cmd=f"mww {self.sym['ec_fault'][0]} {mode}; ")

    def snapshot(self,label,check=False):
        data=self.access(['ec_stats','ec_log']+(['ec_capture'] if check else []))
        st=self.stats(data)
        print(label,*(f'{k}={st[k]}' for k in NAMES[:14]),flush=True)
        with (self.out/(label+'-stats.csv')).open('x') as f:
            w=csv.DictWriter(f,NAMES)
            w.writeheader()
            w.writerow(st)
        records=list(struct.iter_unpack('<11I',data['ec_log']))
        with (self.out/(label+'-frames.csv')).open('x') as f:
            w=csv.writer(f)
            w.writerow(FIELDS)
            for j in range(max(0,st['done']-256),st['done']):
                w.writerow(records[j%256])
        if check:
            raw=data['ec_capture']
            fid,n,count=struct.unpack_from('<III',raw)
            assert 14<=n<=1514 and count==(n+47)//24
            packets=raw[1526:1526+count*32]
            original=raw[12:12+n]
            (self.out/(label+'-spi.bin')).write_bytes(packets)
            (self.out/(label+'-l2.bin')).write_bytes(original)
            receiver=Receiver(self.key)
            for pos in reversed(range(0,len(packets),32)):
                decoded=receiver.feed(packets[pos:pos+32])
            assert decoded==original
            print('verified',fid,n,count,flush=True)
        return st

    def sender(self,label,mode,count,ms,window=1):
        cmd=['python3','modbus_sender.py',mode,'--host',HOST,'--csv',str(self.out/(label+'.csv'))]
        if mode!='manual':cmd+=['--count',str(count),'--interval-ms',str(ms),'--window',str(window)]
        r=sp.run(cmd,cwd=HERE,input='\nq\n' if mode=='manual' else '',capture_output=True,text=True,timeout=60)
        print(r.stdout[-300:],r.stderr[-200:],flush=True)
        (self.out/(label+'.log')).write_text(r.stdout+r.stderr)
        r.check_returncode()
        time.sleep(getattr(self,'cooldown',.35))

    def uart(self,label):
        fd=os.open('/dev/ttyACM0',os.O_RDWR|os.O_NOCTTY|os.O_NONBLOCK)
        try:
            tty.setraw(fd)
            cfg=termios.tcgetattr(fd)
            cfg[4]=cfg[5]=termios.B115200
            termios.tcsetattr(fd,termios.TCSANOW,cfg)
            termios.tcflush(fd,termios.TCIFLUSH)
            os.write(fd,b'crypto\r')
            buf=b''
            while select.select([fd],[],[],.4)[0]:
                part=os.read(fd,4096)
                if not part:break
                buf+=part
            (self.out/(label+'-uart.txt')).write_bytes(buf)
            print(buf[-300:])
        finally:os.close(fd)
