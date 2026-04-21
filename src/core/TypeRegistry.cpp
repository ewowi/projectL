#include "TypeRegistry.h"
#include <cstdio>

TypeRegistry& TypeRegistry::instance() {
    static TypeRegistry inst;
    return inst;
}

void TypeRegistry::registerType(const char* typeName, ModuleFactory factory) {
    factories_[typeName] = std::move(factory);
}

StatefulModule* TypeRegistry::create(const char* typeName) const {
    auto it = factories_.find(typeName);
    if (it == factories_.end()) {
        printf("[TypeRegistry] unknown type: %s\n", typeName);
        return nullptr;
    }
    return it->second();
}

bool TypeRegistry::hasType(const char* typeName) const {
    return factories_.count(typeName) > 0;
}

void TypeRegistry::getTypes(std::vector<std::string>& out) const {
    out.clear();
    for (const auto& kv : factories_) out.push_back(kv.first);
}

void TypeRegistry::getTypesDetailed(JsonArray out) const {
    for (const auto& kv : factories_) {
        StatefulModule* m = kv.second();
        JsonObject obj = out.add<JsonObject>();
        obj["name"]                   = kv.first.c_str();
        obj["category"]               = m->category();
        obj["tags"]                   = m->tags();
        obj["allowedChildCategories"] = m->allowedChildCategories();
        delete m;
    }
}
