setws C:/all/camera_zynq/rt/ws
createhw -name hw -hwspec C:/Users/Zaxar/zynq_linux/hdmi/export/design_1_wrapper.hdf
createapp -name experiment -hwproject hw -proc ps7_cortexa9_0 -os freertos10_xilinx -lang C -app {FreeRTOS lwIP Echo Server}
projects -build
exit
