param($mode="zephyr")
$p=[IO.Ports.SerialPort]::new("COM3",115200)
$p.ReadBufferSize=65536
$p.Open()
try{
& C:/Xilinx/SDK/2018.3/bin/xsct.bat rt/load.tcl $mode *> "rt/$mode-load.log"
Get-Content "rt/$mode-load.log" -Tail 6
for($i=0;$i -lt 85;$i++){
 Start-Sleep -Milliseconds 750
 $out+=$p.ReadExisting()
 if($out -match "TIMER_DONE|FAIL" -or ($mode -ne "zephyr" -and $out -match "STUB_DONE")){break}
}
$out
$out | Set-Content "ztrial/results/$mode.txt"
}finally{$p.Close()}



