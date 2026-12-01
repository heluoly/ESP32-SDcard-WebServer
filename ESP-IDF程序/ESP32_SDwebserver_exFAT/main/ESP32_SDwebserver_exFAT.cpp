/*
ESP32_SD卡服务器_异步库
作者：B站 狼尾巴的猫
项目实现文件上传下载、播放视频、模式转换（AP STA AP+STA互相转换）、剪切板功能
SD卡代码参考 https://youtu.be/e1xOgZsnAuw
网页响应代码参考 http://www.taichi-maker.com/homepage/esp8266-nodemcu-iot/iot-c/spiffs/spiffs-web-server/file-upload-server/
文件上传代码参考 https://github.com/smford/esp32-asyncwebserver-fileupload-example
视频播放器使用videoJS https://github.com/videojs/video.js
网页配网代码参考 https://github.com/yuan910715/Esp8266_NTP_Clock_Weather 中的网页配网部分
OLED屏幕时钟参考 https://github.com/ThingPulse/esp8266-oled-ssd1306 中的 examples/SSD1306ClockDemo
WebDAV参考 https://github.com/d-a-v/ESPWebDAV
Font Awesome https://fontawesome.com/
依赖：
https://github.com/ESP32Async/ESPAsyncWebServer
https://github.com/ESP32Async/AsyncTCP
*/
#include "Arduino.h"
#include <WiFi.h>
#include <ESPAsyncWebServer.h>
#include <AsyncTCP.h>
#include "FS.h"
#include "SD_MMC.h"
#include "FFat.h"
#include "time.h"
#include "esp_sntp.h"
#include "lwip/lwip_napt.h"
#include <lwip/tcpip.h>

#include "common.h"
#include "sdFile64.h"
#include "myServer.h"
#include "upload.h"
#include "video_mp4.h"
#include "copy.h"
#include "WebDAV.h"

#include "oled.h"
#include "oledfont.h"
#include "battery.h"

// #define LED_ON HIGH
// #define LED_OFF LOW
#define SWITCH_ON LOW
#define SWITCH_OFF HIGH
#define FORMAT_FFAT_IF_FAILED true  // 如出现FFAT初始化失败，将该参数改true格式化FFAT

// ESP32-S3 SD卡引脚定义
int clk = 11;
int cmd = 12;
int d0 = 10;
int d1 = 9;
int d2 = 14;
int d3 = 13;
bool hasSD = false;         // 是否有SD卡
bool ONE_BIT_MODE = false;  // 设置SD卡模式 1bit：true 4bit：false

AsyncWebServer esp32_server(80);  // 网页服务

bool mode_switch = 1;          // 用于控制模式变换中的跳出while循环
bool isWifiOff = 0;            // 用于关闭WIFI标志
bool isServerInitialized = 0;  // 网页服务器是否开启
// 服务器状态机
// ap:1 sta:2 ap+sta:3 wificonnect:4 serverconfig:5
char previousServerState = MY_SERVER_STATE_AP;
char currentServerState = MY_SERVER_STATE_AP;
char nextServerState = MY_SERVER_STATE_AP;

char serverDisplayState = MY_SERVER_DP_STATE_ERROR;  // 用于显示当前WiFi模式

String APIPAD = "192.168.4.1";        // 存储ESP32在AP模式下的IP地址
String STAIPAD = "192.168.4.1";       // 存储ESP32在STA模式下的IP地址
String ssid = "ESP32_WebServer";      // 热点wifi名称
String password = "123456789";        // 热点wifi密码（注意WiFi密码位数不要小于8位）
char channel = 1;                     // 热点wifi信道
char ssid_hidden = 0;                 // 热点WiFi隐身
char startupMode = 0;                 // 开机默认模式
String pressid = "yourwifi";          // 上次成功连接wifi名称
String prepassword = "yourpassword";  // 上次成功连接wifi密码（注意WiFi密码位数不要小于8位）
char enableIpv6 = 0;                  // 开启IPv6
char enableStaticIp = 0;              // 开启静态IP
IPAddress staticIp(0, 0, 0, 0);       // 静态IP地址
IPAddress gateway(0, 0, 0, 0);        // 网关
IPAddress subnet(0, 0, 0, 0);         // 子网掩码
IPAddress dns(0, 0, 0, 0);            // DNS
char webDavState = 0;                 // WebDAV当前状态
char webDavMode = 0;                  // WebDAV模式
int webDavPort = 8080;                // WebDAV端口

TaskHandle_t Task_Server;   // 第1核心任务
TaskHandle_t Task_Display;  // 第2核心任务
hw_timer_t *tim1 = NULL;    // 定时器1，用于定时息屏
hw_timer_t *tim2 = NULL;    // 定时器2，用于时钟计数

// 状态标志
char switchState;       // 按键状态
char LEDState;          // led灯状态
char flag_tim1 = 0;     // 定时器1中断标志
char flag_tim2 = 0;     // 定时器2中断标志
char flag_timeSet = 0;  // 更新时间标志
char oledState = 0;     // oled状态标志（点亮、熄灭）
char oledFrame = 1;     // oled显示内容标志（服务器信息、时钟）
// 时间
char hour = 10;
char minute = 10;
char second = 30;
// 网页时间缓存
char hour2;
char minute2;
char second2;
// 网络时间同步服务器地址
const char *ntpServer1 = "ntp.tencent.com";
const char *ntpServer2 = "ntp.aliyun.com";
// 电池检测
int batteryPercent = 100;                 // 电池电量百分比
TaskHandle_t Task_Bat = NULL;             // 电池检测任务
SemaphoreHandle_t batTaskDoneSem = NULL;  // 电池检测任务单一执行判断

// oled显存
unsigned char oled_RAM[8][128];

void task_server(void *pvParameters);
void task_display(void *pvParameters);
void closeServer();
void serverInfo_Display();
void ARDUINO_ISR_ATTR onTimer1();
void ARDUINO_ISR_ATTR onTimer2();

extern "C" void app_main()
{
  initArduino();

  // Serial.begin(115200);  // 启动串口通讯
  // Serial.println("");

#if CONFIG_SD
  //SD卡初始化
  SD_MMC.setPins(clk, cmd, d0, d1, d2, d3);

  if (!config_fs.begin("/sdcard", ONE_BIT_MODE, false, BOARD_MAX_SDMMC_FREQ, config_SD_maxOpenFiles))  // SD卡初始化，BOARD_MAX_SDMMC_FREQ：40000kHz，config_SD_maxOpenFiles：自定义5-10
  {
    // Serial.println("Card Mount Failed");
    hasSD = false;
    return;
  } else {
    // Serial.println("SD Card Ready!");
    hasSD = true;
    sd64::init();
  }
#else
  // Serial.println("FFAT");
  // FFAT初始化
  if (!config_fs.begin(FORMAT_FFAT_IF_FAILED)) {
    // Serial.println("FFAT Mount Failed");
    hasSD = false;
    return;
  } else {
    // Serial.println("FFAT Ready!");
    hasSD = true;
  }
#endif

  // 内存卡或flash里是否存在配置文件config.txt
  if (!config_fs.exists("/config.txt")) {
    File configFile = config_fs.open("/config.txt", FILE_WRITE);
    if (!configFile) {
      // Serial.println("failed to open file for writing");
      return;
    }
    configFile.print("ssid=" + ssid + "\r\npassword=" + password + "\r\nchannel=1\r\nstartupMode=1\r\npressid=" + pressid + "\r\nprepassword=" + prepassword + "\r\nenableIpv6=0\r\nenableStaticIp=0\r\nstaticIp=192.168.1.80\r\ngateway=192.168.1.1\r\nsubnet=255.255.255.0\r\ndns=223.5.5.5\r\nwebDavMode=0\r\nwebDavPort=8080\r\n\0");
    configFile.close();
  }

  xTaskCreatePinnedToCore(task_server, "Task_Server", 5120, NULL, 1, &Task_Server, 1);     // 创建第1核心服务器任务
  xTaskCreatePinnedToCore(task_display, "Task_Display", 2560, NULL, 1, &Task_Display, 0);  // 创建第2核心显示任务
  // vTaskDelay(10000 / portTICK_PERIOD_MS);
  vTaskDelete(NULL);

}

// 第1核心任务
void task_server(void *pvParameters) {
  setCpuFrequencyMhz(240);  // CPU频率变为240MHz
  // function takes the following frequencies as valid values:
  //  240, 160, 80    <<< For all XTAL types
  //  40, 20, 10      <<< For 40MHz XTAL
  //  26, 13          <<< For 26MHz XTAL
  //  24, 12          <<< For 24MHz XTAL

  SD_MMC.setPins(clk, cmd, d0, d1, d2, d3);

  if (!my_fs.begin("/sdcard", ONE_BIT_MODE, false, BOARD_MAX_SDMMC_FREQ, config_SD_maxOpenFiles))  // SD卡初始化，BOARD_MAX_SDMMC_FREQ：40000kHz，config_SD_maxOpenFiles：自定义5-10
  {
    // Serial.println("Card Mount Failed");
    hasSD = false;
    return;
  } else {
    // Serial.println("SD Card Ready!");
    hasSD = true;
    sd64::init();
  }
  // uint8_t cardType = my_fs.cardType();
  // if(cardType == CARD_NONE){
  //   // Serial.println("No SD card attached");
  //   return;
  // }
  // Serial.print("SD Card Type: ");   //输出SD卡信息
  // if(cardType == CARD_MMC){
  //   Serial.println("MMC");
  // } else if(cardType == CARD_SD){
  //   Serial.println("SDSC");
  // } else if(cardType == CARD_SDHC){
  //   Serial.println("SDHC");
  // } else {
  //   Serial.println("UNKNOWN");
  // }
  // uint64_t cardSize = my_fs.cardSize() / (1024 * 1024);
  // Serial.printf("SD Card Size: %lluMB\n", cardSize);
  // listDir(my_fs, "/", 0);
  // Serial.printf("Total space: %lluMB\n", my_fs.totalBytes() / (1024 * 1024));
  // Serial.printf("Used space: %lluMB\n", my_fs.usedBytes() / (1024 * 1024));

  if (hasSD) {
    WiFiconfigRead();  // 读取保存的AP名称和密码
  }

  if (startupMode == 1) {
    nextServerState = MY_SERVER_STATE_AP;
  } else if (startupMode == 2) {
    nextServerState = MY_SERVER_STATE_STA;
  } else if (startupMode == 3) {
    nextServerState = MY_SERVER_STATE_AP_STA;
  } else {
    nextServerState = MY_SERVER_STATE_AP;
  }
  while (1) {
    if (nextServerState == MY_SERVER_STATE_AP) {
      server_ap();
      closeServer();
    } else if (nextServerState == MY_SERVER_STATE_STA) {
      ssid_hidden = 0;
      server_sta();
      closeServer();
    } else if (nextServerState == MY_SERVER_STATE_AP_STA) {
      server_ap_sta();
      closeServer();
    } else if (nextServerState == MY_SERVER_STATE_WIFI_CONNECT) {
      server_wifi_connect();
      closeServer();
    } else if (nextServerState == MY_SERVER_STATE_CONFIG) {
      server_config();
      closeServer();
    } else {
      server_ap();
      closeServer();
    }
  }
}

// 关闭WIFI并删除任务
void closeServer() {
  if (isWifiOff) {
    ssid_hidden = 0;

    esp32_server.reset();
    esp32_server.end();  // 关闭网站服务
    isServerInitialized = 0;

    stopWebDavService();     // 关闭WebDAV

    WiFi.mode(WIFI_OFF);     // 关闭WIFI
    my_fs.end();             // 关闭SD卡
    setCpuFrequencyMhz(80);  // CPU频率变为80MHz

    vTaskDelete(NULL);  // 删除任务
  }
}

// 第2核心任务
void task_display(void *pvParameters) {
  uint16_t pressTime = 0;  // 长按时间计时
  uint8_t flag_press = 0;  // 长按标志
  oledState = 0;

  // UBaseType_t istack;

  OLED_Init();  //oled初始化
  // OLED_ColorTurn(0);             // 0正常显示 1反色显示
  // OLED_DisplayTurn(0);           // 0正常显示 1翻转180度显示
  pinMode(BTN_BOOT_PIN, INPUT);  // 按键初始化
  // pinMode(LED, OUTPUT);         // led灯初始化
  pinMode(BAT_EN_PIN, OUTPUT);   // 电池电压检测初始化
  pinMode(BAT_ADC_PIN, ANALOG);  // 电池电压检测初始化
  // analogSetAttenuation(ADC_11db);  // 设置ADC衰减
  /*
  ADC_0db : 0 mV ~ 950 mV
  ADC_2_5db : 0 mV ~ 1250 mV
  ADC_6db : 0 mV ~ 1750 mV
  ADC_11db : 0 mV ~ 3100 mV
  */
  createBatTaskOnce();  // 创建更新电池电量任务

  // 计算息屏时间
  tim1 = timerBegin(1000000);             // 定时器频率用于计算分频
  timerAttachInterrupt(tim1, &onTimer1);  // 定时器地址指针，中断处理函数
  timerAlarm(tim1, 30000000, false, 0);   // 定时器地址指针，定时时长，数值是否重载，重载数值
  timerStop(tim1);
  // 时钟计数
  tim2 = timerBegin(1000000);             // 定时器频率用于计算分频
  timerAttachInterrupt(tim2, &onTimer2);  // 定时器地址指针，中断处理函数
  timerAlarm(tim2, 1000000, true, 0);     // 定时器地址指针，定时时长，数值是否重载，重载数值
  // timerStart(tim2);                       // 使能定时器2

  while (1) {
    switchState = digitalRead(BTN_BOOT_PIN);  // 按键检测
    if (switchState == SWITCH_ON) {
      OLED_Display_On();  // 开启OLED

      // 长按检测
      switchState = digitalRead(BTN_BOOT_PIN);
      while (switchState == SWITCH_ON) {
        switchState = digitalRead(BTN_BOOT_PIN);
        vTaskDelay(50 / portTICK_PERIOD_MS);
        if ((oledFrame == 1) && (oledState == 1))  // 在第一页，而且是屏幕亮起的状态下长按
        {
          pressTime++;
          if (pressTime > 60)  // 长按时间大于3秒，跳出循环，并设置长按标志
          {
            flag_press = 1;
            oledFrame = 1;
            break;
          }
        }
      }
      pressTime = 0;  // 长按计数清零

      if (flag_press)  // 如果长按了3秒按键
      {

        if (isWifiOff)  // 判断当前服务器所处状态，0为运行，1为关闭
        {
          isWifiOff = 0;  // 服务器状态变为开启
          mode_switch = 1;
          if (startupMode == 2) {
            serverDisplayState = MY_SERVER_DP_STATE_STA_CONNECT;
          } else if (startupMode == 3) {
            serverDisplayState = MY_SERVER_DP_STATE_AP_STA_CONNECT;
          } else {
            serverDisplayState = MY_SERVER_DP_STATE_AP;
          }
          xTaskCreatePinnedToCore(task_server, "Task_Server", 5120, NULL, 1, &Task_Server, 1);  // 创建新的服务器任务
        } else {
          isWifiOff = 1;    // 服务器状态变为关闭
          mode_switch = 0;  // 让服务器任务跳出循环，运行结束程序
        }
        flag_press = 0;
      } else {
        // 判断屏幕状态
        if (oledState == 1) {
          oledFrame++;  //下一页
          if (oledFrame > 2) {
            oledFrame = 1;
          }
          OLED_Clear();
        }
      }

      if (oledFrame == 1) {  // 第一页显示服务器信息
        serverInfo_Display();
      } else {                // 第二页显示时钟
        oledClock_Display();  // 显示表盘和指针
      }

      // 松手检测
      switchState = digitalRead(BTN_BOOT_PIN);
      while (switchState == SWITCH_ON) {
        switchState = digitalRead(BTN_BOOT_PIN);
        vTaskDelay(50 / portTICK_PERIOD_MS);
      }

      // 更新息屏倒计时
      if (oledState) {
        timerRestart(tim1);  // 重置定时器1
        timerStop(tim1);
        timerStart(tim1);  // 使能定时器1
      } else {
        timerRestart(tim1);  // 重置定时器1
        timerStart(tim1);    // 使能定时器1
      }

      // 开定时器，定时完成息屏
      flag_tim1 = 0;
      oledState = 1;  // oled状态变为点亮

      // istack = uxTaskGetStackHighWaterMark(Task_Display);
      // printf("Task_Display istack = %d\n", istack);

    } else {

      if (oledState) {    // 显示屏处于点亮状态
        if (flag_tim1) {  // 息屏
          OLED_Clear();
          OLED_Display_Off();
          flag_tim1 = 0;
          oledState = 0;
          timerStop(tim1);
        } else if (flag_tim2) {    // 时钟触发刷新，1秒间隔
          if (oledFrame == 1) {    // 第一页，亮屏时刷新服务器信息
            serverInfo_Display();  // 显示服务器信息
          } else {                 // 第二页，亮屏时刷新时钟
            oledClock_Display();   // 显示表盘和指针
          }
          flag_tim2 = 0;
        }
      }
    }

    vTaskDelay(100 / portTICK_PERIOD_MS);
  }
}

// 服务器信息显示
void serverInfo_Display() {
  static uint8_t wifiState = 254;     // WiFi状态 0:WL_IDLE_STATUS, 1:WL_NO_SSID_AVAIL, 3:WL_CONNECTED, 4:WL_CONNECT_FAILED, 6:WL_DISCONNECTED. 254:WL_STOPPED
  static uint8_t flag_wifiState = 0;  // 判断WiFi是否掉线
  static uint8_t RSSI_value = 0;      // WiFi信号强度

  memset(oled_RAM, 0, 128 * 8 * sizeof(unsigned char));
  // OLED_ShowString_RAM(0, 0, "ESP32 WebServer", 16);
  OLED_ShowString_RAM(0, 0, "Battery:    %   ", 16);
  OLED_ShowNum_RAM(72, 0, batteryPercent, 3, 16);
  createBatTaskOnce();  // 创建更新电池电量任务
  if (isWifiOff) {
    OLED_ShowString_RAM(0, 2, "WLAN OFF", 16);

  } else {
    if (serverDisplayState == MY_SERVER_DP_STATE_AP) {
      if (ssid_hidden) {
        if (webDavState) {
          OLED_ShowString_RAM(0, 2, "Mode: AP*+DAV", 16);
        } else {
          OLED_ShowString_RAM(0, 2, "Mode: AP*", 16);
        }
      } else {
        if (webDavState) {
          OLED_ShowString_RAM(0, 2, "Mode: AP+DAV", 16);
        } else {
          OLED_ShowString_RAM(0, 2, "Mode: AP", 16);
        }
      }
      OLED_ShowString_RAM(0, 4, "Channel:", 16);
      OLED_ShowNum_RAM(72, 4, channel, 2, 16);
      OLED_ShowString_RAM(0, 6, (char *)APIPAD.c_str(), 16);  // 显示当前服务器IP

    } else if (serverDisplayState == MY_SERVER_DP_STATE_STA) {
      wifiState = WiFi.status();  // 读取WiFi状态
      if (webDavState) {
        OLED_ShowString_RAM(0, 2, "Mode: STA+DAV", 16);
      } else {
        OLED_ShowString_RAM(0, 2, "Mode: STA", 16);
      }
      if (wifiState == WL_CONNECTED) {
        if (flag_wifiState == 1) {
          STAIPAD = WiFi.localIP().toString();  // 刷新IP地址
          flag_wifiState = 0;
        }
        OLED_ShowString_RAM(0, 4, (char *)STAIPAD.c_str(), 16);  // 显示当前服务器IP
        OLED_ShowString_RAM(0, 6, "RSSI: -", 16);
        RSSI_value = -WiFi.RSSI();
        OLED_ShowNum_RAM(56, 6, RSSI_value, 2, 16);
        // Serial.println(WiFi.RSSI());
      } else if (wifiState == WL_IDLE_STATUS) {
        OLED_ShowString_RAM(0, 4, "Reconnecting", 16);
        flag_wifiState = 1;
      } else if (wifiState == WL_NO_SSID_AVAIL) {
        OLED_ShowString_RAM(0, 4, "No SSID Avail", 16);
        flag_wifiState = 1;
      } else if (wifiState == WL_CONNECT_FAILED) {
        OLED_ShowString_RAM(0, 4, "Connect Failed", 16);
        WiFi.reconnect();  // 尝试重新连接WiFi
        flag_wifiState = 1;
      } else if (wifiState == WL_CONNECTION_LOST) {
        OLED_ShowString_RAM(0, 4, "Connect Lost", 16);
        flag_wifiState = 1;
      } else if (wifiState == WL_DISCONNECTED) {
        OLED_ShowString_RAM(0, 4, "Disconnected", 16);
        flag_wifiState = 1;
      } else {
        OLED_ShowString_RAM(0, 4, "Failed", 16);
        flag_wifiState = 1;
      }
      // Serial.printf("WL: %d\n", wifiState);

    } else if (serverDisplayState == MY_SERVER_DP_STATE_AP_STA) {
      wifiState = WiFi.status();  // 读取WiFi状态
      if (ssid_hidden) {
        if (webDavState) {
          OLED_ShowString_RAM(0, 2, "Mode:AP*+STA+DAV", 16);
        } else {
          OLED_ShowString_RAM(0, 2, "Mode: AP*+STA", 16);
        }
      } else {
        if (webDavState) {
          OLED_ShowString_RAM(0, 2, "Mode: AP+STA+DAV", 16);
        } else {
          OLED_ShowString_RAM(0, 2, "Mode: AP+STA", 16);
        }
      }
      OLED_ShowString_RAM(0, 6, (char *)APIPAD.c_str(), 16);  // AP模式IP
      if (wifiState == WL_CONNECTED) {
        if (flag_wifiState == 1) {
          STAIPAD = WiFi.localIP().toString();  // 刷新IP地址
          flag_wifiState = 0;
        }
        OLED_ShowString_RAM(0, 4, (char *)STAIPAD.c_str(), 16);  // STA模式IP
      } else if (wifiState == WL_IDLE_STATUS) {
        OLED_ShowString_RAM(0, 4, "Reconnecting", 16);
        flag_wifiState = 1;
      } else if (wifiState == WL_NO_SSID_AVAIL) {
        OLED_ShowString_RAM(0, 4, "No SSID Avail", 16);
        flag_wifiState = 1;
      } else if (wifiState == WL_CONNECT_FAILED) {
        OLED_ShowString_RAM(0, 4, "Connect Failed", 16);
        WiFi.reconnect();  // 尝试重新连接WiFi
        flag_wifiState = 1;
      } else if (wifiState == WL_CONNECTION_LOST) {
        OLED_ShowString_RAM(0, 4, "Connect Lost", 16);
        flag_wifiState = 1;
      } else if (wifiState == WL_DISCONNECTED) {
        OLED_ShowString_RAM(0, 4, "Disconnected", 16);
        flag_wifiState = 1;
      } else {
        OLED_ShowString_RAM(0, 4, "Failed", 16);
        flag_wifiState = 1;
      }
      // Serial.printf("WL: %d\n", wifiState);


    } else if (serverDisplayState == MY_SERVER_DP_STATE_WIFI_SCAN) {
      OLED_ShowString_RAM(0, 2, "Mode: WIFI SACN", 16);
      OLED_ShowString_RAM(0, 4, "Channel:", 16);
      OLED_ShowNum_RAM(72, 4, channel, 2, 16);
      if (ssid_hidden) {
        OLED_ShowString_RAM(96, 4, "*", 16);
      }
      OLED_ShowString_RAM(0, 6, (char *)APIPAD.c_str(), 16);  // 显示当前服务器IP


    } else if (serverDisplayState == MY_SERVER_DP_STATE_CONFIG) {
      OLED_ShowString_RAM(0, 2, "Mode: CONFIG", 16);

      if (previousServerState == MY_SERVER_STATE_AP) {
        OLED_ShowString_RAM(0, 4, "Channel:", 16);
        OLED_ShowNum_RAM(72, 4, channel, 2, 16);
        if (ssid_hidden) {
          OLED_ShowString_RAM(96, 4, "*", 16);
        }
        OLED_ShowString_RAM(0, 6, (char *)APIPAD.c_str(), 16);  // 显示当前服务器IP

      } else if (previousServerState == MY_SERVER_STATE_STA) {
        if (wifiState == WL_CONNECTED) {
          if (flag_wifiState == 1) {
            STAIPAD = WiFi.localIP().toString();  // 刷新IP地址
            flag_wifiState = 0;
          }
          OLED_ShowString_RAM(0, 4, (char *)STAIPAD.c_str(), 16);  // 显示当前服务器IP
          OLED_ShowString_RAM(0, 6, "RSSI: -", 16);
          RSSI_value = -WiFi.RSSI();
          OLED_ShowNum_RAM(56, 6, RSSI_value, 2, 16);
          // Serial.println(WiFi.RSSI());
        } else if (wifiState == WL_IDLE_STATUS) {
          OLED_ShowString_RAM(0, 4, "Reconnecting", 16);
          flag_wifiState = 1;
        } else if (wifiState == WL_NO_SSID_AVAIL) {
          OLED_ShowString_RAM(0, 4, "No SSID Avail", 16);
          flag_wifiState = 1;
        } else if (wifiState == WL_CONNECT_FAILED) {
          OLED_ShowString_RAM(0, 4, "Connect Failed", 16);
          WiFi.reconnect();  // 尝试重新连接WiFi
          flag_wifiState = 1;
        } else if (wifiState == WL_CONNECTION_LOST) {
          OLED_ShowString_RAM(0, 4, "Connect Lost", 16);
          flag_wifiState = 1;
        } else if (wifiState == WL_DISCONNECTED) {
          OLED_ShowString_RAM(0, 4, "Disconnected", 16);
          flag_wifiState = 1;
        } else {
          OLED_ShowString_RAM(0, 4, "Failed", 16);
          flag_wifiState = 1;
        }
        // Serial.printf("WL: %d\n", wifiState);

      } else if (previousServerState == MY_SERVER_STATE_AP_STA) {
        OLED_ShowString_RAM(0, 6, (char *)APIPAD.c_str(), 16);  // AP模式IP
        if (wifiState == WL_CONNECTED) {
          if (flag_wifiState == 1) {
            STAIPAD = WiFi.localIP().toString();  // 刷新IP地址
            flag_wifiState = 0;
          }
          OLED_ShowString_RAM(0, 4, (char *)STAIPAD.c_str(), 16);  // STA模式IP
        } else if (wifiState == WL_IDLE_STATUS) {
          OLED_ShowString_RAM(0, 4, "Reconnecting", 16);
          flag_wifiState = 1;
        } else if (wifiState == WL_NO_SSID_AVAIL) {
          OLED_ShowString_RAM(0, 4, "No SSID Avail", 16);
          flag_wifiState = 1;
        } else if (wifiState == WL_CONNECT_FAILED) {
          OLED_ShowString_RAM(0, 4, "Connect Failed", 16);
          WiFi.reconnect();  // 尝试重新连接WiFi
          flag_wifiState = 1;
        } else if (wifiState == WL_CONNECTION_LOST) {
          OLED_ShowString_RAM(0, 4, "Connect Lost", 16);
          flag_wifiState = 1;
        } else if (wifiState == WL_DISCONNECTED) {
          OLED_ShowString_RAM(0, 4, "Disconnected", 16);
          flag_wifiState = 1;
        } else {
          OLED_ShowString_RAM(0, 4, "Failed", 16);
          flag_wifiState = 1;
        }
        // Serial.printf("WL: %d\n", wifiState);
      }


    } else if (serverDisplayState == MY_SERVER_DP_STATE_STA_CONNECT) {
      OLED_ShowString_RAM(0, 2, "Mode: STA       ", 16);
      OLED_ShowString_RAM(0, 4, "Connecting      ", 16);

    } else if (serverDisplayState == MY_SERVER_DP_STATE_AP_STA_CONNECT) {
      OLED_ShowString_RAM(0, 2, "Mode: AP+STA    ", 16);
      OLED_ShowString_RAM(0, 4, "Connecting      ", 16);

    } else {
      OLED_ShowString_RAM(0, 2, "ERROR", 16);
    }
  }
  OLED_Display();  // 全局刷新显示
}

// 定时器1中断
void ARDUINO_ISR_ATTR onTimer1() {
  flag_tim1 = 1;
}
// 定时器2中断
void ARDUINO_ISR_ATTR onTimer2() {
  flag_tim2 = 1;
  if (flag_timeSet)  // 网页配置时间
  {
    flag_timeSet = 0;
    hour = hour2;
    minute = minute2;
    second = second2;
  }
  clockRun();  // 时钟进位
}
