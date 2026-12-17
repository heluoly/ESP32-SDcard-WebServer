#include "upload.h"
#include "rangeFileResponse.h"
#include "sdFile64.h"

void listUploadFile(AsyncWebServerRequest *request) {
  String page = request->getParam("page")->value();  // 获取页数
  const char *dirname = "/upload";
  uint8_t i = 1;
  const char pageBreak = 20;  // 设定分页区间，每20个文件一页
  char page0 = String2Char((char *)page.c_str());
  char page1 = (page0 - 1) * pageBreak;
  char page2 = page0 * pageBreak + 1;
  int pageTotal = 1;
  bool first = true;
  String filePath = "";
  String fileName = "";
  String message = "";

  File root = my_fs.open(dirname);
  if (!root) {
    request->send(404, "text/plain", "Not found");
    return;
  }
  if (!root.isDirectory()) {
    request->send(404, "text/plain", "Not found");
    return;
  }

  message += "{\"files\": [ ";
  File file = root.openNextFile();
  while (file) {
    if (file.isDirectory()) {
      // 文件夹不处理
    } else if (i > page1 && i < page2) {
      filePath = String(file.path());
      fileName = String(file.name());
      char sizeBuf[24];
      snprintf(sizeBuf, sizeof(sizeBuf), "%llu", (unsigned long long)sd64::fileSize(filePath));

      if (!first) {
        message += ",";
      }
      first = false;

      message += "{ \"name\": \"";
      message += fileName;
      message += "\", \"size\": \"";
      message += sizeBuf;
      message += "\", \"path\": \"";
      message += filePath;
      message += "\" }";
      i++;
    } else {
      i++;
      // 非分页范围忽略，最后统计总文件数量
    }
    file = root.openNextFile();
  }
  // message.remove(message.length() - 1);  // 删除最后的","

  pageTotal = (i + pageBreak - 2) / pageBreak;
  message += " ], \"currentPage\": ";
  message += page;
  message += " , \"totalPages\": ";
  message += pageTotal;
  message += "}";
  request->send(200, "application/json", message);
}


static constexpr size_t kUploadBufferSize = 32 * 1024;
static constexpr uint8_t kUploadBufferCount = 2;
static constexpr uint8_t kUploadNoBuffer = 0xFF;
static constexpr uint8_t kUploadFinishMarker = 0xFE;
static constexpr UBaseType_t kUploadWriterPriority = tskIDLE_PRIORITY + 4;
static constexpr BaseType_t kUploadWriterCore = 1;
static constexpr size_t kUploadWriterStack = 4096;

struct UploadContext {
  FIL fil;
  bool open;
  volatile bool failed;
  volatile bool finishQueued;
  volatile bool done;
  uint8_t *buf[kUploadBufferCount];
  size_t pendingLen[kUploadBufferCount];
  uint8_t writeIndex;
  size_t writeLen;
  QueueHandle_t freeQueue;
  QueueHandle_t readyQueue;
  TaskHandle_t writerTask;
};

static void uploadDestroyContext(UploadContext *ctx) {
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
  for (uint8_t i = 0; i < kUploadBufferCount; i++) {
    if (ctx->buf[i] != nullptr) {
      heap_caps_free(ctx->buf[i]);
      ctx->buf[i] = nullptr;
    }
  }
  free(ctx);
}

static void uploadWriterTask(void *arg) {
  UploadContext *ctx = static_cast<UploadContext *>(arg);
  for (;;) {
    uint8_t index = 0;
    if (xQueueReceive(ctx->readyQueue, &index, portMAX_DELAY) != pdTRUE) {
      continue;
    }

    if (index == kUploadFinishMarker) {
      if (ctx->open) {
        FRESULT res = f_close(&ctx->fil);
        ctx->open = false;
        if (res != FR_OK) {
          ctx->failed = true;
        }
      }
      ctx->done = true;
      vTaskDelete(NULL);
      return;
    }

    if (index < kUploadBufferCount) {
      if (!ctx->failed) {
        size_t offset = 0;
        size_t length = ctx->pendingLen[index];
        while (offset < length) {
          UINT bytesWritten = 0;
          FRESULT res = f_write(&ctx->fil, ctx->buf[index] + offset, (UINT)(length - offset), &bytesWritten);
          if (res != FR_OK || bytesWritten == 0) {
            ctx->failed = true;
            break;
          }
          offset += bytesWritten;
        }
      }
      xQueueSend(ctx->freeQueue, &index, portMAX_DELAY);
    }
  }
}

static bool uploadStartWriter(UploadContext *ctx) {
  ctx->freeQueue = xQueueCreate(kUploadBufferCount, sizeof(uint8_t));
  ctx->readyQueue = xQueueCreate(kUploadBufferCount + 1, sizeof(uint8_t));
  bool ok = (ctx->freeQueue != nullptr) && (ctx->readyQueue != nullptr);

  for (uint8_t i = 0; ok && i < kUploadBufferCount; i++) {
    if (xQueueSend(ctx->freeQueue, &i, 0) != pdTRUE) {
      ok = false;
    }
  }

  if (ok) {
    ok = xTaskCreatePinnedToCore(
           uploadWriterTask, "upload_writer", kUploadWriterStack, ctx, kUploadWriterPriority, &ctx->writerTask, kUploadWriterCore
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

static void releaseUploadContext(UploadContext *ctx);

static bool parseOffset(const String &s, uint64_t &out) {
  if (s.length() == 0 || s[0] < '0' || s[0] > '9') {
    return false;
  }
  errno = 0;
  char *end = nullptr;
  unsigned long long v = strtoull(s.c_str(), &end, 10);
  if (errno == ERANGE || end == s.c_str() || *end != '\0') {
    return false;
  }
  out = (uint64_t)v;
  return true;
}

static bool uploadAcquireBuffer(UploadContext *ctx) {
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

static bool uploadWrite(UploadContext *ctx, const uint8_t *data, size_t len) {
  while (len > 0) {
    if (ctx->failed || ctx->finishQueued) {
      return false;
    }
    if (ctx->writeIndex == kUploadNoBuffer) {
      if (!uploadAcquireBuffer(ctx)) {
        return false;
      }
    }

    size_t space = kUploadBufferSize - ctx->writeLen;
    size_t n = (len < space) ? len : space;
    memcpy(ctx->buf[ctx->writeIndex] + ctx->writeLen, data, n);
    ctx->writeLen += n;
    data += n;
    len -= n;

    if (ctx->writeLen == kUploadBufferSize) {
      uint8_t index = ctx->writeIndex;
      ctx->pendingLen[index] = kUploadBufferSize;
      ctx->writeIndex = kUploadNoBuffer;
      ctx->writeLen = 0;
      if (xQueueSend(ctx->readyQueue, &index, 0) != pdTRUE) {
        ctx->failed = true;
        return false;
      }
    }
  }
  return !ctx->failed;
}

static bool uploadEnqueueFinish(UploadContext *ctx) {
  if (ctx == nullptr) {
    return false;
  }
  if (ctx->finishQueued) {
    return true;
  }

  if (ctx->writeIndex != kUploadNoBuffer) {
    uint8_t index = ctx->writeIndex;
    size_t len = ctx->writeLen;
    ctx->writeIndex = kUploadNoBuffer;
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

  uint8_t marker = kUploadFinishMarker;
  if (xQueueSend(ctx->readyQueue, &marker, 0) != pdTRUE) {
    return false;
  }
  ctx->finishQueued = true;
  return true;
}

static void uploadFinalizeAndWait(UploadContext *ctx) {
  while (!ctx->finishQueued) {
    if (!uploadEnqueueFinish(ctx)) {
      vTaskDelay(1);
    }
  }
  while (!ctx->done) {
    vTaskDelay(1);
  }
}

static bool uploadFinishContext(UploadContext *ctx) {
  uploadFinalizeAndWait(ctx);
  bool failed = ctx->failed;
  uploadDestroyContext(ctx);
  return failed;
}

static void releaseUploadContext(UploadContext *ctx) {
  if (ctx == nullptr) {
    return;
  }
  uploadFinishContext(ctx);
}

static UploadContext *uploadCreateContext(AsyncWebServerRequest *request, const String &filename) {
  String path = "/upload/" + filename;

  uint64_t offset = 0;
  if (request->hasHeader("X-Upload-Offset")) {
    const AsyncWebHeader *h = request->getHeader("X-Upload-Offset");
    if (h && h->value().length() > 0) {
      if (!parseOffset(h->value(), offset)) {
        request->send(400, "text/plain", "invalid X-Upload-Offset");
        return nullptr;
      }
    }
  }

  uint64_t prevSize = 0;
  bool isDir = false;
  bool existed = sd64::stat(path, prevSize, isDir);
  if (isDir) {
    request->send(400, "text/plain", "target is a directory");
    return nullptr;
  }

  UploadContext *ctx = static_cast<UploadContext *>(calloc(1, sizeof(UploadContext)));
  if (ctx == nullptr) {
    request->send(500, "text/plain", "out of memory");
    return nullptr;
  }
  ctx->writeIndex = kUploadNoBuffer;

  for (uint8_t i = 0; i < kUploadBufferCount; i++) {
    ctx->buf[i] = static_cast<uint8_t *>(heap_caps_aligned_alloc(64, kUploadBufferSize, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA | MALLOC_CAP_8BIT));
    if (ctx->buf[i] == nullptr) {
      ctx->buf[i] = static_cast<uint8_t *>(heap_caps_aligned_alloc(64, kUploadBufferSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    }
    if (ctx->buf[i] == nullptr) {
      uploadDestroyContext(ctx);
      request->send(500, "text/plain", "out of memory");
      return nullptr;
    }
  }

  FRESULT res;
  String fatPath = sd64::toFatPath(path);

  if (offset > 0) {
    if (!existed) {
      uploadDestroyContext(ctx);
      request->send(404, "text/plain", "resume target missing");
      return nullptr;
    }
    if (prevSize != offset) {
      uploadDestroyContext(ctx);
      request->send(409, "text/plain", "offset mismatch, re-query upload status");
      return nullptr;
    }
    res = f_open(&ctx->fil, fatPath.c_str(), FA_READ | FA_WRITE | FA_OPEN_EXISTING);
    if (res == FR_INVALID_DRIVE || res == FR_NOT_ENABLED) {
      sd64::init();
      fatPath = sd64::toFatPath(path);
      res = f_open(&ctx->fil, fatPath.c_str(), FA_READ | FA_WRITE | FA_OPEN_EXISTING);
    }
    if (res == FR_OK) {
      res = f_lseek(&ctx->fil, (FSIZE_t)offset);
      if (res != FR_OK) {
        f_close(&ctx->fil);
      }
    }
  } else {
    res = f_open(&ctx->fil, fatPath.c_str(), FA_READ | FA_WRITE | FA_CREATE_ALWAYS);
    if (res == FR_INVALID_DRIVE || res == FR_NOT_ENABLED) {
      sd64::init();
      fatPath = sd64::toFatPath(path);
      res = f_open(&ctx->fil, fatPath.c_str(), FA_READ | FA_WRITE | FA_CREATE_ALWAYS);
    }
  }

  if (res != FR_OK) {
    uploadDestroyContext(ctx);
    request->send(400, "text/plain", "File not available for writing");
    return nullptr;
  }
  ctx->open = true;

  if (!uploadStartWriter(ctx)) {
    f_close(&ctx->fil);
    ctx->open = false;
    uploadDestroyContext(ctx);
    request->send(500, "text/plain", "upload writer task failed");
    return nullptr;
  }
  return ctx;
}

static void uploadAttachRequest(AsyncWebServerRequest *request, UploadContext *ctx) {
  request->_tempObject = ctx;
  request->onDisconnect([request]() {
    UploadContext *c = static_cast<UploadContext *>(request->_tempObject);
    if (c != nullptr) {
      request->_tempObject = nullptr;
      releaseUploadContext(c);
    }
  });
}

void uploadFileRespond(AsyncWebServerRequest *request) {
  if (request->isSent() || request->getResponse() != nullptr) {
    return;
  }
  UploadContext *ctx = static_cast<UploadContext *>(request->_tempObject);
  if (ctx == nullptr) {
    request->send(200);
    return;
  }
  request->_tempObject = nullptr;
  bool failed = uploadFinishContext(ctx);
  if (failed) {
    request->send(500, "text/plain", "Upload write failed");
  } else {
    request->send(200);
  }
}

void handleFileUpload(AsyncWebServerRequest *request, String filename, size_t index, uint8_t *data, size_t len, bool final) {
  if (!index) {
    UploadContext *previous = static_cast<UploadContext *>(request->_tempObject);
    if (previous != nullptr) {
      request->_tempObject = nullptr;
      releaseUploadContext(previous);
    }

    UploadContext *ctx = uploadCreateContext(request, filename);
    if (ctx == nullptr) {
      return;
    }
    uploadAttachRequest(request, ctx);
  }

  UploadContext *ctx = static_cast<UploadContext *>(request->_tempObject);
  if (ctx == nullptr) {
    return;
  }

  if (!ctx->failed && len) {
    uploadWrite(ctx, data, len);
  }

  if (final) {
    while (!uploadEnqueueFinish(ctx)) {
      vTaskDelay(1);
    }
  }
}


void handleRawBody(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) {
  (void)total;
  if (index == 0) {
    UploadContext *previous = static_cast<UploadContext *>(request->_tempObject);
    if (previous != nullptr) {
      request->_tempObject = nullptr;
      releaseUploadContext(previous);
    }

    if (!request->hasParam("filename")) {
      request->send(400, "text/plain", "missing filename query parameter");
      return;
    }
    String filename = request->getParam("filename")->value();
    if (filename.length() == 0) {
      request->send(400, "text/plain", "empty filename");
      return;
    }

    UploadContext *ctx = uploadCreateContext(request, filename);
    if (ctx == nullptr) {
      return;
    }
    uploadAttachRequest(request, ctx);
  }

  UploadContext *ctx = static_cast<UploadContext *>(request->_tempObject);
  if (ctx == nullptr || ctx->failed) {
    return;
  }
  if (len) {
    uploadWrite(ctx, data, len);
  }
}

void uploadRawRespond(AsyncWebServerRequest *request) {
  if (request->isSent() || request->getResponse() != nullptr) {
    return;
  }
  UploadContext *ctx = static_cast<UploadContext *>(request->_tempObject);
  if (ctx == nullptr) {
    request->send(400, "text/plain", "raw upload not started (use application/octet-stream)");
    return;
  }
  request->_tempObject = nullptr;
  bool failed = uploadFinishContext(ctx);
  if (failed) {
    request->send(500, "text/plain", "Upload write failed");
  } else {
    request->send(200);
  }
}

void handleUploadStatus(AsyncWebServerRequest *request) {
  if (!request->hasParam("filename")) {
    request->send(400, "application/json", "{\"exists\":false,\"size\":0}");
    return;
  }
  String filename = request->getParam("filename")->value();
  String path = "/upload/" + filename;

  uint64_t sz = 0;
  bool isDir = false;
  if (sd64::stat(path, sz, isDir) && !isDir) {
    char json[64];
    snprintf(json, sizeof(json), "{\"exists\":true,\"size\":%llu}", (unsigned long long)sz);
    request->send(200, "application/json", json);
  } else {
    request->send(200, "application/json", "{\"exists\":false,\"size\":0}");
  }
}

void deleteUploadFile(AsyncWebServerRequest *request) {
  String deletePath = request->getParam("deletePath")->value();
  char flag = 0;
  flag = deleteFile(my_fs, (char *)deletePath.c_str());
  if (flag) {
    request->send(200, "text/html", "删除成功");
  } else {
    request->send(200, "text/html", "删除失败");
    // Serial.println("Delete failed");
  }
}

void downloadUploadFile(AsyncWebServerRequest *request) {
  if (!request->hasParam("downloadPath")) {
    request->send(400, "text/plain", "missing downloadPath");
    return;
  }
  String downloadPath = request->getParam("downloadPath")->value();
  String attname = "";
  if (request->hasParam("attname")) {
    attname = request->getParam("attname")->value();
  }
  if (attname.length() == 0) {
    int slash = downloadPath.lastIndexOf('/');
    attname = (slash >= 0) ? downloadPath.substring(slash + 1) : downloadPath;
  }

  rangeFileServeDownload(request, downloadPath, attname);
}
