#include "serverConfig.h"

extern String ssid;
extern String password;
extern char channel;
extern char ssid_hidden;
extern char startupMode;
extern String pressid;
extern String prepassword;
extern char enableStaticIp;
extern IPAddress staticIp;
extern IPAddress gateway;
extern IPAddress subnet;
extern IPAddress dns;
extern char enableIpv6;
extern char webDavMode;
extern int webDavPort;

const String htmlAP1 = "<!DOCTYPE html><html><head><meta http-equiv=\"Content-Type\" content=\"text/html; charset=utf-8\" /><meta name=\"viewport\" content=\"width=device-width, initial-scale=1.0\" /><meta http-equiv=\"X-UA-Compatible\" content=\"ie=edge\" /><title>配置热点</title><style>.container {width: 320px;margin: 0 auto;}</style></head><body><div class=\"container\">";
const String htmlAP2 = "<h2>配置热点</h2><form action=\"/configAP\">热点名称： <input name=\"hotspotName\" type=\"text\" value=\"";
const String htmlAP3 = "\" required=\"required\" maxlength=\"63\" placeholder=\"请输入热点名称\" /><br>热点密码： <input name=\"hotspotPassword\" type=\"text\" value=\"";
const String htmlAP4 = "\" onkeyup=\"value=value.replace(/[\u4e00-\u9fa5]/ig,&#39;&#39;)\" required=\"required\" maxlength=\"63\" placeholder=\"密码请不要少于8位\" /><br>WIFI信道： <select name=\"channel\">";
const String htmlAP5 = "</select><br>WIFI隐身： <input name=\"hidden\" type=\"radio\" value=\"0\"";
const String htmlAP6 = "<br><br><input type=\"submit\" value=\"提交\" /></form><p><a href=\"/\">返回服务器</a> <a href=\"/pageConfigAutoConnect\">配置WiFi</a> <a href=\"/pageConfigWebDav\">配置WebDAV</a></p></div></body></html>";

const String htmlAutoConnect1 = "<!DOCTYPE html><html><head><meta http-equiv=\"Content-Type\" content=\"text/html; charset=utf-8\" /><meta name=\"viewport\" content=\"width=device-width, initial-scale=1.0\" /><meta http-equiv=\"X-UA-Compatible\" content=\"ie=edge\" /><title>配置WiFi自动连接</title><style>.container {width: 320px;margin: 0 auto;}</style></head><body><div class=\"container\">";
const String htmlAutoConnect2 = "<h2>配置WiFi自动连接</h2><form action=\"/configAutoConnect\" onsubmit=\"return checkForm()\">";
const String htmlAutoConnect3 = "WiFi名称： <input name=\"pressid\" type=\"text\" value=\"";
const String htmlAutoConnect4 = "\" required=\"required\" maxlength=\"63\" placeholder=\"请输入WiFi名称\" /><br>WiFi密码： <input name=\"prepassword\" type=\"text\" value=\"";
const String htmlAutoConnect5 = "\" required=\"required\" maxlength=\"63\" placeholder=\"密码请不要少于8位\" />";
const String htmlAutoConnect6 = "<br><br><input type=\"submit\" value=\"提交\" /></form><p><a href=\"/\">返回服务器</a> <a href=\"/pageConfigAP\">配置热点</a> <a href=\"/pageConfigWebDav\">配置WebDAV</a></p></div><script>function isValidIPv4(e){if(!e)return!1;var t,n=e.split(\".\");if(n.length!==4)return!1;for(t=0;t<4;t++){if(!/^(0|[1-9]\\d{0,2})$/.test(n[t]))return!1;if(parseInt(n[t],10)>255)return!1}return!0}function ipToInt(e){var t=e.split(\".\").map(Number);return(t[0]<<24|t[1]<<16|t[2]<<8|t[3])>>>0}function isValidSubnetMask(e){if(!isValidIPv4(e))return!1;var n=ipToInt(e),t=~n>>>0;return(t&t+1)>>>0===0}function inSameSubnet(e,t,n){var s=ipToInt(n);return(ipToInt(e)&s)>>>0===(ipToInt(t)&s)>>>0}function getStaticIpMode(){var e=document.querySelector('input[name=\"enableStaticIp\"]:checked');return e?e.value:\"0\"}function onStaticIpToggleChange(){var e,t,n=getStaticIpMode()===\"1\";document.getElementById(\"staticFields\").style.display=n?\"inline\":\"none\",t=[\"staticIp\",\"gateway\",\"subnet\",\"dns\"];for(e=0;e<t.length;e++)document.getElementById(t[e]).disabled=!n}function checkForm(){if(getStaticIpMode()!==\"1\")return!0;var e=document.getElementById(\"staticIp\").value.trim(),t=document.getElementById(\"gateway\").value.trim(),n=document.getElementById(\"subnet\").value.trim(),s=document.getElementById(\"dns\").value.trim();return isValidIPv4(e)?isValidIPv4(t)?isValidSubnetMask(n)?isValidIPv4(s)?e===t?(alert(\"IP地址不能与网关相同\"),document.getElementById(\"staticIp\").focus(),!1):inSameSubnet(e,t,n)?(document.getElementById(\"staticIp\").value=e,document.getElementById(\"gateway\").value=t,document.getElementById(\"subnet\").value=n,document.getElementById(\"dns\").value=s,!0):(alert(\"IP地址与网关不在同一子网\"),document.getElementById(\"staticIp\").focus(),!1):(alert(\"DNS 格式不正确\"),document.getElementById(\"dns\").focus(),!1):(alert(\"子网掩码不正确\"),document.getElementById(\"subnet\").focus(),!1):(alert(\"网关格式不正确\"),document.getElementById(\"gateway\").focus(),!1):(alert(\"IP地址格式不正确\"),document.getElementById(\"staticIp\").focus(),!1)}</script><script>onStaticIpToggleChange()</script></body></html>";

const String htmlStaticIp1 = "<br>静态IP功能： <input name=\"enableStaticIp\" type=\"radio\" value=\"0\" checked onchange=onStaticIpToggleChange()>关闭<input name=\"enableStaticIp\" type=\"radio\" value=\"1\" onchange=onStaticIpToggleChange()>开启";
const String htmlStaticIp2 = "<br>静态IP功能： <input name=\"enableStaticIp\" type=\"radio\" value=\"0\" onchange=onStaticIpToggleChange()>关闭<input name=\"enableStaticIp\" type=\"radio\" value=\"1\" checked onchange=onStaticIpToggleChange()>开启";
const String htmlStaticIp3 = "<div id=\"staticFields\" style=\"display:none\"><br>IP地址： <input name=\"staticIp\" id=\"staticIp\" maxlength=\"15\" value=\"";
const String htmlStaticIp4 = "\"><br>网关： <input name=\"gateway\" id=\"gateway\" maxlength=\"15\" value=\"";
const String htmlStaticIp5 = "\"><br>子网： <input name=\"subnet\" id=\"subnet\" maxlength=\"15\" value=\"";
const String htmlStaticIp6 = "\"><br>DNS： <input name=\"dns\" id=\"dns\" maxlength=\"15\" value=\"";
const String htmlStaticIp7 = "\"></div>";

const String htmlIpv6State1 = "<br>IPv6功能： <input name=\"enableIpv6\" type=\"radio\" value=\"0\" checked>关闭<input name=\"enableIpv6\" type=\"radio\" value=\"1\">开启";
const String htmlIpv6State2 = "<br>IPv6功能： <input name=\"enableIpv6\" type=\"radio\" value=\"0\">关闭<input name=\"enableIpv6\" type=\"radio\" value=\"1\" checked>开启";

const String htmlStartupMode1 = "<br>上电默认模式： <input name=\"startupMode\" type=\"radio\" value=\"1\" checked>AP<input name=\"startupMode\" type=\"radio\" value=\"2\">STA<input name=\"startupMode\" type=\"radio\" value=\"3\">AP+STA";
const String htmlStartupMode2 = "<br>上电默认模式： <input name=\"startupMode\" type=\"radio\" value=\"1\">AP<input name=\"startupMode\" type=\"radio\" value=\"2\" checked>STA<input name=\"startupMode\" type=\"radio\" value=\"3\">AP+STA";
const String htmlStartupMode3 = "<br>上电默认模式： <input name=\"startupMode\" type=\"radio\" value=\"1\">AP<input name=\"startupMode\" type=\"radio\" value=\"2\">STA<input name=\"startupMode\" type=\"radio\" value=\"3\" checked>AP+STA";

const String htmlWebDav1 = "<!DOCTYPE html><html><head><meta http-equiv=\"Content-Type\" content=\"text/html; charset=utf-8\" /><meta name=\"viewport\" content=\"width=device-width, initial-scale=1.0\" /><meta http-equiv=\"X-UA-Compatible\" content=\"ie=edge\" /><title>配置WebDAV</title><style>.container {width: 320px;margin: 0 auto;}</style></head><body><div class=\"container\">";
const String htmlWebDav2 = "<h2>配置WebDAV</h2><form action=\"/configWebDav\">WebDAV端口： <input name=\"webDavPort\" type=\"text\" value=\"";
const String htmlWebDav3 = "\" oninput=\"value=value.replace(/\\D/g, '')\" required=\"required\" maxlength=\"5\" placeholder=\"0 - 65535\" /><br>WebDAV模式： <input name=\"webDavMode\" type=\"radio\" value=\"0\"";
const String htmlWebDav4 = "<br><br><input type=\"submit\" value=\"提交\" /></form><p><a href=\"/\">返回服务器</a> <a href=\"/pageConfigAP\">配置热点</a> <a href=\"/pageConfigAutoConnect\">配置WiFi</a></p></div></body></html>";


const String htmlfoot = "<p><a href=\"/\">返回服务器</a> <a href=\"/pageConfigAP\">配置热点</a> <a href=\"/pageConfigAutoConnect\">配置WiFi</a> <a href=\"/pageConfigWebDav\">配置WebDAV</a></p></div></body></html>";


// 发送配置AP网页
void pageConfigAP(AsyncWebServerRequest *request) {
  int i = 1;
  String message = htmlAP1 + htmlAP2 + ssid + htmlAP3 + password + htmlAP4;
  for (i = 1; i < 14; i++) {
    message += "<option value=\"";
    message += String(i);
    if (i == channel) {
      message += "\" selected>";
    } else {
      message += "\">";
    }
    message += String(i);
    message += "</option>";
  }
  message += htmlAP5;
  if (ssid_hidden) {
    message += ">关闭<input name=\"hidden\" type=\"radio\" value=\"1\" checked>开启";
  } else {
    message += " checked>关闭<input name=\"hidden\" type=\"radio\" value=\"1\">开启";
  }

  if (startupMode == 1) {
    message += htmlStartupMode1;
  } else if (startupMode == 2) {
    message += htmlStartupMode2;
  } else if (startupMode == 3) {
    message += htmlStartupMode3;
  } else {
    message += htmlStartupMode1;
  }
  message += htmlAP6;
  request->send(200, "text/html", message);
}

// 保存修改的热点名称和密码
void configAP(AsyncWebServerRequest *request) {
  String ssid2 = request->getParam("hotspotName")->value();          // 获取热点名称
  String password2 = request->getParam("hotspotPassword")->value();  // 获取热点密码
  String channel2 = request->getParam("channel")->value();           // 获取AP信道
  String hidden2 = request->getParam("hidden")->value();             // 获取wifi隐身配置
  String startupMode2 = request->getParam("startupMode")->value();   // 获取上电默认模式
  String message = "";
  char filetxt[CONFIG_FILE_MAX_LENGTH] = { 0 };
  char flag = 0;
  flag = flag + configWriteOpen(config_fs, "/config.txt", filetxt);
  flag = flag + configRewrite("ssid", (char *)ssid2.c_str(), (char *)filetxt);
  flag = flag + configRewrite("password", (char *)password2.c_str(), (char *)filetxt);
  flag = flag + configRewrite("channel", (char *)channel2.c_str(), (char *)filetxt);
  flag = flag + configRewrite("startupMode", (char *)startupMode2.c_str(), (char *)filetxt);
  flag = flag + configWriteClose(config_fs, "/config.txt", (char *)filetxt);

  if (flag == 6) {
    ssid = ssid2;
    password = password2;
    channel = String2Char((char *)channel2.c_str());
    ssid_hidden = String2Char((char *)hidden2.c_str());
    startupMode = String2Char((char *)startupMode2.c_str());
    message += htmlAP1 + "<h2>配置成功</h2>" + htmlfoot;
    request->send(200, "text/html", message);
  } else {
    message += htmlAP1 + "<h2>配置失败</h2>" + htmlfoot;
    request->send(200, "text/html", message);
  }
}

//  发送配置WiFi自动连接网页
void pageConfigAutoConnect(AsyncWebServerRequest *request) {
  String message = htmlAutoConnect1 + htmlAutoConnect2 + htmlAutoConnect3;
  message += pressid;
  message += htmlAutoConnect4;
  message += prepassword;
  message += htmlAutoConnect5;
  // 静态IP
  if (enableStaticIp == 0) {
    message += htmlStaticIp1;
  } else if (enableStaticIp == 1) {
    message += htmlStaticIp2;
  }
  message += htmlStaticIp3;
  message += staticIp.toString();
  message += htmlStaticIp4;
  message += gateway.toString();
  message += htmlStaticIp5;
  message += subnet.toString();
  message += htmlStaticIp6;
  message += dns.toString();
  message += htmlStaticIp7;
  // IPv6
  if (enableIpv6 == 0) {
    message += htmlIpv6State1;
  } else if (enableIpv6 == 1) {
    message += htmlIpv6State2;
  }
  // 上电模式
  if (startupMode == 1) {
    message += htmlStartupMode1;
  } else if (startupMode == 2) {
    message += htmlStartupMode2;
  } else if (startupMode == 3) {
    message += htmlStartupMode3;
  } else {
    message += htmlStartupMode1;
  }
  message += htmlAutoConnect6;
  request->send(200, "text/html", message);
}

// 保存WiFi自动连接配置
void configAutoConnect(AsyncWebServerRequest *request) {
  String pressid2 = request->getParam("pressid")->value();                // 获取WiFi名称
  String prepassword2 = request->getParam("prepassword")->value();        // 获取WiFi密码
  String enableStaticIp2 = request->getParam("enableStaticIp")->value();  // 获取静态IP状态
  String enableIpv62 = request->getParam("enableIpv6")->value();          // 获取IPv6状态
  String startupMode2 = request->getParam("startupMode")->value();        // 获取上电默认模式
  String staticIp2 = "";
  String gateway2 = "";
  String subnet2 = "";
  String dns2 = "";
  String message = "";

  char enableStaticIp3 = 0;
  if (enableStaticIp2 == "1") {
    staticIp2 = request->getParam("staticIp")->value();  // 获取静态IP
    gateway2 = request->getParam("gateway")->value();    // 获取网关
    subnet2 = request->getParam("subnet")->value();      // 获取子网掩码
    dns2 = request->getParam("dns")->value();            // 获取dns
    enableStaticIp3 = 1;
  } else {
    enableStaticIp3 = 0;
  }

  char filetxt[CONFIG_FILE_MAX_LENGTH] = { 0 };
  char flag = 0;
  flag = flag + configWriteOpen(config_fs, "/config.txt", filetxt);
  flag = flag + configRewrite("startupMode", (char *)startupMode2.c_str(), (char *)filetxt);
  flag = flag + configRewrite("pressid", (char *)pressid2.c_str(), (char *)filetxt);
  flag = flag + configRewrite("prepassword", (char *)prepassword2.c_str(), (char *)filetxt);
  flag = flag + configRewrite("enableIpv6", (char *)enableIpv62.c_str(), (char *)filetxt);
  flag = flag + configRewrite("enableStaticIp", (char *)enableStaticIp2.c_str(), (char *)filetxt);
  if (enableStaticIp3) {
    flag = flag + configRewrite("staticIp", (char *)staticIp2.c_str(), (char *)filetxt);
    flag = flag + configRewrite("gateway", (char *)gateway2.c_str(), (char *)filetxt);
    flag = flag + configRewrite("subnet", (char *)subnet2.c_str(), (char *)filetxt);
    flag = flag + configRewrite("dns", (char *)dns2.c_str(), (char *)filetxt);
  }
  flag = flag + configWriteClose(config_fs, "/config.txt", (char *)filetxt);

  if ((enableStaticIp3 == 0 && flag == 7) || (enableStaticIp3 == 1 && flag == 11)) {
    pressid = pressid2;
    prepassword = prepassword2;
    enableIpv6 = String2Char((char *)enableIpv62.c_str());
    startupMode = String2Char((char *)startupMode2.c_str());
    enableStaticIp = String2Char((char *)enableStaticIp2.c_str());
    if (enableStaticIp3) {
      staticIp.fromString(staticIp2);
      gateway.fromString(gateway2);
      subnet.fromString(subnet2);
      dns.fromString(dns2);
    }
    message += htmlAutoConnect1 + "<h2>配置成功</h2>" + htmlfoot;
    request->send(200, "text/html", message);
  } else {
    message += htmlAutoConnect1 + "<h2>配置失败</h2>" + htmlfoot;
    request->send(500, "text/html", message);
  }
}

void config_handleNotFound(AsyncWebServerRequest *request) {
  String message = "File Not Found\n\nClient:" + request->client()->remoteIP().toString() + " " + request->url();
  request->send(404, "text/plain", message);
}

// 发送配置WebDAV网页
void pageConfigWebDav(AsyncWebServerRequest *request) {
  String message = htmlWebDav1 + htmlWebDav2;
  message += webDavPort;
  message += htmlWebDav3;
  if (webDavMode) {
    message += ">关闭<input name=\"webDavMode\" type=\"radio\" value=\"1\" checked>开启";
  } else {
    message += " checked>关闭<input name=\"webDavMode\" type=\"radio\" value=\"1\">开启";
  }
  message += htmlWebDav4;
  request->send(200, "text/html", message);
}

// 保存WebDAV配置
void configWebDav(AsyncWebServerRequest *request) {
  String webDavPort2 = request->getParam("webDavPort")->value();  // 获取WebDAV端口
  String webDavMode2 = request->getParam("webDavMode")->value();  // 获取WebDAV模式
  int webDavPort3 = String2int((char *)webDavPort2.c_str());
  String message = "";

  if (webDavPort3 < 0 || webDavPort3 > 65535) {
    message += htmlWebDav1 + "<h2>WebDAV端口异常</h2>" + htmlfoot;
    request->send(200, "text/html", message);

  } else {
    char filetxt[CONFIG_FILE_MAX_LENGTH] = { 0 };
    char flag = 0;
    flag = flag + configWriteOpen(config_fs, "/config.txt", filetxt);
    flag = flag + configRewrite("webDavPort", (char *)webDavPort2.c_str(), (char *)filetxt);
    flag = flag + configRewrite("webDavMode", (char *)webDavMode2.c_str(), (char *)filetxt);
    flag = flag + configWriteClose(config_fs, "/config.txt", (char *)filetxt);

    if (flag == 4) {
      webDavPort = webDavPort3;
      webDavMode = String2Char((char *)webDavMode2.c_str());
      message += htmlWebDav1 + "<h2>配置成功</h2>" + htmlfoot;
      request->send(200, "text/html", message);
    } else {
      message += htmlWebDav1 + "<h2>配置失败</h2>" + htmlfoot;
      request->send(200, "text/html", message);
    }
  }
}
