from pathlib import Path
import secrets,subprocess
s=Path('ws/experiment/src/main.c').read_text()
s=s.replace('0x00, 0x0a, 0x35, 0x00, 0x01, 0x02','0x9e,0x79,0x81,0xf6,0x3e,0x8a').replace('netif_set_default(netif);','extern void install(struct netif*); install(netif); netif_set_default(netif);').replace('192, 168, 1, 10)','192, 168, 1, 170)').replace('192.168.1.10','192.168.1.170').replace('lwIP Socket Mode Echo server Demo Application','Zynq FreeRTOS + lwIP')
Path('main.c').write_text(s)
a='../lwdep/src/individual/ASCON/'
b='ws/experiment_bsp/ps7_cortexa9_0/'
p='../stm_linux/Core/crypto/'
kernel=Path(b+'libsrc/freertos10_xilinx_v1_2/src/tasks.c').read_text()
kernel=kernel.replace('traceTASK_SWITCHED_IN();','extern void record_task(const char *); record_task(pxCurrentTCB->pcTaskName);').replace('xTickCount = xConstTickCount;', 'xTickCount = xConstTickCount; extern void on_tick(unsigned); on_tick(xConstTickCount);')
Path('study/kernel.c').write_text(kernel)
import sys
fixed='--fixed' in sys.argv
if fixed:
 # Apply changes only to a private build copy. Never patch the SDK.
 port=Path(b+'libsrc/lwip202_v1_2/src/contrib/ports/xilinx/sys_arch.c').read_text()
 for before,after in [('return xTaskGetTickCount();','return (u32_t)xTaskGetTickCount() * portTICK_RATE_MS;'),('ulTimeOut/ portTICK_RATE_MS','1 + (ulTimeOut - 1) / portTICK_RATE_MS')]:
  assert port.count(before)==1
  port=port.replace(before,after)
 Path('study/port_fixed.c').write_text(port)
for mode in ['ascon','ccm']:
 c='../cfdep/src/'
 src=([a+x for x in ['ascon128.c','internal-ascon.c','internal-ascon-arm-cm3.S','aead-common.c']] if mode=='ascon' else ['-DCCM_BENCH','-I'+c,'-I'+c+'ext']+[c+x+'.c' for x in 'aes ccm cbcmac modes blockwise gf128'.split()])
 Path('session.h').write_text('static const unsigned char key[]={'+','.join(map(str,secrets.token_bytes(16)))+'};')
 try:
  subprocess.run(['C:/Xilinx/SDK/2018.3/gnu/aarch32/nt/gcc-arm-none-eabi/bin/arm-none-eabi-gcc','-O2','-Wl,-build-id=none','-mcpu=cortex-a9','-mfpu=vfpv3','-mfloat-abi=hard','-specs=ws/experiment/src/Xilinx.spec','-Wl,-T,ws/experiment/src/lscript.ld','-Iws/experiment/src','-I'+b+'include','-I'+p,'-I'+a,'-I.','main.c','study/study.c', 'study/kernel.c',*(['study/port_fixed.c'] if fixed else []),p+'protocol.c',*src,'-L'+b+'lib','-Wl,--start-group,-lxil,-lfreertos,-llwip4,-lgcc,-lc,--end-group','-o','study/'+(('fast' if '--fast' in sys.argv else 'fixed') if fixed else '')+mode+'.elf'],check=True)
 finally:Path('session.h').unlink()


