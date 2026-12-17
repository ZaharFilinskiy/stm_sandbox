"""Measured median, P95 and range, shared axis for all firmware."""
from analyze import rows
import sys,cairo
from pathlib import Path
root=Path(sys.argv[1])
data=rows(root/'comparison.csv')
platforms=['BareMetal','FreeRTOS','Zephyr']
palette=['067d73','295abd','ac4b1d']
surface=cairo.ImageSurface(cairo.FORMAT_RGB24,1440,948)
ctx=cairo.Context(surface)
def color(c):ctx.set_source_rgb(*(x/255 for x in bytes.fromhex(c)))
def rect(x,y,w,h,c):
    color(c);ctx.rectangle(x,y,w,h);ctx.fill()
def label(x,y,text,size=18,c='132d48',bold=False):
    color(c);ctx.select_font_face('DejaVu Sans',0,int(bold));ctx.set_font_size(size)
    ctx.move_to(x,y);ctx.show_text(text)
def axis(t):return 275+(t-2850)*1.22
rect(0,0,1440,948,'ffffff')
label(42,55,'От программного RX до последнего TX на nRF24L01+',33,bold=True)
label(42,98,'NUCLEO-H755ZI-Q    /    Ascon-128a    /    66 байт, 4 фрагмента    /    без SystemView',21)
label(42,142,'Интервал',17,bold=True)
label(278,142,'Время, мкс',17,bold=True)
label(1200,142,'Медиана      P95',17,bold=True)
for t in range(2900,3550,100):
    x=axis(t)
    rect(x,186,1,660,'dce6ee')
    label(x-21,175,str(t),16)
for i,ms in enumerate([500,100,50,20,10]):
    series='periodic' if i==0 else 'burst'+str(ms)
    y=215+i*132
    rect(41,y-30,1350,1,'dce6ee')
    label(40,y+37,str(ms)+' мс',19,bold=True)
    label(40,y+65,'N = '+str(40 if not i else 100),15)
    for j,p in enumerate(platforms):
        r=next(v for v in data if v['series']==series and v['stage']=='total' and v['platform']==p)
        k=y+34*j
        c=palette[j]
        label(146,k+6,'Bare Metal' if j==0 else p,18,c,True)
        lo,med,hi,mx=[float(r[x+'_us']) for x in ['min','median','p95','max']]
        rect(axis(lo),k-1,axis(mx)-axis(lo),2,c)
        for t in (lo,mx):rect(axis(t)-1,k-5,2,10,c)
        color(c);ctx.arc(axis(med),k,7,0,6.284);ctx.fill()
        rect(axis(hi)-2,k-10,4,20,c)
        label(1216,k+6,str(round(med)),18,c,True)
        label(1320,k+6,str(round(hi)),18,c)
label(42,905,'Линия — от минимума до максимума. Круг — медиана. Высокая риска — P95. Один прогон на режим.',19)
surface.write_to_png(str(root/'comparison.png'))
