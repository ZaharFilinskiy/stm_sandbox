from pathlib import Path
import subprocess
a=Path('../lwdep/src/individual/ASCON')
src=['ztrial/main.c','Core/crypto/protocol.c',*[str(a/x) for x in ['ascon128.c','aead-common.c','internal-ascon.c','internal-ascon-arm-cm3.S']]]
for m in ['bm','rt']:
 b=m+'/ws/experiment_bsp/ps7_cortexa9_0/'
 s=m+'/ws/experiment/src/'
 subprocess.run(['C:/Xilinx/SDK/2018.3/gnu/aarch32/nt/gcc-arm-none-eabi/bin/arm-none-eabi-gcc','-O2','-Wl,-build-id=none','-mcpu=cortex-a9','-mfpu=vfpv3','-mfloat-abi=hard','-specs='+s+'Xilinx.spec','-Wl,-T,'+s+'lscript.ld','-I'+b+'include','-ICore/crypto','-I'+str(a),*(['-DRTOS'] if m=='rt' else []),*src,'-L'+b+'lib','-Wl,--start-group,-lxil,'+('-lfreertos,' if m=='rt' else '')+'-lgcc,-lc,--end-group','-o','rt/stub'+m+'.elf'],check=True)

