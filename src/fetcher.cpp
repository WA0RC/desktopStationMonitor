#include "fetcher.h"

#include <Arduino.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <WiFiClient.h>
#include <esp_heap_caps.h>
#include <psa/crypto_values.h>

#include "feed.h"

namespace fetcher {

namespace {

constexpr size_t kMaxBody = 16 * 1024;

// Last allocation that failed anywhere, for the log: "out of memory" alone
// doesn't tell fragmentation from exhaustion.
volatile size_t failSize = 0, failFree = 0, failLargest = 0;
void onAllocFailed(size_t size, uint32_t, const char*) {
  failSize = size;
  failFree = heap_caps_get_free_size(MALLOC_CAP_8BIT);
  failLargest = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
}

const uint8_t* gCa = nullptr;
size_t gCaSize = 0;
const char* gUa = "wa0rc-monitor";
TaskHandle_t task = nullptr;
SemaphoreHandle_t mtx = nullptr;

// Guarded by mtx.
bool gBusy = false;
bool gDone = false;
bool gTimeOnly = false;
std::string gUrl;
Result gResult;

Result doRequest(const std::string& url, bool timeOnly) {
  Result r;
  HTTPClient http;
  NetworkClientSecure tls;
  WiFiClient plain;
  const char* keys[] = {"Date"};
  http.collectHeaders(keys, 1);
  http.setConnectTimeout(8000);
  http.setTimeout(10000);
  http.setUserAgent(gUa);
  http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
  bool begun;
  if (timeOnly) {
    begun = http.begin(plain, url.c_str());
  } else {
    tls.setCACertBundle(gCa, gCaSize);  // checked from flash, not parsed into RAM
    tls.setHandshakeTimeout(12);
    begun = http.begin(tls, url.c_str());
  }
  if (!begun) {
    r.error = "bad URL";
    return r;
  }
  http.addHeader("Accept", "application/json");
  r.status = timeOnly ? http.sendRequest("HEAD") : http.GET();
  const String date = http.header("Date");
  if (date.length()) r.dateEpoch = sdm::parseHttpDate(date.c_str());
  if (timeOnly) {
    r.ok = r.dateEpoch > 0;
    if (!r.ok) r.error = "no Date header";
  } else if (r.status == HTTP_CODE_OK) {
    const int len = http.getSize();
    if (len > static_cast<int>(kMaxBody)) {
      r.error = "response too large";
    } else {
      String body = http.getString();
      if (body.length() > kMaxBody) {
        r.error = "response too large";
      } else {
        r.body.assign(body.c_str(), body.length());
        r.ok = true;
      }
    }
  } else if (r.status > 0) {
    r.error = "HTTP " + std::to_string(r.status);
    if (r.status >= 300 && r.status < 400) r.error += " (sign-in page or redirect?)";
  } else {
    char tlsErr[96] = {};
    const int tlsCode = timeOnly ? 0 : tls.lastError(tlsErr, sizeof tlsErr);
    if (tlsCode == PSA_ERROR_INSUFFICIENT_MEMORY) {
      r.error = "TLS: out of memory";
    } else if (tlsCode != 0 && tlsErr[0]) {
      r.error = std::string("TLS: ") + tlsErr;
    } else {
      r.error = http.errorToString(r.status).c_str();
    }
  }
  http.end();
  return r;
}

void taskMain(void*) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    std::string url;
    bool timeOnly;
    xSemaphoreTake(mtx, portMAX_DELAY);
    url = gUrl;
    timeOnly = gTimeOnly;
    xSemaphoreGive(mtx);
    failSize = 0;
    Result r = doRequest(url, timeOnly);
    Serial.printf("fetch done: HTTP %d %s, stack left %u bytes, lowest free heap %u\n", r.status, r.error.c_str(),
                  (unsigned)uxTaskGetStackHighWaterMark(nullptr), (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT));
    if (failSize)
      Serial.printf("fetch: allocation of %u bytes failed (free %u, largest block %u)\n", (unsigned)failSize,
                    (unsigned)failFree, (unsigned)failLargest);
    xSemaphoreTake(mtx, portMAX_DELAY);
    gResult = std::move(r);
    gDone = true;
    gBusy = false;
    xSemaphoreGive(mtx);
  }
}

bool start(const std::string& url, bool timeOnly) {
  if (!task) return false;
  xSemaphoreTake(mtx, portMAX_DELAY);
  if (gBusy) {
    xSemaphoreGive(mtx);
    return false;
  }
  gBusy = true;
  gDone = false;
  gUrl = url;
  gTimeOnly = timeOnly;
  xSemaphoreGive(mtx);
  xTaskNotifyGive(task);
  return true;
}

}  // namespace

void begin(const uint8_t* caBundle, size_t caBundleSize, const char* userAgent) {
  gCa = caBundle;
  gCaSize = caBundleSize;
  gUa = userAgent;
  mtx = xSemaphoreCreateMutex();
  heap_caps_register_failed_alloc_callback(onAllocFailed);
  // Core 0 with the Wi-Fi stack; LVGL runs in loop() on core 1.
  // Measured use is 5 KB (see "stack left" in the log); RAM is needed for TLS.
  xTaskCreatePinnedToCore(taskMain, "fetch", 12288, nullptr, 1, &task, 0);
}

bool busy() {
  xSemaphoreTake(mtx, portMAX_DELAY);
  const bool b = gBusy;
  xSemaphoreGive(mtx);
  return b;
}

bool startGet(const std::string& url) { return start(url, false); }
bool startTimeProbe(const std::string& httpUrl) { return start(httpUrl, true); }

bool take(Result& out) {
  xSemaphoreTake(mtx, portMAX_DELAY);
  const bool d = gDone;
  if (d) {
    out = std::move(gResult);
    gResult = Result{};
    gDone = false;
  }
  xSemaphoreGive(mtx);
  return d;
}

}  // namespace fetcher
