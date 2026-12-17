#include "myServer.h"

// extern TaskHandle_t Task_Server;

extern AsyncWebServer esp32_server;  // 网页服务

extern bool hasSD;
extern bool ONE_BIT_MODE;

extern bool mode_switch;
extern bool isServerInitialized;

extern String APIPAD;
extern String STAIPAD;
extern String ssid;
extern String password;
extern char channel;
extern char ssid_hidden;
extern char startupMode;
extern String pressid;
extern String prepassword;
extern char enableIpv6;
extern char enableStaticIp;
extern IPAddress staticIp;
extern IPAddress gateway;
extern IPAddress subnet;
extern IPAddress dns;
extern char webDavState;
extern char webDavMode;
extern int webDavPort;

// ap:1 sta:2 ap+sta:3 wificonnect:4 serverconfig:5
extern char previousServerState;
extern char currentServerState;
extern char nextServerState;

extern char serverDisplayState;

const String htmlHeader = "<!DOCTYPE html><html lang=\"zh-CN\"><head><meta charset=\"UTF-8\"><meta name=\"viewport\" content=\"width=device-width\">";


// 跳转网页配网
void wifiConnect(AsyncWebServerRequest *request) {
  AsyncWebServerResponse *response = request->beginResponse(200, "text/html", htmlHeader + "</head><body><center><h2>请稍等</h2></center></body></html>");
  response->addHeader("Refresh", "1; url=/wifiConnect");  // 等待3秒刷新
  response->addHeader("Connection", "close");
  request->send(response);
  nextServerState = MY_SERVER_STATE_WIFI_CONNECT;
  mode_switch = 0;  // 使下面的函数跳出while循环，从而在loop函数中进入下一个模式
}
// 跳转服务器配置
void serverConfig(AsyncWebServerRequest *request) {
  AsyncWebServerResponse *response = request->beginResponse(200, "text/html", htmlHeader + "</head><body><center><h2>请稍等</h2></center></body></html>");
  response->addHeader("Refresh", "1; url=/serverConfig");  // 等待3秒刷新
  response->addHeader("Connection", "close");
  request->send(response);
  nextServerState = MY_SERVER_STATE_CONFIG;
  mode_switch = 0;  // 使下面的函数跳出while循环，从而在loop函数中进入下一个模式
}

// 返回AP模式
void backToAP(AsyncWebServerRequest *request) {
  AsyncWebServerResponse *response = request->beginResponse(200, "text/html", htmlHeader + "</head><body><center><h2>请稍等</h2></center></body></html>");
  response->addHeader("Refresh", "1; url=/");  // 等待3秒刷新
  response->addHeader("Connection", "close");
  request->send(response);
  mode_switch = 0;  // 使下面的函数跳出while循环，从而在loop函数中进入下一个模式
}
// 返回服务器
void backToServer(AsyncWebServerRequest *request) {
  AsyncWebServerResponse *response = request->beginResponse(200, "text/html", htmlHeader + "</head><body><center><h2>请稍等</h2></center></body></html>");
  response->addHeader("Refresh", "3; url=/");  // 等待3秒刷新
  response->addHeader("Connection", "close");
  request->send(response);
  mode_switch = 0;  // 使下面的函数跳出while循环，从而在loop函数中进入下一个模式
}
// 发送模式转换页面
void pageModeConversion(AsyncWebServerRequest *request) {
  String message = htmlHeader;
  message += "<title>服务器模式转换</title><style>.container { width: 320px; margin: 0 auto; }</style></head><body><div class=\"container\"><h2>服务器模式转换</h2>";
  if (currentServerState == MY_SERVER_STATE_AP) {
    message += "<h3>当前模式：AP模式</h3>IP地址：<br>";
    message += APIPAD;
    message += "<p><a href=\"/modeConversion?nextServerState=2\">转换为STA模式</a></p><p><a href=\"/modeConversion?nextServerState=3\">转换为AP+STA模式</a></p><p><a href=\"/wifiConnect\">网页配网</a></p><p><a href=\"/\">返回主页</a></p></div></body></html>";
  } else if (currentServerState == MY_SERVER_STATE_STA) {
    message += "<h3>当前模式：STA模式</h3>IP地址：<br>";
    message += WiFi.localIP().toString();
    message += "<br>";
    if (enableIpv6) {
      String ipv6Local = WiFi.linkLocalIPv6().toString();
      if (ipv6Local != "::") {
        message += ipv6Local;
        message += "<br>";
      }
      String ipv6Global = WiFi.globalIPv6().toString();
      if (ipv6Global != "::") {
        message += ipv6Global;
        message += "<br>";
      }
    }
    message += "<p><a href=\"/modeConversion?nextServerState=1\">转换为AP模式</a></p><p><a href=\"/modeConversion?nextServerState=3\">转换为AP+STA模式</a></p><p><a href=\"/\">返回主页</a></p></div></body></html>";
  } else if (currentServerState == MY_SERVER_STATE_AP_STA) {
    message += "<h3>当前模式：AP+STA模式</h3>IP地址：<br>";
    message += APIPAD;
    message += "<br>";
    message += WiFi.localIP().toString();
    message += "<br>";
    if (enableIpv6) {
      String ipv6Local = WiFi.linkLocalIPv6().toString();
      if (ipv6Local != "::") {
        message += ipv6Local;
        message += "<br>";
      }
      String ipv6Global = WiFi.globalIPv6().toString();
      if (ipv6Global != "::") {
        message += ipv6Global;
        message += "<br>";
      }
    }
    message += "<p><a href=\"/modeConversion?nextServerState=1\">转换为AP模式</a></p><p><a href=\"/modeConversion?nextServerState=2\">转换为STA模式</a></p><p><a href=\"/\">返回主页</a></p></div></body></html>";
  }
  request->send(200, "text/html", message);
}
// 模式转换处理函数
void modeConversion(AsyncWebServerRequest *request) {
  char nextServerState3 = 0;
  String nextServerState2 = request->getParam("nextServerState")->value();
  nextServerState3 = String2Char((char *)nextServerState2.c_str());
  nextServerState = nextServerState3;
  AsyncWebServerResponse *response = request->beginResponse(200, "text/html", htmlHeader + "</head><body><center><h2>转换完成</h2></center></body></html>");

  if (currentServerState == MY_SERVER_STATE_AP) {
    if (nextServerState == MY_SERVER_STATE_AP_STA) {
      response->addHeader("Refresh", "3; url=/");  // 等待3秒刷新
      response->addHeader("Connection", "close");
    }
  } else if (currentServerState == MY_SERVER_STATE_STA) {
    if (nextServerState == MY_SERVER_STATE_AP_STA) {
      response->addHeader("Refresh", "3; url=/");  // 等待3秒刷新
      response->addHeader("Connection", "close");
    }
  } else if (currentServerState == MY_SERVER_STATE_AP_STA) {
    response->addHeader("Refresh", "3; url=/");  // 等待3秒刷新
    response->addHeader("Connection", "close");
  }

  request->send(response);
  vTaskDelay(500 / portTICK_PERIOD_MS);
  mode_switch = 0;  // 使下面的函数跳出while循环，从而在loop函数中进入下一个模式
}

// 读取SD卡中保存的热点名称和密码
void WiFiconfigRead() {
  char buff[CONFIG_MAX_LENGTH];
  if (configRead(config_fs, "ssid", "/config.txt", buff, CONFIG_MAX_LENGTH)) {
    ssid = buff;
  }
  if (configRead(config_fs, "password", "/config.txt", buff, CONFIG_MAX_LENGTH)) {
    password = buff;
  }
  if (configRead(config_fs, "channel", "/config.txt", buff, CONFIG_MAX_LENGTH)) {
    channel = String2Char((char *)buff);
  }
  if (configRead(config_fs, "startupMode", "/config.txt", buff, CONFIG_MAX_LENGTH)) {
    startupMode = String2Char((char *)buff);
  }
  if (configRead(config_fs, "pressid", "/config.txt", buff, CONFIG_MAX_LENGTH)) {
    pressid = buff;
  }
  if (configRead(config_fs, "prepassword", "/config.txt", buff, CONFIG_MAX_LENGTH)) {
    prepassword = buff;
  }
  if (configRead(config_fs, "enableIpv6", "/config.txt", buff, CONFIG_MAX_LENGTH)) {
    enableIpv6 = String2Char((char *)buff);
  }
  if (configRead(config_fs, "enableStaticIp", "/config.txt", buff, CONFIG_MAX_LENGTH)) {
    enableStaticIp = String2Char((char *)buff);
  }
  if (configRead(config_fs, "staticIp", "/config.txt", buff, CONFIG_MAX_LENGTH)) {
    staticIp.fromString(buff);
  }
  if (configRead(config_fs, "gateway", "/config.txt", buff, CONFIG_MAX_LENGTH)) {
    gateway.fromString(buff);
  }
  if (configRead(config_fs, "subnet", "/config.txt", buff, CONFIG_MAX_LENGTH)) {
    subnet.fromString(buff);
  }
  if (configRead(config_fs, "dns", "/config.txt", buff, CONFIG_MAX_LENGTH)) {
    dns.fromString(buff);
  }
  if (configRead(config_fs, "webDavMode", "/config.txt", buff, CONFIG_MAX_LENGTH)) {
    webDavMode = String2Char((char *)buff);
  }
  if (configRead(config_fs, "webDavPort", "/config.txt", buff, CONFIG_MAX_LENGTH)) {
    webDavPort = String2int((char *)buff);
  }
}

// 开启NAT
bool napt_ensure() {
  if (WiFi.status() != WL_CONNECTED || !WiFi.AP.started()) {
    return false;
  }
  return WiFi.AP.enableNAPT(true);
}
// 关闭NAT
void napt_disable() {
  if (WiFi.AP.started()) {
    WiFi.AP.enableNAPT(false);
  }
}

// AP模式
void server_ap() {
  // UBaseType_t istack;
  serverDisplayState = MY_SERVER_DP_STATE_AP;
  currentServerState = MY_SERVER_STATE_AP;
  nextServerState = MY_SERVER_STATE_AP;
  // WiFi.setAutoReconnect(false);
  WiFi.disconnect(false, true);
  // WiFi.softAPdisconnect(false);
  WiFi.mode(WIFI_AP);
  WiFi.enableIPv6(false);

  // IPAddress local_IP(192, 168, 1, 1);  // 配置ESP32的IP地址
  // IPAddress gateway(192, 168, 1, 1);   // 配置ESP32的网关
  // IPAddress subnet(255, 255, 255, 0);  // 配置ESP32的子网
  // WiFi.softAPConfig(local_IP, gateway, subnet);

  //WiFi.softAP(ssid, passphrase, channel, ssid_hidden, max_connection)
  WiFi.softAP((char *)ssid.c_str(), (char *)password.c_str(), channel, ssid_hidden, 4);  // 启动AP模式
  // Serial.println(ssid);
  // Serial.println(password);
  // Serial.print("主机名:");
  // Serial.println(WiFi.softAPgetHostname());
  // Serial.print("主机IP:");
  // Serial.println(WiFi.softAPIP());
  // Serial.print("主机SSID:");
  // Serial.println(WiFi.SSID());
  // Serial.print("主机广播IP:");
  // Serial.println(WiFi.softAPBroadcastIP());
  // Serial.print("主机mac地址:");
  // Serial.println(WiFi.softAPmacAddress());
  // Serial.print("主机连接个数:");
  // Serial.println(WiFi.softAPgetStationNum());

  APIPAD = WiFi.softAPIP().toString();  // 将当前IP地址存储起来


  if (!isServerInitialized) {  // 网页服务器未开启
    esp32_server.begin();
    isServerInitialized = 1;
  }

  esp32_server.onNotFound(handleUserRequest);                                          // fallback函数
  esp32_server.on("/filelist", HTTP_GET, listUploadFile);                              // 列出文件
  esp32_server.on("/downloadUploadFile", HTTP_GET, downloadUploadFile);                // 下载文件（断点续传）
  esp32_server.on("/deleteUploadFile", HTTP_GET, deleteUploadFile);                    // 删除文件
  esp32_server.on("/upload", HTTP_POST, uploadFileRespond, handleFileUpload);          // 上传文件
  esp32_server.on("/uploadRaw", HTTP_POST, uploadRawRespond, nullptr, handleRawBody);  // 二进制直传上传
  esp32_server.on("/uploadStatus", HTTP_GET, handleUploadStatus);                      // 查询上传状态（断点续传）
  esp32_server.on("/categorylist_mp4", HTTP_GET, listVideoCategories_mp4);             // 列出视频分类（mp4）
  esp32_server.on("/videolist_mp4", HTTP_GET, listVideo_mp4);                          // 列出视频列表（mp4）
  esp32_server.on("/openvideo_mp4", HTTP_GET, openVideo_mp4);                          // 打开视频（mp4）
  esp32_server.on("/saveText", HTTP_POST, handleSaveText);                             // 保存文本到txt文件
  esp32_server.on("/getText", HTTP_GET, handleGetText);                                // 读取文本到txt文件
  esp32_server.on("/wifiConnect", HTTP_GET, wifiConnect);                              // 跳转到网页配网
  esp32_server.on("/serverConfig", HTTP_GET, serverConfig);                            // 跳转到服务器配置
  esp32_server.on("/pageModeConversion", HTTP_GET, pageModeConversion);                // 模式转换网页
  esp32_server.on("/modeConversion", HTTP_GET, modeConversion);                        // 模式转换处理
  esp32_server.on("/setTime", HTTP_GET, setTime);                                      // 设置时间

  // 开启或关闭WebDAV
  handleWebDavService();

  while (mode_switch)  // 监听用户请求，直到模式转换
  {
    // istack = uxTaskGetStackHighWaterMark(Task_Server);
    // Serial.printf("Task_Server istack = %d\n", istack);
    vTaskDelay(100 / portTICK_PERIOD_MS);
  }
  // vTaskDelay(1000 / portTICK_PERIOD_MS);
  mode_switch = 1;
  esp32_server.reset();
  previousServerState = MY_SERVER_STATE_AP;
}

// STA模式
void server_sta() {
  // UBaseType_t istack;
  bool connectSuccess = 0;
  serverDisplayState = MY_SERVER_DP_STATE_STA_CONNECT;
  currentServerState = MY_SERVER_STATE_STA;
  nextServerState = MY_SERVER_STATE_AP;
  WiFi.softAPdisconnect(false);
  WiFi.mode(WIFI_STA);
  // IPv6
  if (enableIpv6) {
    WiFi.enableIPv6(true);
  } else {
    WiFi.enableIPv6(false);
  }
  // 静态IP
  if (WiFi.STA.getStatusBits() & ESP_NETIF_HAS_STATIC_IP_BIT) {  // 是否已经配置了静态IP
    WiFi.disconnect(false, false);
    if (enableStaticIp) {  // 启用静态IP功能
      WiFi.config(staticIp, gateway, subnet, dns);
    } else {
      WiFi.config(INADDR_NONE, INADDR_NONE, INADDR_NONE, INADDR_NONE, INADDR_NONE);
    }
  } else {
    if (enableStaticIp) {
      WiFi.disconnect(false, false);
      WiFi.config(staticIp, gateway, subnet, dns);
    }
  }

  // 尝试连接上次成功连接WIFI
  WiFi.begin((char *)pressid.c_str(), (char *)prepassword.c_str());
  for (char i = 0; i < 20; i++)  // 超时判断
  {
    if (WiFi.status() == WL_CONNECTED)  // 如果检测到状态为成功连接WIFI
    {
      connectSuccess = 1;
      // Serial.println('\n');
      // Serial.print("Connected to ");
      // Serial.println(WiFi.SSID());
      // Serial.print("IP address:\t");
      // Serial.println(WiFi.localIP());
      break;
    } else {
      vTaskDelay(500 / portTICK_PERIOD_MS);
      // Serial.print('.');
    }
  }

  if (connectSuccess) {
    serverDisplayState = MY_SERVER_DP_STATE_STA;
    STAIPAD = WiFi.localIP().toString();

    if (!isServerInitialized) {  // 网页服务器未开启
      esp32_server.begin();
      isServerInitialized = 1;
    }

    esp32_server.onNotFound(handleUserRequest);                                          // fallback函数
    esp32_server.on("/filelist", HTTP_GET, listUploadFile);                              // 列出文件
    esp32_server.on("/downloadUploadFile", HTTP_GET, downloadUploadFile);                // 下载文件（断点续传）
    esp32_server.on("/deleteUploadFile", HTTP_GET, deleteUploadFile);                    // 删除文件
    esp32_server.on("/upload", HTTP_POST, uploadFileRespond, handleFileUpload);          // 上传文件
    esp32_server.on("/uploadRaw", HTTP_POST, uploadRawRespond, nullptr, handleRawBody);  // 二进制直传上传
    esp32_server.on("/uploadStatus", HTTP_GET, handleUploadStatus);                      // 查询上传状态（断点续传）
    esp32_server.on("/categorylist_mp4", HTTP_GET, listVideoCategories_mp4);             // 列出视频分类（mp4）
    esp32_server.on("/videolist_mp4", HTTP_GET, listVideo_mp4);                          // 列出视频列表（mp4）
    esp32_server.on("/openvideo_mp4", HTTP_GET, openVideo_mp4);                          // 打开视频（mp4）
    esp32_server.on("/saveText", HTTP_POST, handleSaveText);                             // 保存文本到txt文件
    esp32_server.on("/getText", HTTP_GET, handleGetText);                                // 读取文本到txt文件
    esp32_server.on("/serverConfig", HTTP_GET, serverConfig);                            // 跳转到服务器配置
    esp32_server.on("/pageModeConversion", HTTP_GET, pageModeConversion);                // 模式转换网页
    esp32_server.on("/modeConversion", HTTP_GET, modeConversion);                        // 模式转换处理
    esp32_server.on("/setTime", HTTP_GET, setTime);                                      // 设置时间

    // Serial.println("HTTP server started");
    // vTaskDelay(3000 / portTICK_PERIOD_MS);

    // 创建网络时间同步任务
    createSntpTaskOnce();

    // 开启或关闭WebDAV
    handleWebDavService();

    while (mode_switch)  // 监听用户请求，直到模式转换
    {
      // istack = uxTaskGetStackHighWaterMark(Task_Server);
      // Serial.printf("Task_Server istack = %d\n", istack);
      vTaskDelay(100 / portTICK_PERIOD_MS);
    }
    // vTaskDelay(1000 / portTICK_PERIOD_MS);
    mode_switch = 1;
    esp32_server.reset();
  }
  previousServerState = MY_SERVER_STATE_STA;
}

// AP+STA模式
void server_ap_sta() {
  // UBaseType_t istack;
  bool connectSuccess = 0;
  serverDisplayState = MY_SERVER_DP_STATE_AP_STA_CONNECT;
  currentServerState = MY_SERVER_STATE_AP_STA;
  nextServerState = MY_SERVER_STATE_AP;
  WiFi.mode(WIFI_AP_STA);
  // IPv6
  if (enableIpv6) {
    WiFi.enableIPv6(true);
  } else {
    WiFi.enableIPv6(false);
  }
  // 静态IP
  if (WiFi.STA.getStatusBits() & ESP_NETIF_HAS_STATIC_IP_BIT) {  // 是否已经配置了静态IP
    WiFi.disconnect(false, false);
    if (enableStaticIp) {  // 启用静态IP功能
      WiFi.config(staticIp, gateway, subnet, dns);
    } else {
      WiFi.config(INADDR_NONE, INADDR_NONE, INADDR_NONE, INADDR_NONE, INADDR_NONE);
    }
  } else {
    if (enableStaticIp) {
      WiFi.disconnect(false, false);
      WiFi.config(staticIp, gateway, subnet, dns);
    }
  }

  // 尝试连接上次成功连接WIFI
  WiFi.begin((char *)pressid.c_str(), (char *)prepassword.c_str());
  for (char i = 0; i < 20; i++)  // 超时判断
  {
    if (WiFi.status() == WL_CONNECTED)  // 如果检测到状态为成功连接WIFI
    {
      connectSuccess = 1;
      // Serial.println('\n');
      // Serial.print("Connected to ");
      // Serial.println(WiFi.SSID());
      // Serial.print("IP address:\t");
      // Serial.println(WiFi.localIP());
      break;
    } else {
      vTaskDelay(500 / portTICK_PERIOD_MS);
      // Serial.print('.');
    }
  }

  if (connectSuccess) {
    serverDisplayState = MY_SERVER_DP_STATE_AP_STA;
    STAIPAD = WiFi.localIP().toString();

    // WiFi.softAP(ssid, passphrase, channel, ssid_hidden, max_connection)
    WiFi.softAP((char *)ssid.c_str(), (char *)password.c_str(), channel, ssid_hidden, 4);  // 启动AP模式

    APIPAD = WiFi.softAPIP().toString();  // 将当前IP地址存储起来
    // 开启NAT
    while (!napt_ensure()) {
      vTaskDelay(100 / portTICK_PERIOD_MS);
    }

    if (!isServerInitialized) {  // 网页服务器未开启
      esp32_server.begin();
      isServerInitialized = 1;
    }

    esp32_server.onNotFound(handleUserRequest);                                          // fallback函数
    esp32_server.on("/filelist", HTTP_GET, listUploadFile);                              // 列出文件
    esp32_server.on("/downloadUploadFile", HTTP_GET, downloadUploadFile);                // 下载文件（断点续传）
    esp32_server.on("/deleteUploadFile", HTTP_GET, deleteUploadFile);                    // 删除文件
    esp32_server.on("/upload", HTTP_POST, uploadFileRespond, handleFileUpload);          // 上传文件
    esp32_server.on("/uploadRaw", HTTP_POST, uploadRawRespond, nullptr, handleRawBody);  // 二进制直传上传
    esp32_server.on("/uploadStatus", HTTP_GET, handleUploadStatus);                      // 查询上传状态（断点续传）
    esp32_server.on("/categorylist_mp4", HTTP_GET, listVideoCategories_mp4);             // 列出视频分类（mp4）
    esp32_server.on("/videolist_mp4", HTTP_GET, listVideo_mp4);                          // 列出视频列表（mp4）
    esp32_server.on("/openvideo_mp4", HTTP_GET, openVideo_mp4);                          // 打开视频（mp4）
    esp32_server.on("/saveText", HTTP_POST, handleSaveText);                             // 保存文本到txt文件
    esp32_server.on("/getText", HTTP_GET, handleGetText);                                // 读取文本到txt文件
    // esp32_server.on("/wifiConnect", HTTP_GET, wifiConnect);                      // 跳转到网页配网
    esp32_server.on("/serverConfig", HTTP_GET, serverConfig);              // 跳转到服务器配置
    esp32_server.on("/pageModeConversion", HTTP_GET, pageModeConversion);  // 模式转换网页
    esp32_server.on("/modeConversion", HTTP_GET, modeConversion);          // 模式转换处理
    esp32_server.on("/setTime", HTTP_GET, setTime);                        // 设置时间

    // Serial.println("HTTP server started");
    // vTaskDelay(3000 / portTICK_PERIOD_MS);

    // 创建网络时间同步任务
    createSntpTaskOnce();

    // 开启或关闭WebDAV
    handleWebDavService();

    while (mode_switch)  // 监听用户请求，直到模式转换
    {
      // istack = uxTaskGetStackHighWaterMark(Task_Server);
      // Serial.printf("Task_Server istack = %d\n", istack);
      vTaskDelay(100 / portTICK_PERIOD_MS);
    }
    // vTaskDelay(1000 / portTICK_PERIOD_MS);
    napt_disable();  // 关闭NAT
    mode_switch = 1;
    esp32_server.reset();
  }
  previousServerState = MY_SERVER_STATE_AP_STA;
}


// 网页配网
void server_wifi_connect() {
  serverDisplayState = MY_SERVER_DP_STATE_WIFI_SCAN;
  currentServerState = MY_SERVER_STATE_WIFI_CONNECT;
  nextServerState = MY_SERVER_STATE_AP;
  WiFi.mode(WIFI_AP_STA);

  esp32_server.onNotFound(wifi_handleNotFound);                  // 请求失败回调函数
  esp32_server.on("/wifiConnect", HTTP_GET, handleRoot);         // 发送配网页面
  esp32_server.on("/HandleWifi", HTTP_GET, HandleWifi);          // 尝试连接网页发送的WIFI
  esp32_server.on("/HandleScanWifi", HTTP_GET, HandleScanWifi);  // 扫描附近WIFI并返回
  esp32_server.on("/", HTTP_GET, backToAP);                      // 返回AP模式

  while (mode_switch) {
    vTaskDelay(100 / portTICK_PERIOD_MS);
  }
  vTaskDelay(1000 / portTICK_PERIOD_MS);  // 如果接收不到IP地址，增大该时延
  mode_switch = 1;
  esp32_server.reset();
  previousServerState = MY_SERVER_STATE_WIFI_CONNECT;
}

// 服务器配置
void server_config() {
  serverDisplayState = MY_SERVER_DP_STATE_CONFIG;
  currentServerState = MY_SERVER_STATE_CONFIG;

  esp32_server.onNotFound(config_handleNotFound);                              // 请求失败回调函数
  esp32_server.on("/serverConfig", HTTP_GET, pageConfigAP);                    // 发送配置主页
  esp32_server.on("/pageConfigAP", HTTP_GET, pageConfigAP);                    // 发送配置热点网页
  esp32_server.on("/configAP", HTTP_GET, configAP);                            // 配置热点
  esp32_server.on("/pageConfigAutoConnect", HTTP_GET, pageConfigAutoConnect);  // 发送配置WiFi自动连接网页
  esp32_server.on("/configAutoConnect", HTTP_GET, configAutoConnect);          // 保存WiFi自动连接配置
  esp32_server.on("/pageConfigWebDav", HTTP_GET, pageConfigWebDav);            // 发送配置WebDAV网页
  esp32_server.on("/configWebDav", HTTP_GET, configWebDav);                    // 保存WebDAV配置
  esp32_server.on("/", HTTP_GET, backToServer);                                // 返回AP模式
  while (mode_switch) {
    vTaskDelay(100 / portTICK_PERIOD_MS);
  }
  mode_switch = 1;
  esp32_server.reset();
  nextServerState = previousServerState;
  previousServerState = MY_SERVER_STATE_CONFIG;
}

// 服务器回调函数
void handleUserRequest(AsyncWebServerRequest *request) {
  String path = request->url();
  if (path.endsWith("/")) {
    path = "/index.html";
  }
  rangeFileServe(request, path);
}
