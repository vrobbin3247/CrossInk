#pragma once

#include <string>

#include "BookOrbitClient.h"

// Sends a book's saved position to the BookOrbit account, if one is set up.
// Independent of the reader's own sync server: its outcome never changes theirs.
namespace BookOrbitSync {

// Loads the saved position from SD, so call it after the position is saved and
// with no EPUB held, to leave the TLS handshake enough memory. `cachedOnly`
// never builds missing book caches (the sleep path).
BookOrbitClient::Result send(const std::string& path, bool forwardOnly, BookOrbitClient::Cancel cancel = nullptr,
                             void* context = nullptr, bool cachedOnly = false);

// Short translated result for sync screens.
const char* statusLabel(BookOrbitClient::Result result);

// True when the user should notice: nothing reached BookOrbit although it should have.
bool failed(BookOrbitClient::Result result);

}  // namespace BookOrbitSync
