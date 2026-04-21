#include "Logger.h"

// Default: show everything up to and including setup messages.
// main.cpp adjusts this via --log-level or auto-quiet when --count N is set.
LogLevel g_logLevel = LogLevel::Setup;

// Set by main.cpp after WS server starts. When non-null, every LOG_ call also
// pushes the formatted message to connected WebSocket clients.
void (*g_logWsPushFn)(const char*) = nullptr;
