// ModuleRegistrations.cpp — registers all module types with the TypeRegistry.
//
// This file must be compiled directly into each executable target (not into
// the core static library) to prevent the linker from dead-stripping the
// static initializers that register the factory functions.
// See CMakeLists.txt for how this is wired for the main binary and tests.

#include "core/TypeRegistry.h"
#include "modules/layer/ProducerLayer.h"
#include "modules/layer/ConsumerLayer.h"
#include "modules/SineEffect.h"
#include "modules/RipplesEffect.h"
#include "modules/LinesEffect.h"
#include "modules/BrightnessModifier.h"
#include "modules/PreviewModule.h"
#include "modules/SystemStatus.h"
#include "modules/Network.h"
#include "modules/WifiSta.h"
#include "modules/WifiAp.h"
#include "modules/Ethernet.h"

REGISTER_MODULE(ProducerLayer)
REGISTER_MODULE(ConsumerLayer)
REGISTER_MODULE(SineEffectModule)
REGISTER_MODULE(RipplesEffectModule)
REGISTER_MODULE(LinesEffectModule)
REGISTER_MODULE(BrightnessModifierModule)
REGISTER_MODULE(PreviewModule)
REGISTER_MODULE(SystemStatusModule)
REGISTER_MODULE(NetworkModule)
REGISTER_MODULE(WifiStaModule)
REGISTER_MODULE(WifiApModule)
REGISTER_MODULE(EthernetModule)
