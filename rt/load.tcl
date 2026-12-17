connect
targets -set -filter {name =~ "ARM*#0"}
puts [targets]
rst -system
after 80
catch {stop}
rst -processor
after 200
source rt/ws/hw/ps7_init.tcl
ps7_init
ps7_post_config
dow rt/[lindex $argv 0].elf
con
exit

