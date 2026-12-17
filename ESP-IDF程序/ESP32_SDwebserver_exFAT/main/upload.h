#ifndef __UPLOAD_H
#define __UPLOAD_H

#include "common.h"

void listUploadFile(AsyncWebServerRequest *request);
void uploadFileRespond(AsyncWebServerRequest *request);
void handleFileUpload(AsyncWebServerRequest *request, String filename, size_t index, uint8_t *data, size_t len, bool final);
void uploadRawRespond(AsyncWebServerRequest *request);
void handleRawBody(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total);
void handleUploadStatus(AsyncWebServerRequest *request);
void deleteUploadFile(AsyncWebServerRequest *request);
void downloadUploadFile(AsyncWebServerRequest *request);

#endif
