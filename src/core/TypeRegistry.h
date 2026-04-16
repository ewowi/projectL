#pragma once
#include <functional>
#include <map>
#include <string>
#include <vector>
#include "StatefulModule.h"

using ModuleFactory = std::function<StatefulModule*()>;

// TypeRegistry — maps type-name strings to zero-argument factory functions.
// Modules self-register via the REGISTER_MODULE macro (see below).
// ModuleManager calls create() to instantiate modules from modules.json.
//
// The registry is a process-wide singleton so that static initializers
// from ModuleRegistrations.cpp can register before main() runs.
class TypeRegistry {
public:
    static TypeRegistry& instance();

    void registerType(const char* typeName, ModuleFactory factory);
    StatefulModule* create(const char* typeName) const;
    bool hasType(const char* typeName) const;

    // Fill `out` with all registered type names (alphabetical order).
    // Used by GET /api/types to populate the frontend type picker.
    void getTypes(std::vector<std::string>& out) const;

private:
    std::map<std::string, ModuleFactory> factories_;
};

// REGISTER_MODULE(TypeName)
// Place one call per module type in ModuleRegistrations.cpp.
// ModuleRegistrations.cpp must be compiled directly into each executable target
// (not into a static library) to prevent the linker from dead-stripping the
// static initializers that register the factories.
#define REGISTER_MODULE(TypeName)                                          \
    namespace {                                                            \
        static const bool _reg_##TypeName = [] {                          \
            TypeRegistry::instance().registerType(                         \
                #TypeName,                                                 \
                []() -> StatefulModule* { return new TypeName(); });       \
            return true;                                                   \
        }();                                                               \
    }
