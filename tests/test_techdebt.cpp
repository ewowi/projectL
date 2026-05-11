// Print classSize for every registered module type and every core infrastructure
// class so deploy/techdebt.py can collect instance sizes without needing a C++
// toolchain at script runtime.
//
// Output formats:
//   CLASSSIZE    TypeName N    -- registered module types (via TypeRegistry)
//   RUNTIMESIZE  TypeName N    -- classSize + controls[] heap + pendingProps_ (post-setup estimate)
//   CATEGORY     TypeName cat  -- module category string
//   CORESIZE     ClassName N   -- core infrastructure class sizeof

#include <doctest/doctest.h>

#include <cstdio>
#include <string>
#include <vector>

#include "core/ConsumerModule.h"
#include "core/HttpServer.h"
#include "core/KvStore.h"
#include "core/Module.h"
#include "core/ModuleManager.h"
#include "core/PhysMap.h"
#include "core/ProducerModule.h"
#include "core/Scheduler.h"
#include "core/StatefulModule.h"
#include "core/Timing.h"
#include "core/TypeRegistry.h"
#include "core/WsServer.h"

TEST_CASE("techdebt - classSize per registered type") {
  std::vector<std::string> types;
  TypeRegistry::instance().getTypes(types);
  for (const auto& name : types) {
    StatefulModuleBase* m = TypeRegistry::instance().create(name.c_str());
    if (m) {
      printf("CLASSSIZE %s %zu\n", name.c_str(), m->classSize());
      printf("RUNTIMESIZE %s %zu\n", name.c_str(), m->baseHeapUsage());
      printf("CATEGORY %s %s\n", name.c_str(), m->category());
      fflush(stdout);
      delete m;
    }
  }
}

TEST_CASE("techdebt - classSize for core infrastructure classes") {
#define CORESIZE(C)                           \
  printf("CORESIZE " #C " %zu\n", sizeof(C)); \
  fflush(stdout)
  CORESIZE(Module);
  CORESIZE(StatefulModuleBase);
  CORESIZE(ProducerModule);
  CORESIZE(ConsumerModule);
  CORESIZE(Scheduler);
  CORESIZE(ModuleManager);
  CORESIZE(KvStore);
  CORESIZE(TypeRegistry);
  CORESIZE(HttpServer);
  CORESIZE(WsServer);
  CORESIZE(PhysMap);
  CORESIZE(ModuleTiming);
#undef CORESIZE
}
