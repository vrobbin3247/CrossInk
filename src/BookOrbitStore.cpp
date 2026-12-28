#include "BookOrbitStore.h"

#include <Logging.h>
#include <MD5Builder.h>
#include <ObfuscationUtils.h>

void BookOrbitStore::toJson(JsonDocument& doc) const {
  // Fields directly: saveToFile() already holds the store mutex.
  doc["serverUrl"] = serverUrl;
  doc["username"] = username;
  doc["password_obf"] = obfuscation::obfuscateToBase64(password);
}

bool BookOrbitStore::fromJson(JsonVariantConst doc) {
  serverUrl = doc["serverUrl"] | "";
  username = doc["username"] | "";
  obfuscation::DecodeStatus status = obfuscation::DecodeStatus::INVALID;
  password = obfuscation::deobfuscateFromBase64(doc["password_obf"] | "", &status);
  if (status == obfuscation::DecodeStatus::LEGACY && !password.empty()) requestResave();
  if (status == obfuscation::DecodeStatus::INVALID || status == obfuscation::DecodeStatus::EMPTY || password.empty()) {
    // A hand-written file may carry a plain password; save it obfuscated.
    const char* plain = doc["password"] | "";
    if (*plain != '\0') {
      password = plain;
      requestResave();
    } else if (status == obfuscation::DecodeStatus::INVALID) {
      LOG_ERR("BookOrbit", "Ignoring unreadable password");
    }
  }
  return true;
}

void BookOrbitStore::setServerUrl(const std::string& value) {
  ensureLoaded();
  serverUrl = value;
}

void BookOrbitStore::setUsername(const std::string& value) {
  ensureLoaded();
  username = value;
}

void BookOrbitStore::setPassword(const std::string& value) {
  ensureLoaded();
  password = value;
}

bool BookOrbitStore::isConfigured() const {
  ensureLoaded();
  return !serverUrl.empty() && !username.empty() && !password.empty();
}

BookOrbitClient::Account BookOrbitStore::account() const {
  if (!isConfigured()) return {};
  // BookOrbit's KOReader endpoints take the MD5 of the password as the key.
  MD5Builder md5;
  md5.begin();
  md5.add(password.c_str());
  md5.calculate();
  return {serverUrl, username, md5.toString().c_str()};
}
