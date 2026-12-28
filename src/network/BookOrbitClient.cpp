#include "BookOrbitClient.h"

#include <ArduinoJson.h>
#include <KOReaderSyncClient.h>
#include <Logging.h>

#ifdef SIMULATOR
#include <HTTPClient.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>

#include <memory>
#else
#include <SecureHttpClient.h>
#endif

#include "SleepProgressPolicy.h"

namespace BookOrbitClient {
namespace {
constexpr const char* PROGRESS_PATH = "/syncs/progress";
// A position reply is a few hundred bytes; anything far larger is not ours.
constexpr size_t MAX_RESPONSE_BYTES = 4096;
// Per request when the caller has a time budget.
constexpr uint16_t BUDGETED_IO_TIMEOUT_MS = 4000;

struct Response {
  int status = -1;
  bool complete = false;
  std::string body;
};

Response request(const Account& account, const char* method, const std::string& url, const std::string& body,
                 const Cancel cancel, void* context) {
  Response response;
  if (cancel && cancel(context)) return response;
#ifdef SIMULATOR
  HTTPClient http;
  WiFiClient plainClient;
  std::unique_ptr<WiFiClientSecure> secureClient;
  if (url.rfind("https://", 0) == 0) {
    secureClient.reset(new WiFiClientSecure);
    secureClient->setInsecure();
    http.begin(*secureClient, url.c_str());
  } else {
    http.begin(plainClient, url.c_str());
  }
  http.addHeader("Accept", "application/json");
  http.addHeader("x-auth-user", account.user.c_str());
  http.addHeader("x-auth-key", account.key.c_str());
  if (!body.empty()) http.addHeader("Content-Type", "application/json");
  if (cancel) http.setTimeout(BUDGETED_IO_TIMEOUT_MS);
  response.status = body.empty() ? http.GET() : http.PUT(body.c_str());
  const auto text = http.getString();
  response.complete = text.length() <= MAX_RESPONSE_BYTES;
  if (response.complete) response.body.assign(text.c_str(), text.length());
  http.end();
#else
  freeink::SecureHttpClient http;
  // Home servers commonly use a private certificate authority, as the reader's sync client assumes.
  http.setInsecure();
  if (!http.begin(url)) {
    LOG_ERR("BookOrbit", "Bad server address");
    return response;
  }
  http.addHeader("Accept", std::string("application/json"));
  http.addHeader("x-auth-user", account.user);
  http.addHeader("x-auth-key", account.key);
  if (!body.empty()) http.addHeader("Content-Type", std::string("application/json"));
  freeink::SecureHttpClient::AbortCallback abort;
  if (cancel) {
    http.setTimeout(BUDGETED_IO_TIMEOUT_MS);
    abort = [cancel, context] { return cancel(context); };
  }
  bool tooLarge = false;
  response.status = http.sendRequest(
      method, body.empty() ? nullptr : reinterpret_cast<const uint8_t*>(body.data()), body.size(),
      [&](const uint8_t* data, const size_t length) {
        if (length > MAX_RESPONSE_BYTES - response.body.size()) {
          tooLarge = true;
          return false;
        }
        response.body.append(reinterpret_cast<const char*>(data), length);
        return true;
      },
      abort);
  response.complete = !tooLarge && (http.responseComplete() || (response.status == 204 && response.body.empty()));
  http.end();
#endif
  lastHttpCode = response.status;
  LOG_DBG("BookOrbit", "%s -> HTTP %d", method, response.status);
  return response;
}

Result statusResult(const Response& response) {
  if (response.status <= 0) return Result::NETWORK_ERROR;
  if (response.status == 401 || response.status == 403) return Result::AUTH_FAILED;
  if (response.status == 404) return Result::NOT_IN_LIBRARY;
  if (response.status < 200 || response.status >= 300) return Result::SERVER_ERROR;
  return response.complete ? Result::OK : Result::NETWORK_ERROR;
}

// OK means "go ahead and upload".
Result checkForward(const Account& account, const Position& position, const std::string& base, const Cancel cancel,
                    void* context) {
  const Response response =
      request(account, "GET", base + PROGRESS_PATH + "/" + position.document, {}, cancel, context);
  const Result result = statusResult(response);
  if (result != Result::OK) return result;
  JsonDocument doc;
  if (deserializeJson(doc, response.body) || !doc.is<JsonObject>()) return Result::SERVER_ERROR;
  // BookOrbit answers {} when it holds no position for the book.
  using Remote = SleepProgressPolicy::Remote;
  const JsonVariantConst remote = doc["percentage"];
  if (!remote.isNull() && !remote.is<float>()) return Result::SERVER_ERROR;
  return SleepProgressPolicy::mayUpload(position.percentage, remote.isNull() ? Remote::Absent : Remote::Present,
                                        remote.as<float>())
             ? Result::OK
             : Result::ALREADY_AHEAD;
}
}  // namespace

std::string apiBase(const std::string& url) {
  if (url.empty()) return {};
  std::string base = url.find("://") == std::string::npos ? "http://" + url : url;
  const auto trimSlashes = [&base] {
    while (!base.empty() && base.back() == '/') base.pop_back();
  };
  trimSlashes();
  // Accept an address pasted with BookOrbit's API path already on it.
  for (const char* suffix : {"/api/v1/koreader", "/api/v1"}) {
    const std::string tail = suffix;
    if (base.size() > tail.size() && base.compare(base.size() - tail.size(), tail.size(), tail) == 0) {
      base.erase(base.size() - tail.size());
      break;
    }
  }
  trimSlashes();
  return base + "/api/v1/koreader";
}

Result send(const Account& account, const Position& position, const bool forwardOnly, const Cancel cancel,
            void* context) {
  lastHttpCode = 0;
  if (account.url.empty() || account.user.empty() || account.key.empty() || position.document.empty()) {
    return Result::NOT_SENT;
  }
  if (ESP.getFreeHeap() < KOReaderSyncClient::MIN_FREE_HEAP_FOR_TLS ||
      ESP.getMaxAllocHeap() < KOReaderSyncClient::MIN_MAX_ALLOC_HEAP_FOR_TLS) {
    LOG_ERR("BookOrbit", "Not enough memory: %u free, %u largest block", static_cast<unsigned>(ESP.getFreeHeap()),
            static_cast<unsigned>(ESP.getMaxAllocHeap()));
    return Result::LOW_MEMORY;
  }
  const std::string base = apiBase(account.url);
  if (forwardOnly) {
    const Result check = checkForward(account, position, base, cancel, context);
    if (check != Result::OK) return check;
  }
  std::string body;
  {
    // BookOrbit rejects unknown fields, so this is deliberately not the
    // reader's own progress payload.
    JsonDocument doc;
    doc["document"] = position.document;
    doc["progress"] = position.xpath;
    doc["percentage"] = position.percentage;
    doc["device"] = position.device;
    doc["device_id"] = position.deviceId;
    serializeJson(doc, body);
  }
  return statusResult(request(account, "PUT", base + PROGRESS_PATH, body, cancel, context));
}

}  // namespace BookOrbitClient
