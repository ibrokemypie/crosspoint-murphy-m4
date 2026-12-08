#pragma once

#include "ProgressComparison.h"

// Decisions for automatic progress sync: pull when a book opens, push when it
// closes or the device sleeps. Kept free of Arduino so native tests can run them.
namespace koautosync {

// Whether auto sync may run: it needs the setting on and sync credentials.
bool enabled(bool settingOn, bool hasCredentials);

// On open: jump only when the server's position is ahead of this device's.
bool shouldPull(ProgressComparison comparison);

// On close or sleep: push when the server has no record for the book, or this
// device is ahead. A server ahead is left alone, so a book opened here while
// the pull failed cannot drag another device's further position back.
bool shouldPush(bool remoteFound, ProgressComparison comparison);

}  // namespace koautosync
