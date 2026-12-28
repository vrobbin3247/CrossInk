#pragma once

#include <ArduinoJson.h>
#include <PersistableStore.h>

#include <string>

#include "network/BookOrbitClient.h"

/**
 * The optional BookOrbit account that also receives reading progress. Kept in
 * its own file so the reader's sync server settings are never touched. The
 * password is obfuscated with the device key, like the sync server's.
 */
class BookOrbitStore : public PersistableStore<BookOrbitStore> {
 private:
  std::string serverUrl;
  std::string username;
  std::string password;

  BookOrbitStore() = default;
  ~BookOrbitStore() = default;

  friend class PersistableStore<BookOrbitStore>;

 public:
  static const char* getFilePath() { return "/.crosspoint/bookorbit.json"; }
  void toJson(JsonDocument& doc) const;
  bool fromJson(JsonVariantConst doc);

  const std::string& getServerUrl() const {
    ensureLoaded();
    return serverUrl;
  }
  const std::string& getUsername() const {
    ensureLoaded();
    return username;
  }
  const std::string& getPassword() const {
    ensureLoaded();
    return password;
  }
  void setServerUrl(const std::string& value);
  void setUsername(const std::string& value);
  void setPassword(const std::string& value);

  // True once the address, username and password are all set.
  bool isConfigured() const;
  BookOrbitClient::Account account() const;
};

#define BOOKORBIT_STORE BookOrbitStore::getInstance()
