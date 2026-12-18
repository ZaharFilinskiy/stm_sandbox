param($mode="ascon")
$p=[IO.Ports.SerialPort]::new("COM3",115200)
$p.ReadBufferSize=65536
$p.Open()
try{
& C:/Xilinx/SDK/2018.3/bin/xsct.bat bm/load.tcl $mode *> "bm/$mode-load.log"
Get-Content "bm/$mode-load.log" -Tail 6
for($i=0;$i -lt 24;$i++){
 Start-Sleep -Milliseconds 750
 $out+=$p.ReadExisting()
 if($out -match 'READY'){break}
}
$out
$out | Set-Content "bm/$mode-boot.txt"
}finally{$p.Close()}
