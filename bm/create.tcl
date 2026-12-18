setws [file normalize bm/ws]
createhw -name hw -hwspec C:/Users/Zaxar/zynq_linux/hdmi/export/design_1_wrapper.hdf
createapp -name experiment -hwproject hw -proc ps7_cortexa9_0 -os standalone -lang C -app {lwIP Echo Server}
projects -build
exit

