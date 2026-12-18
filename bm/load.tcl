connect
targets -set -filter {name =~ "ARM*#0"}
puts [targets]
rst -system
after 80
catch {stop}
rst -processor
after 200
source bm/ws/hw/ps7_init.tcl
ps7_init
ps7_post_config
dow bm/[lindex $argv 0].elf
con
exit

