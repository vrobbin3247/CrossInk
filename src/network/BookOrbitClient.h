#pragma once

#include <cstdint>
#include <string>

/**
 * Sends a reading position to a BookOrbit server through its KOReader sync
 * endpoints. This is a second, one-way destination: the reader's own sync
 * server (KOReaderSyncClient) is configured and contacted separately.
 */
namespace BookOrbitClient {

enum class Result : uint8_t {
  NOT_SENT,        // no account configured, or no usable saved position
  OK,              // BookOrbit accepted the position
  ALREADY_AHEAD,   // forward-only: BookOrbit is already at or past this position
  NOT_IN_LIBRARY,  // no file in BookOrbit has this content hash
  AUTH_FAILED,
  NETWORK_ERROR,
  SERVER_ERROR,
  LOW_MEMORY,
};

struct Account {
  std::string url;   // server address as typed: http(s)://host[:port]
  std::string user;  // KOReader sync username from BookOrbit
  std::string key;   // MD5 of the KOReader sync password
};

struct Position {
  std::string document;  // partial-MD5 of the file content; BookOrbit cannot match by filename
  std::string xpath;
  float percentage = 0;
  std::string device;
  std::string deviceId;
};

// Return true to give up (the sleep path's time budget).
using Cancel = bool (*)(void*);

// HTTP status of the last request made by send(); 0 or less when none arrived.
inline int lastHttpCode = 0;

// "host:port" -> "http://host:port/api/v1/koreader"; empty stays empty.
std::string apiBase(const std::string& url);

// With forwardOnly, reads BookOrbit first and uploads only when the reader is
// further along; an unreadable reply leaves BookOrbit untouched.
Result send(const Account& account, const Position& position, bool forwardOnly, Cancel cancel = nullptr,
            void* context = nullptr);

}  // namespace BookOrbitClient
