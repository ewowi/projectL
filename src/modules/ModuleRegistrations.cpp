// ModuleRegistrations.cpp — registers LED-domain module types with the TypeRegistry.
//
// This file must be compiled directly into each executable target (not into
// the core static library) to prevent the linker from dead-stripping the
// static initializers that register the factory functions.
//
// Infrastructure modules (NetworkModule, SystemStatusModule, etc.) are registered
// in src/core/CoreRegistrations.cpp, which is always compiled.
// Library consumers that do not need the LED pipeline can exclude this file via
// library.json srcFilter and provide their own domain registrations.

#include "core/TypeRegistry.h"
#include "modules/drivers/ArtNetOutModule.h"
#include "modules/drivers/PreviewModule.h"
#include "modules/effects/ArtNetInModule.h"
#include "modules/effects/DistortionWaves2DEffect.h"
#include "modules/effects/FlowFluidEffect.h"
#include "modules/effects/GameOfLifeEffect.h"
#include "modules/effects/LinesEffect.h"
#include "modules/effects/NoiseEffect2D.h"
#include "modules/effects/RipplesEffect.h"
#include "modules/effects/SineEffect.h"
#include "modules/layers/DriverLayer.h"
#include "modules/layers/EffectsLayer.h"
#include "modules/layouts/GridLayout.h"
#include "modules/layouts/RingLayout.h"
#include "modules/layouts/WheelLayout.h"
#include "modules/layouts/XmasTreeLayout.h"
#include "modules/modifiers/CheckerboardModifier.h"
#include "modules/modifiers/MirrorModifier.h"
#include "modules/modifiers/RotateModifier.h"
#include "modules/modifiers/ScrollModifier.h"
#include "modules/modifiers/TileModifier.h"

REGISTER_MODULE(EffectsLayer)
REGISTER_MODULE(DriverLayer)
REGISTER_MODULE(GridLayout)
REGISTER_MODULE(RingLayout)
REGISTER_MODULE(WheelLayout)
REGISTER_MODULE(XmasTreeLayout)
REGISTER_MODULE(SineEffectModule)
REGISTER_MODULE(RipplesEffectModule)
REGISTER_MODULE(LinesEffectModule)
REGISTER_MODULE(GameOfLifeEffect)
REGISTER_MODULE(NoiseEffect2D)
REGISTER_MODULE(FlowFluidEffect)
REGISTER_MODULE(DistortionWaves2DEffect)
REGISTER_MODULE(MirrorModifier)
REGISTER_MODULE(CheckerboardModifier)
REGISTER_MODULE(ScrollModifier)
REGISTER_MODULE(RotateModifier)
REGISTER_MODULE(TileModifier)
REGISTER_MODULE(ArtNetInModule)
REGISTER_MODULE(ArtNetOutModule)
REGISTER_MODULE(PreviewModule)
