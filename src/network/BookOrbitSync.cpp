#include "BookOrbitSync.h"

#include <Epub.h>
#include <I18n.h>
#include <KOReaderDocumentId.h>
#include <KOReaderSyncClient.h>
#include <Logging.h>
#include <SyncLog.h>

#include "BookOrbitStore.h"
#include "CrossPointSettings.h"
#include "ReadingSyncUpload.h"

namespace BookOrbitSync {
namespace {
const char* outcomeName(const BookOrbitClient::Result result) {
  using Result = BookOrbitClient::Result;
  switch (result) {
    case Result::NOT_SENT:
      return "not-sent";
    case Result::OK:
      return "ok";
    case Result::ALREADY_AHEAD:
      return "already-ahead";
    case Result::NOT_IN_LIBRARY:
      return "not-in-library";
    case Result::AUTH_FAILED:
      return "auth-failed";
    case Result::NETWORK_ERROR:
      return "network-error";
    case Result::SERVER_ERROR:
      return "server-error";
    case Result::LOW_MEMORY:
      return "low-memory";
  }
  return "unknown";
}

bool preparePosition(const std::string& path, const bool cachedOnly, BookOrbitClient::Position& position) {
  {
    // BookOrbit holds files, so the position refers to this file's own content
    // whatever the sync server's matching method is.
    ReadingSyncUpload::MappedPosition mapped;
    if (!ReadingSyncUpload::mapSavedPosition(path, DocumentMatchMethod::BINARY, mapped, nullptr, cachedOnly)) {
      return false;
    }
    position.xpath = std::move(mapped.xpath);
    position.percentage = mapped.percentage;
  }
  position.document = KOReaderDocumentId::calculate(path);
  if (position.document.empty()) return false;
  position.device = SETTINGS.getEffectiveDeviceName();
  char deviceId[32];
  position.deviceId = KOReaderSyncClient::readerId(deviceId, sizeof(deviceId)) ? deviceId : "crossink-device";
  return true;
}
}  // namespace

BookOrbitClient::Result send(const std::string& path, const bool forwardOnly, const BookOrbitClient::Cancel cancel,
                             void* context, const bool cachedOnly) {
  if (!BOOKORBIT_STORE.isConfigured()) return BookOrbitClient::Result::NOT_SENT;
  BookOrbitClient::Position position;
  if (!preparePosition(path, cachedOnly, position)) {
    LOG_INF("BookOrbit", "No saved position to send: %s", path.c_str());
    return BookOrbitClient::Result::NOT_SENT;
  }
  const auto result = BookOrbitClient::send(BOOKORBIT_STORE.account(), position, forwardOnly, cancel, context);
  LOG_INF("BookOrbit", "Progress %.4f: %s (HTTP %d)", position.percentage, outcomeName(result),
          BookOrbitClient::lastHttpCode);
  SyncLog::record("BOOKORBIT", "/bookorbit/progress", BookOrbitClient::lastHttpCode, outcomeName(result));
  return result;
}

const char* statusLabel(const BookOrbitClient::Result result) {
  using Result = BookOrbitClient::Result;
  switch (result) {
    case Result::NOT_SENT:
      return tr(STR_BOOKORBIT_NOT_SENT);
    case Result::OK:
      return tr(STR_DONE);
    case Result::ALREADY_AHEAD:
      return tr(STR_BOOKORBIT_AHEAD);
    case Result::NOT_IN_LIBRARY:
      return tr(STR_BOOKORBIT_NOT_IN_LIBRARY);
    case Result::AUTH_FAILED:
      return tr(STR_BOOKORBIT_SIGN_IN_FAILED);
    case Result::NETWORK_ERROR:
      return tr(STR_BOOKORBIT_UNREACHABLE);
    case Result::SERVER_ERROR:
    case Result::LOW_MEMORY:
      return tr(STR_SYNC_FAILED_MSG);
  }
  return tr(STR_SYNC_FAILED_MSG);
}

bool failed(const BookOrbitClient::Result result) {
  using Result = BookOrbitClient::Result;
  return result != Result::OK && result != Result::ALREADY_AHEAD;
}

}  // namespace BookOrbitSync
