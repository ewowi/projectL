// Compiled by the core_only CMake target with src_stubs/ before src/ on the
// include path, so any #include "pal/..." in the listed headers triggers a
// #error. Add a header here once it is PAL-free.
//
// Known violations NOT listed (documented, backlogged for extraction):
//   StatefulModule.h -- pal/Pal.h (runSetup/runLoop inline bodies)
//   TypeRegistry.h   -- via StatefulModule.h
//   ProducerModule.h -- via StatefulModule.h
//   ConsumerModule.h -- via StatefulModule.h
//   ModuleManager.h  -- via StatefulModule.h
//   Scheduler.h/cpp  -- pal/MemoryStats.h, pal/Pal.h (timing, semaphore)
//   PhysMap.h        -- pal/Pal.h (psram_malloc/free)
//   ModuleManager.cpp-- pal/Pal.h, pal/FileSystem.h (state persistence)
#include "core/BuildInfo.h"
#include "core/Coord3D.h"
#include "core/KvStore.h"
#include "core/Logger.h"
#include "core/Module.h"
#include "core/Timing.h"
