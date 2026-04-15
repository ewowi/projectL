#include "Logger.h"

// Default: show everything up to and including setup messages.
// main.cpp adjusts this via --log-level or auto-quiet when --count N is set.
LogLevel g_logLevel = LogLevel::Setup;
