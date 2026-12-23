编译环境：ESP-IDF v5.5.6 + VScode + ESP-IDF扩展\
默认配置适用于：ESP32-S3-WROOM-1-N16R8


在IDF中可以修改lwIP协议栈中 TCP 默认发送缓冲区的大小，因此在IDF中编译的固件推流速度比Arduino中编译的快\
推流速度最高可到6MB/s，速度不达标检查模组天线布局、检查焊接是否有锡珠残留在天线附近，以及更换性能好的SD/TF卡，找一个信号干扰小的地方和时段测试\
截至2026年12月22日，ESP-IDF v5.5.7编译出来的固件推流速度没有v5.5.6的快


注意： \
如果烧录过v3.8之前的老版本程序，本次更新需要完全擦除flash再烧录程序，因为原先老程序保存在flash里面的配置文件参数不齐，推荐软件 [ESPConnect](https://github.com/thelastoutpostworkshop/ESPConnect)


ESP32_SDwebserver_idf版本编译方法：\
1、新建一个IDF工程项目，在上方选择信任工作区，把新建项目的main文件夹把里面的文件删除\
2、将本项目中的程序文件复制到你新建的项目中\
3、参照项目根目录的 `README.md` 修改代码中你所用的引脚号\
4、点击左下角小扳手开始编译，保持网络畅通，编译前会自动下载所需依赖\
5、等待编译失败，项目会生成 `managed_components` 文件夹，将本项目下 `/补丁/esp-idf` 目录内的全部文件复制到 `managed_components` 文件夹，完成覆盖替换\
6、编译完成后，点击左下角插头图标选择烧录方式，点击闪电图标进行烧录


ESP32_SDwebserver_exFAT版本在idf版本上增加了exFAT文件系统的支持，该文件系统不再受最大存储4GB文件的限制\
ESP32_SDwebserver_exFAT版本编译方法：\
1、找到你在电脑上安装ESP-IDF v5.5.6的安装目录，打开 `.\esp-idf\components\fatfs\src\ffconf.h` 文件，将 `#define FF_LBA64` 和 `#define FF_FS_EXFAT` 后的 0 改 1 \
2、新建一个IDF工程项目，在上方选择信任工作区，把新建项目的main文件夹把里面的文件删除\
3、将本项目中的程序文件复制到你新建的项目中\
4、参照项目根目录的 `README.md` 修改代码中你所用的引脚号\
5、点击左下角小扳手开始编译，保持网络畅通，编译前会自动下载所需依赖\
6、等待编译失败，项目会生成 `managed_components` 文件夹，将本项目下 `/补丁/esp-idf` 目录内的全部文件复制到 `managed_components` 文件夹，完成覆盖替换\
7、编译完成后，点击左下角插头图标选择烧录方式，点击闪电图标进行烧录


一些可能导致编译报错的情况以及解决方法：\
1、ESP-IDF安装路径过长（报错command too long）。解决办法：删除IDF，重新安装到磁盘根目录\
2、项目文件路径过长（报错command too long）。解决办法：新建项目在磁盘根目录，同时缩短项目文件名长度\
3、arduino依赖中未使用到的功能报错。解决办法：点击左下方小齿轮生成配置文件，点击右上方保存配置，然后点击左下方垃圾桶清除编译残留，再点击小扳手重新编译


一些使用上的问题：\
1、在使用过程中如果遇到串口类似报错：
```
E (1456874) sdmmc_cmd: sdmmc_read_sectors_dma: sdmmc_send_cmd returned 0x107, status 0xb00
E (1456875) diskio_sdmmc: sdmmc_read_blocks failed (0x107)
```
先排除硬件连接问题，还有可能是内存卡的性能不足导致读取超时，可以调大超时触发时间，将`.\esp-idf\components\esp_driver_sdmmc\src\sdmmc_host.c` 文件里的`const uint32_t data_timeout_ms = 100;`里100改为500，然后再重新编译固件\
2、一些电视芯片可能不支持硬解H.264的4K 60fps视频，但是支持硬解H.265的4K 60fps视频，遇到无法播放的视频可以尝试转码成H.265格式

