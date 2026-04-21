// ModuleRegistrations.cpp — registers all module types with the TypeRegistry.
//
// This file must be compiled directly into each executable target (not into
// the core static library) to prevent the linker from dead-stripping the
// static initializers that register the factory functions.
// See CMakeLists.txt for how this is wired for the main binary and tests.

#include "core/TypeRegistry.h"
#include "modules/layers/EffectsLayer.h"
#include "modules/layers/DriverLayer.h"
#include "modules/layouts/GridLayout.h"
#include "modules/effects/SineEffect.h"
#include "modules/effects/RipplesEffect.h"
#include "modules/effects/LinesEffect.h"
#include "modules/effects/ArtNetInModule.h"
#include "modules/effects/GameOfLifeEffect.h"
#include "modules/effects/NoiseEffect2D.h"
#include "modules/effects/DistortionWaves2DEffect.h"
#include "modules/modifiers/BrightnessModifier.h"
#include "modules/drivers/PreviewModule.h"
#include "modules/drivers/ArtNetOutModule.h"
#include "modules/system/SystemStatus.h"
#include "modules/system/Network.h"
#include "modules/system/WifiSta.h"
#include "modules/system/WifiAp.h"
#include "modules/system/Ethernet.h"
#include "modules/system/DeviceDiscovery.h"
#include "modules/system/TasksModule.h"
#include "modules/system/FileManagerModule.h"

REGISTER_MODULE(EffectsLayer)
REGISTER_MODULE(DriverLayer)
REGISTER_MODULE(GridLayout)
REGISTER_MODULE(SineEffectModule)
REGISTER_MODULE(RipplesEffectModule)
REGISTER_MODULE(LinesEffectModule)
REGISTER_MODULE(GameOfLifeEffect)
REGISTER_MODULE(NoiseEffect2D)
REGISTER_MODULE(DistortionWaves2DEffect)
REGISTER_MODULE(BrightnessModifierModule)
REGISTER_MODULE(ArtNetInModule)
REGISTER_MODULE(ArtNetOutModule)
REGISTER_MODULE(PreviewModule)
REGISTER_MODULE(SystemStatusModule)
REGISTER_MODULE(NetworkModule)
REGISTER_MODULE(WifiStaModule)
REGISTER_MODULE(WifiApModule)
REGISTER_MODULE(EthernetModule)
REGISTER_MODULE(DeviceDiscoveryModule)
REGISTER_MODULE(TasksModule)
REGISTER_MODULE(FileManagerModule)
