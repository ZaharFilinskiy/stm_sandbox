$p=[IO.Ports.SerialPort]::new("COM3",115200)
$p.ReadBufferSize=65536
$p.Open()
try{
python bm/timer.py
Start-Sleep -Milliseconds 900
$p.ReadExisting() | Set-Content bm/results/timer-uart.txt
}finally{$p.Close()}
