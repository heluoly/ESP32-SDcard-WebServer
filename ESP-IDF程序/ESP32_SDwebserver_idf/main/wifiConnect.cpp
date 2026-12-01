#include "wifiConnect.h"

extern bool mode_switch;
extern char nextServerState;

extern String STAIPAD;
extern String ssid;
extern String password;
extern char channel;
extern char ssid_hidden;
extern String pressid;
extern String prepassword;
extern char enableStaticIp;
extern IPAddress staticIp;
extern IPAddress gateway;
extern IPAddress subnet;
extern IPAddress dns;

const String htmlWIFIConnect1 = "<!doctype html><html><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><meta http-equiv=\"x-ua-compatible\" content=\"ie=edge\"><title>网页配网</title><script>var TIMEOUT_MS=60*1e3;function isValidIPv4(str){if(!str)return!1;var i,parts=str.split(\".\");if(parts.length!==4)return!1;for(i=0;i<4;i++){if(!/^(0|[1-9]\\d{0,2})$/.test(parts[i]))return!1;if(parseInt(parts[i],10)>255)return!1}return!0}function ipToInt(str){var p=str.split(\".\").map(Number);return(p[0]<<24|p[1]<<16|p[2]<<8|p[3])>>>0}function isValidSubnetMask(str){if(!isValidIPv4(str))return!1;var n=ipToInt(str),inv=~n>>>0;return(inv&inv+1)>>>0===0}function inSameSubnet(ip,gw,mask){var m=ipToInt(mask);return(ipToInt(ip)&m)>>>0===(ipToInt(gw)&m)>>>0}function wifi(){var ssid=s.value,password=p.value,ip2=ip.value,staticIp2=staticIp.value.trim(),gateway2=gateway.value.trim(),subnet2=subnet.value.trim(),dns2=dns.value.trim();if(ip2===\"1\"){if(!isValidIPv4(staticIp2)){alert(\"IP地址格式不正确\"),staticIp.focus();return}if(!isValidIPv4(gateway2)){alert(\"网关格式不正确\"),gateway.focus();return}if(!isValidSubnetMask(subnet2)){alert(\"子网掩码不正确\"),subnet.focus();return}if(!isValidIPv4(dns2)){alert(\"DNS 格式不正确\"),dns.focus();return}if(staticIp2===gateway2){alert(\"IP地址不能与网关相同\"),staticIp.focus();return}if(!inSameSubnet(staticIp2,gateway2,subnet2)){alert(\"IP地址与网关不在同一子网\"),staticIp.focus();return}}var xmlhttp=new XMLHttpRequest,finished=!1,timer=null,timer=setTimeout(function(){if(finished)return;finished=!0,xmlhttp.abort(),document.getElementById(\"loader\").style.display=\"none\",alert(\"连接超时\")},TIMEOUT_MS);xmlhttp.onload=function(){if(finished)return;finished=!0,clearTimeout(timer),document.getElementById(\"loader\").style.display=\"none\",alert(this.responseText)},xmlhttp.onerror=function(){if(finished)return;finished=!0,clearTimeout(timer),document.getElementById(\"loader\").style.display=\"none\",alert(\"连接失败\")},xmlhttp.open(\"GET\",\"/HandleWifi?ssid=\"+encodeURIComponent(ssid)+\"&password=\"+encodeURIComponent(password)+\"&ip=\"+ip2+\"&staticIp=\"+encodeURIComponent(staticIp2)+\"&gateway=\"+encodeURIComponent(gateway2)+\"&subnet=\"+encodeURIComponent(subnet2)+\"&dns=\"+encodeURIComponent(dns2),!0),xmlhttp.send(),document.getElementById(\"loader\").style.display=\"block\"}function c(e){document.getElementById(\"s\").value=e.innerText||e.textContent,document.getElementById(\"p\").focus()}function onStaticIpToggleChange(){var e,n,t=document.getElementById(\"ip\").checked;document.getElementById(\"ip\").value=t?\"1\":\"0\",document.getElementById(\"staticFields\").style.display=t?\"inline\":\"none\",n=[\"staticIp\",\"gateway\",\"subnet\",\"dns\"];for(e=0;e<n.length;e++)document.getElementById(n[e]).disabled=!t}function scan(){var t=new XMLHttpRequest,e=!1,n=null,n=setTimeout(function(){if(e)return;e=!0,t.abort(),document.getElementById(\"loader\").style.display=\"none\",alert(\"扫描超时\")},TIMEOUT_MS);t.onload=function(){if(e)return;e=!0,clearTimeout(n);var s=document.getElementById(\"scan\");document.getElementById(\"loader\").style.display=\"none\",s.innerHTML=this.responseText},t.onerror=function(){if(e)return;e=!0,clearTimeout(n),document.getElementById(\"loader\").style.display=\"none\",alert(\"扫描失败\")},t.open(\"GET\",\"/HandleScanWifi\",!0),t.send(),document.getElementById(\"loader\").style.display=\"block\"}</script><style>#loader{position:fixed;left:50%;top:50%;z-index:1;width:120px;height:120px;margin:-76px 0 0 -76px;border:16px solid #f3f3f3;border-radius:50%;border-top:16px solid #3498db;-webkit-animation:spin 2s linear infinite;animation:spin 2s linear infinite;backdrop-filter:blur(2px)}@-webkit-keyframes spin{0%{-webkit-transform:rotate(0)}100%{-webkit-transform:rotate(360deg)}}@keyframes spin{0%{transform:rotate(0)}100%{transform:rotate(360deg)}}.container{width:320px;margin:0 auto}</style></head><body><div style=\"display:none\" id=\"loader\"></div><div class=\"container\"><h2>网页配网</h2><form>WiFi名称：<input id='s' name='s' placeholder=\"请输入您WiFi的名称\"><br>WiFi密码：<input id='p' name='p' placeholder=\"请输入您WiFi的密码\"><br><label for=\"ip\">静态IP</label><input name=\"ip\" id=\"ip\" type=\"checkbox\" onclick=onStaticIpToggleChange()><div id=\"staticFields\" style=\"display:none\"><br>IP地址：<input name=\"staticIp\" id=\"staticIp\" maxlength=\"15\" value=\"";
const String htmlWIFIConnect2 = "\" disabled><br>网关：<input name=\"gateway\" id=\"gateway\" maxlength=\"15\" value=\"";
const String htmlWIFIConnect3 = "\" disabled><br>子网：<input name=\"subnet\" id=\"subnet\" maxlength=\"15\" value=\"";
const String htmlWIFIConnect4 = "\" disabled><br>DNS：<input name=\"dns\" id=\"dns\" maxlength=\"15\" value=\"";
const String htmlWIFIConnect5 = "\" disabled></div><br><br><input type=\"button\" value=\"扫描\" onclick=scan()> <input type=\"button\" value=\"连接\" onclick=wifi()></form><div id=\"scan\"></div><p><a href=\"/\">返回AP模式</a></p></div><script>onStaticIpToggleChange()</script></body></html>";


// 定义一个结构体，用于存放4位IP地址
struct struct_ipaddr {
  uint8_t ipaddr_temp[4];
};


// 发送配网页面
void handleRoot(AsyncWebServerRequest *request) {
  char buff[CONFIG_MAX_LENGTH];
  String staticIp1 = "";
  String gateway1 = "";
  String subnet1 = "";
  String dns1 = "";
  if (configRead(config_fs, "staticIp", "/config.txt", buff, CONFIG_MAX_LENGTH)) {
    staticIp1 = buff;
  }
  if (configRead(config_fs, "gateway", "/config.txt", buff, CONFIG_MAX_LENGTH)) {
    gateway1 = buff;
  }
  if (configRead(config_fs, "subnet", "/config.txt", buff, CONFIG_MAX_LENGTH)) {
    subnet1 = buff;
  }
  if (configRead(config_fs, "dns", "/config.txt", buff, CONFIG_MAX_LENGTH)) {
    dns1 = buff;
  }
  String message = htmlWIFIConnect1 + staticIp1 + htmlWIFIConnect2 + gateway1 + htmlWIFIConnect3 + subnet1 + htmlWIFIConnect4 + dns1 + htmlWIFIConnect5;
  request->send(200, "text/html", message);
}

// 扫描附近WIFI并返回
void HandleScanWifi(AsyncWebServerRequest *request) {
  uint8_t i = 0;
  String scanstr = "";
  // WiFi.scanNetworks will return the number of networks found
  uint8_t n = WiFi.scanNetworks();
  if (n <= 0) {
    // Serial.println("no networks found");
    scanstr += "NO WIFI";
  } else {
    scanstr += "<table><tr><th>序号</th><th>名称</th><th>强度</th></tr>";
    for (i = 0; i < n; i++) {
      scanstr += "<tr><td align=\"center\">" + String(i + 1) + "</td><td align=\"center\">" + "<a href='#p' onclick='c(this)'>" + WiFi.SSID(i) + "</a>" + "</td><td align=\"center\">" + WiFi.RSSI(i) + "</td></tr>";
    }
    scanstr += "</table>";
  }
  request->send(200, "text/html", scanstr);
}

// 尝试连接网页发送的WIFI
void HandleWifi(AsyncWebServerRequest *request) {
  String ssid2 = request->getParam("ssid")->value();          // 获取WIFI名称
  String password2 = request->getParam("password")->value();  // 获取WIFI密码
  String ip2 = request->getParam("ip")->value();              // 判断是DHCP连接还是静态IP连接
  String staticIp2 = request->getParam("staticIp")->value();  // 静获取态IP地址
  String gateway2 = request->getParam("gateway")->value();    // 静获取态IP网关
  String subnet2 = request->getParam("subnet")->value();      // 静获取态IP子网
  String dns2 = request->getParam("dns")->value();            // 静获取态IP的dns
  // Serial.println("received:" + ssid2);
  // Serial.println("ip:" + ip2);
  // Serial.println("staticIp:" + staticIp2);
  // Serial.println("gateway:" + gateway2);
  // Serial.println("subnet:" + subnet2);
  // Serial.println("dns:" + dns2);

  WiFi.disconnect(true, true);

  if (ip2 == "1")  // 配置静态IP情况
  {
    IPAddress staticIp3;
    IPAddress gateway3;
    IPAddress subnet3;
    IPAddress dns3;
    staticIp3.fromString(staticIp2);
    gateway3.fromString(gateway2);
    subnet3.fromString(subnet2);
    dns3.fromString(dns2);
    // Serial.println(staticIp2);
    // Serial.println(gateway2);
    // Serial.println(subnet2);
    // Serial.println(dns2);
    WiFi.config(staticIp3, gateway3, subnet3, dns3);
  } else  // DHCP情况
  {
    IPAddress ip0000(0, 0, 0, 0);
    WiFi.config(ip0000, ip0000, ip0000, ip0000);
  }

  // 尝试连接WIFI
  WiFi.begin((char *)ssid2.c_str(), (char *)password2.c_str());
  for (int i = 0; i < 9; i++)  // 超时判断，Async TCP 5秒不喂狗会重启
  {
    if (WiFi.status() == WL_CONNECTED)  // 如果检测到状态为成功连接WIFI
    {
      // Serial.printf("SSID:%s\r\n", WiFi.SSID().c_str());
      // Serial.printf("PSW:%s\r\n", WiFi.psk().c_str());
      STAIPAD = WiFi.localIP().toString();

      // 写入配置文件当前连接的WiFi
      char filetxt[CONFIG_FILE_MAX_LENGTH] = { 0 };
      configWriteOpen(config_fs, "/config.txt", (char *)filetxt);
      configRewrite("pressid", (char *)ssid2.c_str(), (char *)filetxt);
      configRewrite("prepassword", (char *)password2.c_str(), (char *)filetxt);
      configRewrite("enableStaticIp", "0", (char *)filetxt);
      pressid = ssid2;
      prepassword = password2;
      enableStaticIp = 0;
      if (ip2 == "1")  // 保存静态IP
      {
        configRewrite("enableStaticIp", "1", (char *)filetxt);
        configRewrite("staticIp", (char *)staticIp2.c_str(), (char *)filetxt);
        configRewrite("gateway", (char *)gateway2.c_str(), (char *)filetxt);
        configRewrite("subnet", (char *)subnet2.c_str(), (char *)filetxt);
        configRewrite("dns", (char *)dns2.c_str(), (char *)filetxt);
        enableStaticIp = 1;
        staticIp.fromString(staticIp2);
        gateway.fromString(gateway2);
        subnet.fromString(subnet2);
        dns.fromString(dns2);
      }
      configWriteClose(config_fs, "/config.txt", (char *)filetxt);

      request->send(200, "text/html", "连接成功 IP: " + STAIPAD);  // 发送连接的IP地址
      nextServerState = MY_SERVER_STATE_AP_STA;                    // 配网成功，跳转到AP+STA模式
      mode_switch = 0;                                             // 函数跳出while循环，从而在loop函数中进入下一个模式

      return;  // 如果成功连接，则返回到主函数

    } else {
      vTaskDelay(500 / portTICK_PERIOD_MS);
    }
  }
  request->send(200, "text/html", "连接失败");
}

void wifi_handleNotFound(AsyncWebServerRequest *request) {
  String message = "File Not Found\n\nClient:" + request->client()->remoteIP().toString() + " " + request->url();
  request->send(404, "text/plain", message);
}
