#include "WebDAV.h"
#include "sdFile64.h"

AsyncWebServer *esp32_server_WebDAV = nullptr;
extern char webDavState;
extern char webDavMode;
extern int webDavPort;

const char *wdays[] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
const char *months[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };

// 所有已实现方法（OPTIONS 响应的 Allow 头，以及 405 响应共用）
static const char *const kWebDavAllow = "OPTIONS, GET, HEAD, PROPFIND, PUT, DELETE, MKCOL, COPY, MOVE";

// time_t → HTTP 日期字符串
String date2date(time_t date) {
  tm *gTm = gmtime(&date);
  char buf[40];
  snprintf(buf, sizeof(buf), "%s, %02d %s %04d %02d:%02d:%02d GMT",
           wdays[gTm->tm_wday],
           gTm->tm_mday,
           months[gTm->tm_mon],
           gTm->tm_year + 1900,
           gTm->tm_hour,
           gTm->tm_min,
           gTm->tm_sec);
  return buf;
}

bool notEncodable(char c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~' || c == '/';
}

char itoH(int c) {
  return c <= 9 ? c + '0' : c - 10 + 'A';
}

String c2enc(const String &decoded) {
  size_t l = decoded.length();
  for (size_t i = 0; i < decoded.length(); i++)
    if (!notEncodable(decoded[i]))
      l += 2;

  String ret;
  ret.reserve(l);
  for (size_t i = 0; i < decoded.length(); i++) {
    char c = decoded[i];
    if (notEncodable(c))
      ret += c;
    else {
      ret += '%';
      ret += itoH(c >> 4);
      ret += itoH(c & 0xf);
    }
  }
  return ret;
}

/* ============================================================================
 * 路径与状态工具
 * ========================================================================== */

// 把 URL 路径整理成内部使用的绝对路径：
//  - 必须以 '/' 开头
//  - 合并重复的 '/'，去掉末尾的 '/'（根目录除外）
//  - 拒绝 '\'、控制字符以及 "." / ".." 路径段
// 注意：request->url() 已经由 Web 服务器做过一次 URL 解码。
static bool webdavNormalizePath(const String &raw, String &normalized) {
  if (raw.length() == 0 || raw[0] != '/') {
    return false;
  }

  String out;
  out.reserve(raw.length());
  for (size_t i = 0; i < raw.length(); i++) {
    char c = raw[i];
    unsigned char u = (unsigned char)c;
    if (u == 0 || u < 0x20 || u == 0x7F || c == '\\') {
      return false;
    }
    if (c == '/') {
      if (!out.endsWith("/")) {
        out += '/';
      }
    } else {
      out += c;
    }
  }
  while (out.length() > 1 && out.endsWith("/")) {
    out.remove(out.length() - 1);
  }

  // 逐段检查，拒绝 "." 和 ".."（例如 URL 解码后出现的 "%2e%2e"）
  int start = 0;
  while (start < (int)out.length()) {
    int slash = out.indexOf('/', start + 1);
    if (slash < 0) {
      slash = out.length();
    }
    int len = slash - (start + 1);
    if ((len == 1 && out[start + 1] == '.') ||
        (len == 2 && out[start + 1] == '.' && out[start + 2] == '.')) {
      return false;
    }
    start = slash;
  }

  normalized = out;
  return true;
}

static int webdavHexValue(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

// 解析 MOVE 的 Destination 头。支持绝对 URI（http://host:port/path）、
// 绝对路径以及百分号编码。'+' 在路径中是普通字符，不按空格处理。
static bool webdavDecodeDestination(const String &value, String &decoded) {
  String dest = value;
  dest.trim();
  if (dest.length() == 0) {
    return false;
  }

  int scheme = dest.indexOf("://");
  if (scheme >= 0) {
    if (scheme == 0) {
      return false;
    }
    for (int i = 0; i < scheme; i++) {
      unsigned char c = (unsigned char)dest[i];
      if (!isalnum(c) && c != '+' && c != '-' && c != '.') {
        return false;
      }
    }
    int slash = dest.indexOf('/', scheme + 3);
    dest = (slash < 0) ? String("/") : dest.substring(slash);
  }

  int query = dest.indexOf('?');
  if (query >= 0) {
    dest.remove(query);
  }
  int fragment = dest.indexOf('#');
  if (fragment >= 0) {
    dest.remove(fragment);
  }

  decoded = "";
  decoded.reserve(dest.length());
  for (size_t i = 0; i < dest.length(); i++) {
    char c = dest[i];
    if (c == '%') {
      if (i + 2 >= dest.length()) {
        return false;
      }
      int hi = webdavHexValue(dest[i + 1]);
      int lo = webdavHexValue(dest[i + 2]);
      if (hi < 0 || lo < 0) {
        return false;
      }
      decoded += (char)((hi << 4) | lo);
      i += 2;
    } else {
      decoded += c;
    }
  }
  return true;
}

static char webdavLowerAscii(char c) {
  return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

// FAT/exFAT 文件名大小写不敏感，这里按 ASCII 大小写不敏感比较
static bool webdavPathEquals(const String &a, const String &b) {
  if (a.length() != b.length()) {
    return false;
  }
  for (size_t i = 0; i < a.length(); i++) {
    if (webdavLowerAscii(a[i]) != webdavLowerAscii(b[i])) {
      return false;
    }
  }
  return true;
}

// candidate 是否位于 parent 目录内部（两者都应是归一化后的绝对路径）
static bool webdavIsChildPath(const String &parent, const String &candidate) {
  size_t plen = parent.length();
  if (candidate.length() <= plen) {
    return false;
  }
  if (plen == 1 && parent[0] == '/') {
    return candidate[0] == '/';
  }
  for (size_t i = 0; i < plen; i++) {
    if (webdavLowerAscii(parent[i]) != webdavLowerAscii(candidate[i])) {
      return false;
    }
  }
  return candidate[plen] == '/';
}

// sd64::stat + 根目录特判
static bool webdavStat(const String &path, uint64_t &size, bool &isDir) {
  if (path == "/") {
    size = 0;
    isDir = true;
    return true;
  }
  return sd64::stat(path, size, isDir);
}

static bool webdavDriveError(FRESULT res) {
  return res == FR_INVALID_DRIVE || res == FR_NOT_ENABLED;
}

static void sendPlainStatus(AsyncWebServerRequest *request, int code, const char *message) {
  if (request->isSent() || request->getResponse() != nullptr) {
    return;
  }
  request->send(code, "text/plain; charset=utf-8", message);
}

static void sendMethodNotAllowed(AsyncWebServerRequest *request) {
  if (request->isSent() || request->getResponse() != nullptr) {
    return;
  }
  AsyncWebServerResponse *response = request->beginResponse(405, "text/plain; charset=utf-8", "Method Not Allowed");
  response->addHeader("Allow", kWebDavAllow);
  request->send(response);
}

/* ============================================================================
 * FatFs 目录/文件删除
 * ========================================================================== */

// 删除只读文件时先去掉只读属性再重试
static FRESULT webdavUnlinkFat(const String &fatPath) {
  FRESULT res = f_unlink(fatPath.c_str());
  if (res == FR_DENIED) {
    if (f_chmod(fatPath.c_str(), 0, AM_RDO) == FR_OK) {
      res = f_unlink(fatPath.c_str());
    }
  }
  return res;
}

// 迭代式递归删除：pending 保存待展开的目录，dirs 按“父目录先于子目录”的顺序记录目录，
// 展开完成后再逆序删除目录，避免深目录递归导致任务栈溢出。
static FRESULT webdavRemoveTreeFat(const String &rootFat) {
  FILINFO info;
  FRESULT res = f_stat(rootFat.c_str(), &info);
  if (res != FR_OK) {
    return res;
  }
  if (!(info.fattrib & AM_DIR)) {
    return webdavUnlinkFat(rootFat);
  }

  std::vector<String> pending;
  std::vector<String> dirs;
  pending.push_back(rootFat);

  while (!pending.empty()) {
    String dirPath = pending.back();
    pending.pop_back();

    FF_DIR dir;
    res = f_opendir(&dir, dirPath.c_str());
    if (res != FR_OK) {
      return res;
    }

    String base = dirPath;
    if (!base.endsWith("/")) {
      base += "/";
    }

    for (;;) {
      FILINFO child;
      res = f_readdir(&dir, &child);
      if (res != FR_OK || child.fname[0] == '\0') {
        break;
      }
      if (strcmp(child.fname, ".") == 0 || strcmp(child.fname, "..") == 0) {
        continue;
      }

      String childPath = base + child.fname;
      if (child.fattrib & AM_DIR) {
        pending.push_back(childPath);
      } else {
        res = webdavUnlinkFat(childPath);
        if (res != FR_OK) {
          break;
        }
      }
    }
    f_closedir(&dir);
    if (res != FR_OK) {
      return res;
    }
    dirs.push_back(dirPath);
  }

  for (auto it = dirs.rbegin(); it != dirs.rend(); ++it) {
    res = webdavUnlinkFat(*it);
    if (res != FR_OK) {
      return res;
    }
  }
  return FR_OK;
}

static int webdavDeleteErrorStatus(FRESULT res) {
  switch (res) {
    case FR_NO_FILE:
    case FR_NO_PATH:
      return 404;
    case FR_DENIED:
    case FR_WRITE_PROTECTED:
      return 403;
    case FR_INVALID_NAME:
      return 400;
    default:
      return 500;
  }
}

/* ============================================================================
 * PUT：双缓冲异步写文件（参考 upload.cpp 的 uploadWriterTask 实现）
 *
 * 网络回调运行在 AsyncTCP 任务中，直接把数据写入 SD 卡会阻塞其他网络事件；
 * 这里把收到的数据放入缓冲区，由独立的高优先级任务负责 f_write。
 * ========================================================================== */

static constexpr size_t kPutBufferSize = 32 * 1024;
static constexpr uint8_t kPutBufferCount = 2;
static constexpr uint8_t kPutNoBuffer = 0xFF;
static constexpr uint8_t kPutFinishMarker = 0xFE;
static constexpr UBaseType_t kPutWriterPriority = tskIDLE_PRIORITY + 4;
static constexpr BaseType_t kPutWriterCore = 1;
static constexpr size_t kPutWriterStack = 4096;

struct PutContext {
  FIL fil{};
  bool open = false;
  volatile bool failed = false;
  volatile bool finishQueued = false;
  volatile bool done = false;
  FRESULT error = FR_OK;
  bool existed = false;
  String path;
  uint8_t *buf[kPutBufferCount] = { nullptr, nullptr };
  size_t pendingLen[kPutBufferCount] = { 0, 0 };
  uint8_t writeIndex = kPutNoBuffer;
  size_t writeLen = 0;
  QueueHandle_t freeQueue = nullptr;
  QueueHandle_t readyQueue = nullptr;
  TaskHandle_t writerTask = nullptr;
};

static void putDestroyContext(PutContext *ctx) {
  if (ctx == nullptr) {
    return;
  }
  if (ctx->freeQueue != nullptr) {
    vQueueDelete(ctx->freeQueue);
    ctx->freeQueue = nullptr;
  }
  if (ctx->readyQueue != nullptr) {
    vQueueDelete(ctx->readyQueue);
    ctx->readyQueue = nullptr;
  }
  for (uint8_t i = 0; i < kPutBufferCount; i++) {
    if (ctx->buf[i] != nullptr) {
      heap_caps_free(ctx->buf[i]);
      ctx->buf[i] = nullptr;
    }
  }
  delete ctx;
}

static void putWriterTask(void *arg) {
  PutContext *ctx = static_cast<PutContext *>(arg);
  for (;;) {
    uint8_t index = 0;
    if (xQueueReceive(ctx->readyQueue, &index, portMAX_DELAY) != pdTRUE) {
      continue;
    }

    if (index == kPutFinishMarker) {
      if (ctx->open) {
        FRESULT res = f_close(&ctx->fil);
        ctx->open = false;
        if (res != FR_OK && !ctx->failed) {
          ctx->failed = true;
          ctx->error = res;
        }
      }
      ctx->done = true;
      vTaskDelete(NULL);
      return;
    }

    if (index < kPutBufferCount) {
      if (!ctx->failed) {
        size_t offset = 0;
        size_t length = ctx->pendingLen[index];
        while (offset < length) {
          UINT bytesWritten = 0;
          FRESULT res = f_write(&ctx->fil, ctx->buf[index] + offset, (UINT)(length - offset), &bytesWritten);
          if (res != FR_OK) {
            ctx->failed = true;
            ctx->error = res;
            break;
          }
          offset += bytesWritten;
          if (bytesWritten == 0) {
            // FatFs 在磁盘写满时可能返回 FR_OK 但一个字节也没写
            ctx->failed = true;
            ctx->error = FR_DENIED;
            break;
          }
        }
      }
      xQueueSend(ctx->freeQueue, &index, portMAX_DELAY);
    }
  }
}

static bool putStartWriter(PutContext *ctx) {
  ctx->freeQueue = xQueueCreate(kPutBufferCount, sizeof(uint8_t));
  ctx->readyQueue = xQueueCreate(kPutBufferCount + 1, sizeof(uint8_t));
  bool ok = (ctx->freeQueue != nullptr) && (ctx->readyQueue != nullptr);

  for (uint8_t i = 0; ok && i < kPutBufferCount; i++) {
    if (xQueueSend(ctx->freeQueue, &i, 0) != pdTRUE) {
      ok = false;
    }
  }

  if (ok) {
    ok = xTaskCreatePinnedToCore(
           putWriterTask, "webdav_put_writer", kPutWriterStack, ctx, kPutWriterPriority, &ctx->writerTask, kPutWriterCore
         ) == pdPASS;
  }

  if (!ok) {
    if (ctx->freeQueue != nullptr) {
      vQueueDelete(ctx->freeQueue);
      ctx->freeQueue = nullptr;
    }
    if (ctx->readyQueue != nullptr) {
      vQueueDelete(ctx->readyQueue);
      ctx->readyQueue = nullptr;
    }
  }
  return ok;
}

static bool putAcquireBuffer(PutContext *ctx) {
  for (;;) {
    if (ctx->failed || ctx->finishQueued) {
      return false;
    }
    uint8_t index = 0;
    if (xQueueReceive(ctx->freeQueue, &index, 0) == pdTRUE) {
      ctx->writeIndex = index;
      ctx->writeLen = 0;
      return true;
    }
    vTaskDelay(1);
  }
}

static bool putWrite(PutContext *ctx, const uint8_t *data, size_t len) {
  while (len > 0) {
    if (ctx->failed || ctx->finishQueued) {
      return false;
    }
    if (ctx->writeIndex == kPutNoBuffer) {
      if (!putAcquireBuffer(ctx)) {
        return false;
      }
    }

    size_t space = kPutBufferSize - ctx->writeLen;
    size_t n = (len < space) ? len : space;
    memcpy(ctx->buf[ctx->writeIndex] + ctx->writeLen, data, n);
    ctx->writeLen += n;
    data += n;
    len -= n;

    if (ctx->writeLen == kPutBufferSize) {
      uint8_t index = ctx->writeIndex;
      ctx->pendingLen[index] = kPutBufferSize;
      ctx->writeIndex = kPutNoBuffer;
      ctx->writeLen = 0;
      if (xQueueSend(ctx->readyQueue, &index, 0) != pdTRUE) {
        ctx->failed = true;
        return false;
      }
    }
  }
  return !ctx->failed;
}

static bool putEnqueueFinish(PutContext *ctx) {
  if (ctx == nullptr) {
    return false;
  }
  if (ctx->finishQueued) {
    return true;
  }

  if (ctx->writeIndex != kPutNoBuffer) {
    uint8_t index = ctx->writeIndex;
    size_t len = ctx->writeLen;
    ctx->writeIndex = kPutNoBuffer;
    ctx->writeLen = 0;
    if (ctx->failed || len == 0) {
      xQueueSend(ctx->freeQueue, &index, 0);
    } else {
      ctx->pendingLen[index] = len;
      if (xQueueSend(ctx->readyQueue, &index, 0) != pdTRUE) {
        ctx->failed = true;
        xQueueSend(ctx->freeQueue, &index, 0);
      }
    }
  }

  uint8_t marker = kPutFinishMarker;
  if (xQueueSend(ctx->readyQueue, &marker, 0) != pdTRUE) {
    return false;
  }
  ctx->finishQueued = true;
  return true;
}

static void putFinalizeAndWait(PutContext *ctx) {
  while (!ctx->finishQueued) {
    if (!putEnqueueFinish(ctx)) {
      vTaskDelay(1);
    }
  }
  while (!ctx->done) {
    vTaskDelay(1);
  }
}

// 等待写任务结束并释放上下文；failed 表示写入/关闭文件是否失败，error 为对应 FatFs 结果
static bool putFinishContext(PutContext *ctx, FRESULT &error) {
  putFinalizeAndWait(ctx);
  bool failed = ctx->failed;
  error = ctx->error;
  putDestroyContext(ctx);
  return failed;
}

// 客户端中途断开时丢弃未完成的文件（写任务关闭文件后再删除）
static void putReleaseIncomplete(PutContext *ctx) {
  if (ctx == nullptr) {
    return;
  }
  putFinalizeAndWait(ctx);
  webdavUnlinkFat(sd64::toFatPath(ctx->path));
  putDestroyContext(ctx);
}

static FRESULT putOpenTruncated(const String &path, FIL &fil) {
  String fatPath = sd64::toFatPath(path);
  FRESULT res = f_open(&fil, fatPath.c_str(), FA_READ | FA_WRITE | FA_CREATE_ALWAYS);
  if (webdavDriveError(res)) {
    sd64::init();
    fatPath = sd64::toFatPath(path);
    res = f_open(&fil, fatPath.c_str(), FA_READ | FA_WRITE | FA_CREATE_ALWAYS);
  }
  return res;
}

static void putSendOpenError(AsyncWebServerRequest *request, FRESULT res) {
  switch (res) {
    case FR_NO_PATH:
      sendPlainStatus(request, 409, "Conflict: parent collection does not exist");
      break;
    case FR_INVALID_NAME:
      sendPlainStatus(request, 400, "Bad Request: invalid file name");
      break;
    case FR_WRITE_PROTECTED:
    case FR_DENIED:
      sendPlainStatus(request, 403, "Forbidden: cannot write the target");
      break;
    case FR_NOT_READY:
    case FR_NOT_ENABLED:
    case FR_INVALID_DRIVE:
      sendPlainStatus(request, 503, "Service Unavailable: storage is not ready");
      break;
    case FR_TOO_MANY_OPEN_FILES:
      sendPlainStatus(request, 503, "Service Unavailable: too many open files");
      break;
    default:
      sendPlainStatus(request, 500, "Internal Server Error: cannot open the target");
      break;
  }
}

static PutContext *putCreateContext(AsyncWebServerRequest *request, const String &path, bool existed) {
  PutContext *ctx = new (std::nothrow) PutContext();
  if (ctx == nullptr) {
    sendPlainStatus(request, 500, "Internal Server Error: out of memory");
    return nullptr;
  }
  ctx->path = path;
  ctx->existed = existed;

  for (uint8_t i = 0; i < kPutBufferCount; i++) {
    ctx->buf[i] = static_cast<uint8_t *>(heap_caps_aligned_alloc(64, kPutBufferSize, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA | MALLOC_CAP_8BIT));
    if (ctx->buf[i] == nullptr) {
      ctx->buf[i] = static_cast<uint8_t *>(heap_caps_aligned_alloc(64, kPutBufferSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    }
    if (ctx->buf[i] == nullptr) {
      putDestroyContext(ctx);
      sendPlainStatus(request, 500, "Internal Server Error: out of memory");
      return nullptr;
    }
  }

  FRESULT res = putOpenTruncated(path, ctx->fil);
  if (res != FR_OK) {
    putDestroyContext(ctx);
    putSendOpenError(request, res);
    return nullptr;
  }
  ctx->open = true;

  if (!putStartWriter(ctx)) {
    f_close(&ctx->fil);
    ctx->open = false;
    webdavUnlinkFat(sd64::toFatPath(path));  // 不留下已被截断的残留文件
    putDestroyContext(ctx);
    sendPlainStatus(request, 500, "Internal Server Error: cannot start writer");
    return nullptr;
  }
  return ctx;
}

// 请求体回调：AsyncWebServer 在收到 PUT 正文时逐块调用（通过 onRequestBody 注册）
static void handleWebDavBody(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) {
  (void)total;
  if (request == nullptr || request->method() != HTTP_PUT) {
    return;
  }

  if (index == 0) {
    PutContext *previous = static_cast<PutContext *>(request->_tempObject);
    if (previous != nullptr) {
      request->_tempObject = nullptr;
      putReleaseIncomplete(previous);
    }
    if (request->isSent() || request->getResponse() != nullptr) {
      return;
    }

    String path;
    if (!webdavNormalizePath(request->url(), path)) {
      sendPlainStatus(request, 400, "Bad Request: invalid path");
      return;
    }
    if (request->hasHeader("Content-Range")) {
      sendPlainStatus(request, 400, "Bad Request: Content-Range is not supported for PUT");
      return;
    }

    uint64_t size = 0;
    bool isDir = false;
    bool existed = webdavStat(path, size, isDir);
    if (existed && isDir) {
      sendMethodNotAllowed(request);
      return;
    }

    PutContext *ctx = putCreateContext(request, path, existed);
    if (ctx == nullptr) {
      return;
    }
    request->_tempObject = ctx;
    request->onDisconnect([request]() {
      PutContext *c = static_cast<PutContext *>(request->_tempObject);
      if (c != nullptr) {
        request->_tempObject = nullptr;
        putReleaseIncomplete(c);
      }
    });
  }

  PutContext *ctx = static_cast<PutContext *>(request->_tempObject);
  if (ctx == nullptr || ctx->failed) {
    return;
  }
  if (len) {
    putWrite(ctx, data, len);
  }
}

/* ============================================================================
 * GET / HEAD / PROPFIND
 * ========================================================================== */

void handleGet(AsyncWebServerRequest *request) {
  String path;
  if (!webdavNormalizePath(request->url(), path)) {
    request->send(400, "text/plain", "Bad Request");
    return;
  }
  rangeFileServe(request, path);
}

// 构建 PROPFIND 的单条响应 XML
String buildPropResponse(const String &href, File file, bool isDir) {
  String xml = "<D:response>\n";
  xml += "<D:href>" + c2enc(href) + "</D:href>\n";
  xml += "<D:propstat>\n";
  xml += "<D:prop>\n";

  time_t lastWrite = file.getLastWrite();
  String dateStr = date2date(lastWrite);
  xml += "<D:getlastmodified>" + dateStr + "</D:getlastmodified>\n";
  // xml += "<D:creationdate>" + dateStr + "</D:creationdate>\n";

  if (isDir) {
    xml += "<D:resourcetype><D:collection/></D:resourcetype>\n";
  } else {
    xml += "<D:resourcetype/>\n";
    char sizeBuf[24];
    snprintf(sizeBuf, sizeof(sizeBuf), "%llu", (unsigned long long)sd64::fileSize(file.path()));
    xml += "<D:getcontentlength>" + String(sizeBuf) + "</D:getcontentlength>\n";
  }
  xml += "<D:displayname>" + String(file.name()) + "</D:displayname>\n";

  xml += "</D:prop>\n";
  xml += "<D:status>HTTP/1.1 200 OK</D:status>\n";
  xml += "</D:propstat>\n";
  xml += "</D:response>\n";
  return xml;
}

// 处理 PROPFIND 请求
void handlePropfind(AsyncWebServerRequest *request) {
  String path;
  if (!webdavNormalizePath(request->url(), path)) {
    request->send(400);
    return;
  }

  File entry = my_fs.open(path);
  if (!entry) {
    request->send(404);
    return;
  }
  bool isDir = entry.isDirectory();

  // 读取 Depth 头，默认为 1
  String depthStr = "1";
  if (request->hasHeader("Depth")) {
    depthStr = request->getHeader("Depth")->value();
    depthStr.trim();
  }
  int depth = (depthStr == "0") ? 0 : 1;  // 仅支持 0 或 1，infinity 暂降级为 1

  String xml = "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n";
  xml += "<D:multistatus xmlns:D=\"DAV:\">\n";

  // 自身属性
  xml += buildPropResponse(path, entry, isDir);

  // Depth 1 且为目录时，列出直接子项
  if (depth == 1 && isDir) {
    File child = entry.openNextFile();
    while (child) {
      String childHref = child.path();
      xml += buildPropResponse(childHref, child, child.isDirectory());
      child = entry.openNextFile();
    }
  }
  entry.close();

  xml += "</D:multistatus>";
  request->send(207, "application/xml; charset=utf-8", xml);
}

// HEAD：返回与 GET 相同的元数据（Content-Type / Content-Length / Last-Modified），但不发送正文。
// 注意：ESPAsyncWebServer 不会自动抑制 HEAD 的响应体，因此这里使用空正文的响应并手动设置 64 位 Content-Length。
void handleHead(AsyncWebServerRequest *request) {
  String path;
  if (!webdavNormalizePath(request->url(), path)) {
    sendPlainStatus(request, 400, "Bad Request");
    return;
  }

  uint64_t size = 0;
  bool isDir = false;
  if (!webdavStat(path, size, isDir) || isDir) {
    sendPlainStatus(request, 404, "Not Found");
    return;
  }

  time_t lastWrite = 0;
  File file = my_fs.open(path, FILE_READ);
  if (file) {
    lastWrite = file.getLastWrite();
    file.close();
  }

  AsyncWebServerResponse *response = request->beginResponse(200, contentTypeForPath(path), "");
  if (response == nullptr) {
    sendPlainStatus(request, 500, "Internal Server Error");
    return;
  }

  // exFAT 文件可能超过 4GB，这里直接以十进制字符串写入 Content-Length
  char sizeBuf[24];
  snprintf(sizeBuf, sizeof(sizeBuf), "%llu", (unsigned long long)size);
  response->addHeader("Content-Length", sizeBuf);
  response->addHeader("Accept-Ranges", "bytes");
  if (lastWrite != 0) {
    response->addHeader("Last-Modified", date2date(lastWrite));
  }
  request->send(response);
}

/* ============================================================================
 * PUT
 * ========================================================================== */

static void handlePut(AsyncWebServerRequest *request) {
  // 正文回调中已经返回了错误（路径非法、目标是目录、无法创建文件等）
  if (request->isSent() || request->getResponse() != nullptr) {
    return;
  }

  String path;
  if (!webdavNormalizePath(request->url(), path)) {
    sendPlainStatus(request, 400, "Bad Request: invalid path");
    return;
  }
  if (request->hasHeader("Content-Range")) {
    sendPlainStatus(request, 400, "Bad Request: Content-Range is not supported for PUT");
    return;
  }

  PutContext *ctx = static_cast<PutContext *>(request->_tempObject);
  if (ctx != nullptr) {
    request->_tempObject = nullptr;
    bool existed = ctx->existed;
    FRESULT putError = FR_OK;
    bool failed = putFinishContext(ctx, putError);
    if (failed) {
      webdavUnlinkFat(sd64::toFatPath(path));
      if (putError == FR_DENIED) {
        sendPlainStatus(request, 507, "Insufficient Storage");
      } else if (putError == FR_WRITE_PROTECTED) {
        sendPlainStatus(request, 403, "Forbidden: storage is write-protected");
      } else {
        sendPlainStatus(request, 500, "Internal Server Error: failed to store the request body");
      }
      return;
    }
    request->send(existed ? 204 : 201);
    return;
  }

  // 没有任何正文上下文：
  //  - Content-Length 为 0：空文件 PUT，直接创建/截断；
  //  - Content-Length 非 0：正文被 Web 服务器当成表单解析了（例如 application/x-www-form-urlencoded，
  //    或内容以 "name=value" 开头的 text/plain），此时无法取得原始字节，返回 400 避免写出损坏的文件。
  if (request->contentLength() != 0) {
    sendPlainStatus(request, 400, "Bad Request: PUT body was not delivered as raw content (use a non-form Content-Type)");
    return;
  }

  uint64_t size = 0;
  bool isDir = false;
  bool existed = webdavStat(path, size, isDir);
  if (existed && isDir) {
    sendMethodNotAllowed(request);
    return;
  }

  FIL fil{};
  FRESULT res = putOpenTruncated(path, fil);
  if (res == FR_OK) {
    res = f_close(&fil);
  }
  if (res != FR_OK) {
    putSendOpenError(request, res);
    return;
  }
  request->send(existed ? 204 : 201);
}

/* ============================================================================
 * DELETE
 * ========================================================================== */

static void handleDelete(AsyncWebServerRequest *request) {
  String path;
  if (!webdavNormalizePath(request->url(), path)) {
    sendPlainStatus(request, 400, "Bad Request: invalid path");
    return;
  }
  if (path == "/") {
    sendPlainStatus(request, 403, "Forbidden: cannot delete the root collection");
    return;
  }

  uint64_t size = 0;
  bool isDir = false;
  if (!webdavStat(path, size, isDir)) {
    sendPlainStatus(request, 404, "Not Found");
    return;
  }

  // 集合的 DELETE 按 RFC 4918 视为 Depth: infinity，递归删除全部内容
  FRESULT res = webdavRemoveTreeFat(sd64::toFatPath(path));
  if (webdavDriveError(res)) {
    sd64::init();
    res = webdavRemoveTreeFat(sd64::toFatPath(path));
  }
  if (res != FR_OK) {
    int code = webdavDeleteErrorStatus(res);
    if (code == 404) {
      sendPlainStatus(request, 404, "Not Found");
    } else if (code == 403) {
      sendPlainStatus(request, 403, "Forbidden: cannot delete the resource");
    } else if (code == 400) {
      sendPlainStatus(request, 400, "Bad Request: invalid path");
    } else {
      sendPlainStatus(request, 500, "Internal Server Error: delete failed");
    }
    return;
  }
  request->send(204);
}

/* ============================================================================
 * MKCOL
 * ========================================================================== */

static void handleMkcol(AsyncWebServerRequest *request) {
  String path;
  if (!webdavNormalizePath(request->url(), path)) {
    sendPlainStatus(request, 400, "Bad Request: invalid path");
    return;
  }

  // MKCOL 不接受请求体（RFC 4918 §9.3.1：带请求体应返回 415）
  if (request->contentLength() != 0 || request->hasHeader("Transfer-Encoding")) {
    sendPlainStatus(request, 415, "Unsupported Media Type: MKCOL request body is not supported");
    return;
  }

  uint64_t size = 0;
  bool isDir = false;
  if (webdavStat(path, size, isDir)) {
    sendMethodNotAllowed(request);
    return;
  }

  FRESULT res = f_mkdir(sd64::toFatPath(path).c_str());
  if (webdavDriveError(res)) {
    sd64::init();
    res = f_mkdir(sd64::toFatPath(path).c_str());
  }

  if (res == FR_OK) {
    request->send(201);
    return;
  }
  switch (res) {
    case FR_EXIST:
      sendMethodNotAllowed(request);
      break;
    case FR_NO_PATH:
      sendPlainStatus(request, 409, "Conflict: parent collection does not exist");
      break;
    case FR_INVALID_NAME:
      sendPlainStatus(request, 400, "Bad Request: invalid collection name");
      break;
    case FR_DENIED:
    case FR_WRITE_PROTECTED:
      sendPlainStatus(request, 403, "Forbidden: cannot create the collection");
      break;
    case FR_NOT_READY:
    case FR_NOT_ENABLED:
    case FR_INVALID_DRIVE:
      sendPlainStatus(request, 503, "Service Unavailable: storage is not ready");
      break;
    default:
      sendPlainStatus(request, 500, "Internal Server Error: MKCOL failed");
      break;
  }
}

/* ============================================================================
 * MOVE
 * ========================================================================== */

// 在 path 所在目录下生成一个不存在的临时名，用于 MOVE / COPY 中转
static String webdavMakeTempPath(const String &path, const char *prefix) {
  int slash = path.lastIndexOf('/');
  String parent = (slash <= 0) ? String("/") : path.substring(0, slash);
  for (int attempt = 0; attempt < 8; attempt++) {
    char suffix[16];
    snprintf(suffix, sizeof(suffix), "%08lx", (unsigned long)esp_random());
    String candidate = parent;
    if (!candidate.endsWith("/")) {
      candidate += "/";
    }
    candidate += prefix;
    candidate += suffix;
    uint64_t size = 0;
    bool isDir = false;
    if (!webdavStat(candidate, size, isDir)) {
      return candidate;
    }
  }
  return String();
}

static FRESULT webdavRenameFat(const String &oldPath, const String &newPath) {
  FRESULT res = f_rename(sd64::toFatPath(oldPath).c_str(), sd64::toFatPath(newPath).c_str());
  if (webdavDriveError(res)) {
    sd64::init();
    res = f_rename(sd64::toFatPath(oldPath).c_str(), sd64::toFatPath(newPath).c_str());
  }
  return res;
}

static void handleMove(AsyncWebServerRequest *request) {
  String source;
  if (!webdavNormalizePath(request->url(), source)) {
    sendPlainStatus(request, 400, "Bad Request: invalid source path");
    return;
  }
  if (source == "/") {
    sendPlainStatus(request, 403, "Forbidden: cannot move the root collection");
    return;
  }

  const AsyncWebHeader *destHeader = request->getHeader("Destination");
  if (destHeader == nullptr) {
    sendPlainStatus(request, 400, "Bad Request: missing Destination header");
    return;
  }
  String decodedDest;
  String destination;
  if (!webdavDecodeDestination(destHeader->value(), decodedDest) ||
      !webdavNormalizePath(decodedDest, destination)) {
    sendPlainStatus(request, 400, "Bad Request: invalid Destination header");
    return;
  }
  if (destination == "/") {
    sendPlainStatus(request, 403, "Forbidden: cannot overwrite the root collection");
    return;
  }

  bool overwrite = true;
  if (request->hasHeader("Overwrite")) {
    String overwriteValue = request->getHeader("Overwrite")->value();
    overwriteValue.trim();
    if (overwriteValue.equalsIgnoreCase("F")) {
      overwrite = false;
    } else if (overwriteValue.equalsIgnoreCase("T")) {
      overwrite = true;
    } else {
      sendPlainStatus(request, 400, "Bad Request: invalid Overwrite header");
      return;
    }
  }

  uint64_t sourceSize = 0;
  bool sourceIsDir = false;
  if (!webdavStat(source, sourceSize, sourceIsDir)) {
    sendPlainStatus(request, 404, "Not Found");
    return;
  }

  if (request->hasHeader("Depth")) {
    String depth = request->getHeader("Depth")->value();
    depth.trim();
    if (sourceIsDir && !depth.equalsIgnoreCase("infinity")) {
      sendPlainStatus(request, 400, "Bad Request: MOVE on a collection requires Depth: infinity");
      return;
    }
  }

  if (webdavPathEquals(source, destination)) {
    if (source == destination) {
      sendPlainStatus(request, 403, "Forbidden: source and destination are the same");
      return;
    }
    // 仅大小写不同：FatFs 在 exFAT 上支持就地改变文件名大小写
    FRESULT res = webdavRenameFat(source, destination);
    if (res == FR_OK) {
      request->send(204);
      return;
    }
    if (res == FR_DENIED || res == FR_WRITE_PROTECTED) {
      sendPlainStatus(request, 403, "Forbidden: cannot rename the resource");
    } else if (res == FR_INVALID_NAME) {
      sendPlainStatus(request, 400, "Bad Request: invalid destination name");
    } else {
      sendPlainStatus(request, 500, "Internal Server Error: MOVE failed");
    }
    return;
  }
  if (webdavIsChildPath(source, destination)) {
    sendPlainStatus(request, 403, "Forbidden: destination is inside the source collection");
    return;
  }
  if (webdavIsChildPath(destination, source)) {
    sendPlainStatus(request, 403, "Forbidden: destination is a parent of the source");
    return;
  }

  // Destination 的父目录必须存在且为目录
  auto destinationParentValid = [&destination]() -> bool {
    int slash = destination.lastIndexOf('/');
    String parent = (slash <= 0) ? String("/") : destination.substring(0, slash);
    uint64_t parentSize = 0;
    bool parentIsDir = false;
    return webdavStat(parent, parentSize, parentIsDir) && parentIsDir;
  };
  if (!destinationParentValid()) {
    sendPlainStatus(request, 409, "Conflict: destination parent collection does not exist");
    return;
  }

  uint64_t destSize = 0;
  bool destIsDir = false;
  bool destExists = webdavStat(destination, destSize, destIsDir);
  if (destExists && !overwrite) {
    sendPlainStatus(request, 412, "Precondition Failed: destination already exists");
    return;
  }

  // 先把源改成同目录下的临时名。
  // 这样即使 Destination 写成源的别名（例如 exFAT/FAT 的 8.3 短文件名，或大小写/父路径别名）,
  // 后续也不会把源当成“已存在的目标”误删；同时可以重新检查目标的父目录是否仍存在。
  String tempPath = webdavMakeTempPath(source, ".wdmv-");
  if (tempPath.length() == 0) {
    sendPlainStatus(request, 500, "Internal Server Error: cannot allocate a temporary name");
    return;
  }
  FRESULT res = webdavRenameFat(source, tempPath);
  if (res != FR_OK) {
    if (res == FR_DENIED || res == FR_WRITE_PROTECTED) {
      sendPlainStatus(request, 403, "Forbidden: cannot move the source");
    } else if (res == FR_EXIST) {
      sendPlainStatus(request, 500, "Internal Server Error: temporary name collision");
    } else {
      sendPlainStatus(request, 500, "Internal Server Error: MOVE failed");
    }
    return;
  }

  auto rollback = [&source, &tempPath]() {
    webdavRenameFat(tempPath, source);
  };

  // 源已经被移走，此处能识别“目标其实是源的别名/位于源目录内”的情况
  if (!destinationParentValid()) {
    rollback();
    sendPlainStatus(request, 409, "Conflict: destination parent collection does not exist");
    return;
  }
  destExists = webdavStat(destination, destSize, destIsDir);
  if (destExists && !overwrite) {
    rollback();
    sendPlainStatus(request, 412, "Precondition Failed: destination already exists");
    return;
  }

  if (destExists) {
    FRESULT delRes = webdavRemoveTreeFat(sd64::toFatPath(destination));
    if (webdavDriveError(delRes)) {
      sd64::init();
      delRes = webdavRemoveTreeFat(sd64::toFatPath(destination));
    }
    if (delRes != FR_OK) {
      rollback();
      sendPlainStatus(request, 500, "Internal Server Error: cannot remove the existing destination");
      return;
    }
  }

  res = webdavRenameFat(tempPath, destination);
  if (res != FR_OK) {
    // 尝试把源改回原名；目标目录可能已经被覆盖，因此失败时不强求
    rollback();
    if (res == FR_EXIST) {
      sendPlainStatus(request, 412, "Precondition Failed: destination already exists");
    } else if (res == FR_DENIED || res == FR_WRITE_PROTECTED) {
      sendPlainStatus(request, 403, "Forbidden: cannot move the resource");
    } else if (res == FR_INVALID_NAME) {
      sendPlainStatus(request, 400, "Bad Request: invalid destination name");
    } else {
      sendPlainStatus(request, 500, "Internal Server Error: MOVE failed");
    }
    return;
  }

  request->send(destExists ? 204 : 201);
}

/* ============================================================================
 * COPY
 *
 * 先把源内容完整复制到目标目录下的临时项（.wdcp-xxxxxxxx），成功后再删除原有目标
 * 并把临时项改名为目标。复制中途失败只会丢弃临时项，不会破坏已存在的目标。
 * ========================================================================== */

static constexpr size_t kCopyBufferSize = 32 * 1024;

// 记录目录树中一个待复制项（relPath 为相对源根目录的路径，使用 '/' 分隔）
struct CopyEntry {
  String relPath;
  bool isDir = false;
  WORD fdate = 0;
  WORD ftime = 0;
};

// f_utime 只读取 FILINFO 的 fdate / ftime，失败不影响复制结果
static void webdavSetModifiedFat(const String &fatPath, WORD fdate, WORD ftime) {
  FILINFO info{};
  info.fdate = fdate;
  info.ftime = ftime;
  (void)f_utime(fatPath.c_str(), &info);
}

// 复制单个文件：dstFat 必须是计划新建的临时文件（不存在）
static FRESULT webdavCopyFileFat(const String &srcFat, const String &dstFat, uint8_t *buffer, size_t bufferSize, WORD fdate, WORD ftime) {
  FIL src{};
  FIL dst{};

  FRESULT res = f_open(&src, srcFat.c_str(), FA_READ | FA_OPEN_EXISTING);
  if (res != FR_OK) {
    return res;
  }

  res = f_open(&dst, dstFat.c_str(), FA_WRITE | FA_CREATE_NEW);
  if (res == FR_OK) {
    for (;;) {
      UINT bytesRead = 0;
      res = f_read(&src, buffer, (UINT)bufferSize, &bytesRead);
      if (res != FR_OK || bytesRead == 0) {
        break;
      }
      UINT offset = 0;
      while (offset < bytesRead) {
        UINT bytesWritten = 0;
        res = f_write(&dst, buffer + offset, bytesRead - offset, &bytesWritten);
        if (res != FR_OK) {
          break;
        }
        if (bytesWritten == 0) {
          // FatFs 在磁盘写满时可能返回 FR_OK 但一个字节也没写
          res = FR_DENIED;
          break;
        }
        offset += bytesWritten;
      }
      if (res != FR_OK) {
        break;
      }
    }

    FRESULT closeRes = f_close(&dst);
    if (res == FR_OK) {
      res = closeRes;
    }
    if (res == FR_OK) {
      webdavSetModifiedFat(dstFat, fdate, ftime);
    }
  }

  f_close(&src);
  return res;
}

// 在创建任何目标项之前，先把源目录树完整列出来（相对路径列表）。
// 这样即使 Destination 通过别名指向了源目录内部，也不会把新建的临时副本当成源内容递归复制。
static FRESULT webdavCollectTreeFat(const String &srcRootFat, std::vector<CopyEntry> &entries) {
  std::vector<String> pending;
  pending.push_back(String(""));

  while (!pending.empty()) {
    String relDir = pending.back();
    pending.pop_back();

    String dirFat = srcRootFat;
    if (relDir.length() > 0) {
      dirFat += "/";
      dirFat += relDir;
    }

    FF_DIR dir;
    FRESULT res = f_opendir(&dir, dirFat.c_str());
    if (res != FR_OK) {
      return res;
    }

    String prefix = relDir;
    if (prefix.length() > 0) {
      prefix += "/";
    }

    for (;;) {
      FILINFO child;
      res = f_readdir(&dir, &child);
      if (res != FR_OK || child.fname[0] == '\0') {
        break;
      }
      if (strcmp(child.fname, ".") == 0 || strcmp(child.fname, "..") == 0) {
        continue;
      }

      CopyEntry entry;
      entry.relPath = prefix + child.fname;
      entry.isDir = (child.fattrib & AM_DIR) != 0;
      entry.fdate = child.fdate;
      entry.ftime = child.ftime;
      entries.push_back(entry);
      if (entry.isDir) {
        pending.push_back(entry.relPath);
      }
    }
    f_closedir(&dir);
    if (res != FR_OK) {
      return res;
    }
  }
  return FR_OK;
}

// 按已收集的列表创建 dstRootFat 并复制全部成员；目录项在列表中的顺序保证父目录先于子项
static FRESULT webdavCopyCollectedTree(const String &srcRootFat, const String &dstRootFat, const std::vector<CopyEntry> &entries, uint8_t *buffer, size_t bufferSize) {
  FRESULT res = f_mkdir(dstRootFat.c_str());
  if (res != FR_OK) {
    return res;
  }

  for (const CopyEntry &entry : entries) {
    String dstPath = dstRootFat + "/" + entry.relPath;
    if (entry.isDir) {
      res = f_mkdir(dstPath.c_str());
    } else {
      String srcPath = srcRootFat + "/" + entry.relPath;
      res = webdavCopyFileFat(srcPath, dstPath, buffer, bufferSize, entry.fdate, entry.ftime);
    }
    if (res != FR_OK) {
      return res;
    }
  }

  // 逆序恢复子目录的修改时间（子目录先于父目录），失败忽略
  for (auto it = entries.rbegin(); it != entries.rend(); ++it) {
    if (it->isDir) {
      webdavSetModifiedFat(dstRootFat + "/" + it->relPath, it->fdate, it->ftime);
    }
  }
  return FR_OK;
}

// 清理 COPY 失败后残留的临时项（不存在时忽略结果）
static void webdavDiscardTemp(const String &tempPath) {
  FRESULT res = webdavRemoveTreeFat(sd64::toFatPath(tempPath));
  if (webdavDriveError(res)) {
    sd64::init();
    webdavRemoveTreeFat(sd64::toFatPath(tempPath));
  }
}

static void webdavSendCopyError(AsyncWebServerRequest *request, FRESULT res) {
  switch (res) {
    case FR_DENIED:
      sendPlainStatus(request, 507, "Insufficient Storage");
      break;
    case FR_WRITE_PROTECTED:
      sendPlainStatus(request, 403, "Forbidden: storage is write-protected");
      break;
    case FR_NO_FILE:
    case FR_NO_PATH:
      sendPlainStatus(request, 404, "Not Found: source disappeared during COPY");
      break;
    case FR_TOO_MANY_OPEN_FILES:
      sendPlainStatus(request, 503, "Service Unavailable: too many open files");
      break;
    case FR_NOT_READY:
    case FR_NOT_ENABLED:
    case FR_INVALID_DRIVE:
      sendPlainStatus(request, 503, "Service Unavailable: storage is not ready");
      break;
    case FR_NOT_ENOUGH_CORE:
      sendPlainStatus(request, 500, "Internal Server Error: out of memory");
      break;
    default:
      sendPlainStatus(request, 500, "Internal Server Error: COPY failed");
      break;
  }
}

static void handleCopy(AsyncWebServerRequest *request) {
  String source;
  if (!webdavNormalizePath(request->url(), source)) {
    sendPlainStatus(request, 400, "Bad Request: invalid source path");
    return;
  }
  if (source == "/") {
    sendPlainStatus(request, 403, "Forbidden: cannot copy the root collection");
    return;
  }

  const AsyncWebHeader *destHeader = request->getHeader("Destination");
  if (destHeader == nullptr) {
    sendPlainStatus(request, 400, "Bad Request: missing Destination header");
    return;
  }
  String decodedDest;
  String destination;
  if (!webdavDecodeDestination(destHeader->value(), decodedDest) ||
      !webdavNormalizePath(decodedDest, destination)) {
    sendPlainStatus(request, 400, "Bad Request: invalid Destination header");
    return;
  }
  if (destination == "/") {
    sendPlainStatus(request, 403, "Forbidden: cannot overwrite the root collection");
    return;
  }

  bool overwrite = true;
  if (request->hasHeader("Overwrite")) {
    String overwriteValue = request->getHeader("Overwrite")->value();
    overwriteValue.trim();
    if (overwriteValue.equalsIgnoreCase("F")) {
      overwrite = false;
    } else if (overwriteValue.equalsIgnoreCase("T")) {
      overwrite = true;
    } else {
      sendPlainStatus(request, 400, "Bad Request: invalid Overwrite header");
      return;
    }
  }

  uint64_t sourceSize = 0;
  bool sourceIsDir = false;
  if (!webdavStat(source, sourceSize, sourceIsDir)) {
    sendPlainStatus(request, 404, "Not Found");
    return;
  }

  // 集合：Depth 0 只创建目标集合本身；缺省或 infinity 复制全部成员；1 不支持。
  // 非集合资源按 RFC 4918 忽略 Depth 头。
  bool deep = true;
  if (request->hasHeader("Depth") && sourceIsDir) {
    String depth = request->getHeader("Depth")->value();
    depth.trim();
    if (depth.equalsIgnoreCase("0")) {
      deep = false;
    } else if (depth.equalsIgnoreCase("infinity")) {
      deep = true;
    } else {
      sendPlainStatus(request, 400, "Bad Request: COPY on a collection supports Depth: 0 or infinity");
      return;
    }
  }

  if (webdavPathEquals(source, destination)) {
    sendPlainStatus(request, 403, "Forbidden: source and destination are the same");
    return;
  }
  if (webdavIsChildPath(source, destination)) {
    sendPlainStatus(request, 403, "Forbidden: destination is inside the source collection");
    return;
  }
  if (webdavIsChildPath(destination, source)) {
    sendPlainStatus(request, 403, "Forbidden: destination is a parent of the source");
    return;
  }

  // Destination 的父目录必须存在且为目录
  int slash = destination.lastIndexOf('/');
  String destParent = (slash <= 0) ? String("/") : destination.substring(0, slash);
  {
    uint64_t parentSize = 0;
    bool parentIsDir = false;
    if (!webdavStat(destParent, parentSize, parentIsDir) || !parentIsDir) {
      sendPlainStatus(request, 409, "Conflict: destination parent collection does not exist");
      return;
    }
  }

  uint64_t destSize = 0;
  bool destIsDir = false;
  bool destExists = webdavStat(destination, destSize, destIsDir);
  if (destExists && !overwrite) {
    sendPlainStatus(request, 412, "Precondition Failed: destination already exists");
    return;
  }

  String tempPath = webdavMakeTempPath(destination, ".wdcp-");
  if (tempPath.length() == 0) {
    sendPlainStatus(request, 500, "Internal Server Error: cannot allocate a temporary name");
    return;
  }

  bool needBuffer = !sourceIsDir || deep;
  uint8_t *copyBuffer = nullptr;
  if (needBuffer) {
    copyBuffer = static_cast<uint8_t *>(heap_caps_aligned_alloc(64, kCopyBufferSize, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA | MALLOC_CAP_8BIT));
    if (copyBuffer == nullptr) {
      copyBuffer = static_cast<uint8_t *>(heap_caps_aligned_alloc(64, kCopyBufferSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    }
    if (copyBuffer == nullptr) {
      sendPlainStatus(request, 500, "Internal Server Error: out of memory");
      return;
    }
  }

  String srcFat = sd64::toFatPath(source);
  String tempFat = sd64::toFatPath(tempPath);

  std::vector<CopyEntry> entries;
  FILINFO rootInfo{};
  FRESULT res = FR_OK;
  if (sourceIsDir) {
    res = f_stat(srcFat.c_str(), &rootInfo);
    if (res == FR_OK && deep) {
      res = webdavCollectTreeFat(srcFat, entries);
    }
    if (res == FR_OK) {
      if (deep) {
        res = webdavCopyCollectedTree(srcFat, tempFat, entries, copyBuffer, kCopyBufferSize);
        if (res == FR_OK) {
          webdavSetModifiedFat(tempFat, rootInfo.fdate, rootInfo.ftime);
        }
      } else {
        res = f_mkdir(tempFat.c_str());
        if (res == FR_OK) {
          webdavSetModifiedFat(tempFat, rootInfo.fdate, rootInfo.ftime);
        }
      }
    }
  } else {
    FILINFO srcInfo{};
    res = f_stat(srcFat.c_str(), &srcInfo);
    if (res == FR_OK) {
      res = webdavCopyFileFat(srcFat, tempFat, copyBuffer, kCopyBufferSize, srcInfo.fdate, srcInfo.ftime);
    }
  }
  if (copyBuffer != nullptr) {
    heap_caps_free(copyBuffer);
  }

  if (res != FR_OK) {
    if (webdavDriveError(res)) {
      sd64::init();
    }
    webdavDiscardTemp(tempPath);
    webdavSendCopyError(request, res);
    return;
  }

  // 复制期间目标可能被其他请求创建/删除，提交前重新确认一次
  uint64_t curDestSize = 0;
  bool curDestIsDir = false;
  destExists = webdavStat(destination, curDestSize, curDestIsDir);
  if (destExists && !overwrite) {
    webdavDiscardTemp(tempPath);
    sendPlainStatus(request, 412, "Precondition Failed: destination already exists");
    return;
  }

  if (destExists) {
    FRESULT delRes = webdavRemoveTreeFat(sd64::toFatPath(destination));
    if (webdavDriveError(delRes)) {
      sd64::init();
      delRes = webdavRemoveTreeFat(sd64::toFatPath(destination));
    }
    if (delRes != FR_OK) {
      webdavDiscardTemp(tempPath);
      sendPlainStatus(request, 500, "Internal Server Error: cannot remove the existing destination");
      return;
    }

    // 若 Destination 是源的别名（例如 8.3 短文件名），上面的删除同时也删掉了源。
    // 此时把已完成的副本改回源路径，保持源存在并返回 403。
    uint64_t checkSize = 0;
    bool checkIsDir = false;
    if (!webdavStat(source, checkSize, checkIsDir)) {
      webdavRenameFat(tempPath, source);
      sendPlainStatus(request, 403, "Forbidden: source and destination refer to the same resource");
      return;
    }
  }

  FRESULT renameRes = webdavRenameFat(tempPath, destination);
  if (renameRes != FR_OK) {
    webdavDiscardTemp(tempPath);
    if (renameRes == FR_EXIST) {
      sendPlainStatus(request, 412, "Precondition Failed: destination already exists");
    } else if (renameRes == FR_DENIED || renameRes == FR_WRITE_PROTECTED) {
      sendPlainStatus(request, 403, "Forbidden: cannot write the destination");
    } else if (renameRes == FR_INVALID_NAME) {
      sendPlainStatus(request, 400, "Bad Request: invalid destination name");
    } else {
      sendPlainStatus(request, 500, "Internal Server Error: cannot finalize COPY");
    }
    return;
  }

  request->send(destExists ? 204 : 201);
}

/* ============================================================================
 * OPTIONS / 分发 / 服务控制
 * ========================================================================== */

// 处理 OPTIONS
void handleOptions(AsyncWebServerRequest *request) {
  AsyncWebServerResponse *response = request->beginResponse(200);
  response->addHeader("Allow", kWebDavAllow);
  response->addHeader("DAV", "1");
  response->addHeader("MS-Author-Via", "DAV");
  request->send(response);
}

// 主分发器
void handleWebDAV(AsyncWebServerRequest *request) {
  switch (request->method()) {
    case HTTP_OPTIONS:
      handleOptions(request);
      break;
    case HTTP_PROPFIND:
      handlePropfind(request);
      break;
    case HTTP_GET:
      handleGet(request);
      break;
    case HTTP_HEAD:
      handleHead(request);
      break;
    case HTTP_PUT:
      handlePut(request);
      break;
    case HTTP_DELETE:
      handleDelete(request);
      break;
    case HTTP_MKCOL:
      handleMkcol(request);
      break;
    case HTTP_COPY:
      handleCopy(request);
      break;
    case HTTP_MOVE:
      handleMove(request);
      break;
    default:
      sendMethodNotAllowed(request);
      break;
  }
}


void startWebDavService() {
  if (esp32_server_WebDAV != nullptr) {
    esp32_server_WebDAV->reset();
    esp32_server_WebDAV->end();
    delete esp32_server_WebDAV;
    esp32_server_WebDAV = nullptr;
  }
  esp32_server_WebDAV = new AsyncWebServer(webDavPort);
  esp32_server_WebDAV->onNotFound(handleWebDAV);
  esp32_server_WebDAV->onRequestBody(handleWebDavBody);  // PUT 请求体逐块回调
  esp32_server_WebDAV->begin();
  webDavState = 1;
}

void stopWebDavService() {
  if (esp32_server_WebDAV != nullptr) {
    esp32_server_WebDAV->reset();
    esp32_server_WebDAV->end();
    delete esp32_server_WebDAV;
    esp32_server_WebDAV = nullptr;
    webDavState = 0;
  }
}

void handleWebDavService() {
  if (webDavMode == 1) {
    startWebDavService();
  } else if (webDavMode == 0) {
    if (webDavState == 1) {
      stopWebDavService();
    }
  }
}
