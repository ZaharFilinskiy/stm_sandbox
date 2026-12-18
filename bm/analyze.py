from pathlib import Path
import csv,statistics as st,math
d=Path(__file__).parent/'results'
rows=[list(map(int,l.split(',')[1:])) for l in (d/'timer-uart.txt').read_text().splitlines() if l.startswith('TIMER,')]
assert [r[0] for r in rows]==list(range(80))
net=list(csv.DictReader((d/'network.csv').open()))
assert [int(r['tid']) for r in net]==list(range(10000,14000))
with (d/'timer.csv').open('w',newline='') as f:
 w=csv.writer(f);w.writerow(['event','load','delay_us','requests'])
 for i,t,n in rows:w.writerow([i+1,int(i>=40),t/1000,n])
for part in [rows[:40],rows[40:]]:
 x=sorted(r[1]/1000 for r in part)
 print(st.median(x),x[37],x[-1],sum(v>1000 for v in x),part[-1][2])
