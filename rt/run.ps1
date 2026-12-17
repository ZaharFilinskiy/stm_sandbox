param($mode="ascon")
$p=[IO.Ports.SerialPort]::new("COM3",115200)
$p.ReadBufferSize=65536
$p.Open()
try{
$cases=if($mode -eq "ascon"){"1:500:1","40:500:1","100:100:4","100:50:4","100:20:4","100:10:4"}else{"40:100:1"}
foreach($case in $cases){
$n,$ms,$win=$case.Split(":")
python stm_linux/tools/ethernet_crypto/modbus_sender.py burst --host 192.168.1.170 --interval-ms $ms --window $win --count $n --csv "rt/$mode-$n-$ms.csv" *> "rt/$mode-$n-$ms.txt"
Start-Sleep -Milliseconds 350
$rows=$p.ReadExisting()
$rows | Add-Content "rt/$mode-uart.txt"
$rows.Split("`n")[0]
if($LASTEXITCODE -or ($rows -split 'ROW,').Count -ne (1+[int]$n)){throw 'Frame count mismatch'}
}
}finally{$p.Close()}
