// ModuleRegistrations.cpp — registers all module types with the TypeRegistry.
//
// This file must be compiled directly into each executable target (not into
// the core static library) to prevent the linker from dead-stripping the
// static initializers that register the factory functions.
// See CMakeLists.txt for how this is wired for the main binary and tests.

#include "core/TypeRegistry.h"
#include "modules/layer/ProducerLayer.h"
#include "modules/layer/ConsumerLayer.h"
#include "modules/SineEffectModule.h"
#include "modules/BrightnessModModule.h"
#include "modules/PreviewModule.h"
#include "modules/SystemInfoModule.h"

REGISTER_MODULE(ProducerLayer)
REGISTER_MODULE(ConsumerLayer)
REGISTER_MODULE(SineEffectModule)
REGISTER_MODULE(BrightnessModModule)
REGISTER_MODULE(PreviewModule)
REGISTER_MODULE(SystemInfoModule)
