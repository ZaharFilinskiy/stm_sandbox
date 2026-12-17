param($mode)
$alg=if($mode -like '*ccm'){'ccm'}else{'ascon'}
if($mode -match "^(fast|high)"){$alg="fast$alg"}elseif($mode -like "fixed*"){$alg="fixed$alg"}
.\rt\load.ps1 "study/$alg"
if((Get-Content "rt/study/$alg-boot.txt" -Raw) -notmatch 'READY'){throw 'check UART'}
python rt/study/test.py $mode

