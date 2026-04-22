#pragma once
class ModuleManager;
class HttpServer;

// Register all core REST endpoints on server.
// Shared by the embedded entry point (via AppSetup.h) and the PC main().
void registerCoreRoutes(ModuleManager& mm, HttpServer& server);
