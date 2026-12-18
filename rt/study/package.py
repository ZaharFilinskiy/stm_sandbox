from pathlib import Path
import csv,json,zipfile
root=Path(__file__).parent
data={}
for p in sorted(root.glob('*/cpu100ms.csv')):
 with p.open() as f:data[p.parent.name]=list(csv.DictReader(f))
assert len(data)==12
html="""<!doctype html><html lang="ru"><meta charset="utf-8"><title>FreeRTOS · Zynq</title>
<style>body{font:16px system-ui;background:#f5f6f8;color:#162e42;margin:4vw}select{font:inherit;padding:6px}canvas{width:100%;background:white}section{padding:20px;background:white;border-radius:14px}span{display:inline-block;margin:8px}p{max-width:950px}#v{min-height:60px;font-variant-numeric:tabular-nums}</style>
<h1>FreeRTOS на Zynq-7020</h1><p>Загрузка Cortex-A9 №0 по интервалам 100 мс. Наведите курсор на график для просмотра долей задач. Белая область сверху соответствует IDLE.</p>
<section>Прогон <select id="pick"></select> <label><input id="zoom" type="checkbox">Увеличить шкалу до 5%</label><div id="legend"></div>
<canvas width="1500" height="420" id="plot"></canvas><div id="v"></div></section>
<p>timer — обычная сборка. fixed — исправлен отсчёт времени lwIP. fast — дополнительно включён TCP_NODELAY. high — повышен приоритет задачи таймера. В опытах timer вторая половина измерений проходит с нагрузкой 4 мс на запрос. Время включает прерывания внутри интервалов задач.</p>
<script>const data=DATA,colors=['#10496f','#ee9144','#158879','#9360b9','#c93c58','#679ddd','#869345','#73412c','#aaa'];
const g=plot.getContext('2d');let rows,names;
for(let k in data)pick.add(new Option(k,k));pick.value='hightimer';
function draw(){rows=data[pick.value];names=Object.keys(rows[0]).slice(2).filter(x=>x!='IDLE').sort();
legend.innerHTML=names.map((n,i)=>'<span style="border-bottom:5px solid '+colors[i]+'">'+n+'</span>').join('');
g.clearRect(0,0,1500,420);let max=zoom.checked?5:100;g.font='17px system-ui';
for(let i=0;i<=5;i++){g.fillStyle='#52677a';g.fillText(max*i/5+'%',4,379-70*i);g.fillText((rows.length*i/50).toFixed(1)+' s',60+i*271,407);g.fillStyle='#e5ebef';g.fillRect(60,375-70*i,1370,1)}
rows.forEach((r,i)=>{let y=375;names.forEach((n,j)=>{let h=Math.min(y-25,350*r[n]/max);g.fillStyle=colors[j];g.fillRect(60+1370*i/rows.length,y-h,1370/rows.length+.1,h);y-=h})});v.textContent='';}
pick.onchange=zoom.onchange=draw;draw();
plot.onmousemove=e=>{let r=rows[Math.floor((e.offsetX*1500/plot.clientWidth-60)*rows.length/1370)];if(r)v.textContent=r.start_ms+' мс · Занято '+r.busy_pct+'% · '+names.map(n=>n+' '+r[n]+'%').join(' · ')};
</script></html>"""
(root/'load.html').write_text(html.replace('DATA',json.dumps(data)),encoding='utf8')
with zipfile.ZipFile(root/'zynq_freertos_results.zip','w',zipfile.ZIP_DEFLATED) as z:
 for p in root.rglob('*'):
  if p.name=='session.h':continue
  if p.suffix in ('.csv','.md','.html','.py','.h','.ps1','.bin') or p.name=='study.c':
   z.write(p,p.relative_to(root))
 for name in ['load.tcl','load.ps1','create.tcl']:z.write(root.parent/name,'sdk/'+name)
with zipfile.ZipFile(root/'zynq_freertos_results.zip') as z:
 assert z.testzip() is None
 print(len(z.namelist()))
