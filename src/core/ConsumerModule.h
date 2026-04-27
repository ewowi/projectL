#pragma once
#include <cstring>

#include "core/ProducerModule.h"
#include "core/StatefulModule.h"

// ConsumerModule — base class for modules that read from a single ProducerModule.
//
// Wire via setInput("producer", &producerInstance) at runtime.
// The producer_ pointer is available to subclasses in loop().
//
// DriverLayer does NOT extend this class (it has up to 8 EffectsLayer sources).
// This base is intended for new domain-specific consumers such as FastLED-MM drivers.
class ConsumerModule : public StatefulModuleBase {
 public:
  void setInput(const char* key, Module* m) override {
    if (strcmp(key, "producer") == 0) producer_ = static_cast<ProducerModule*>(m);
  }

 protected:
  ProducerModule* producer_ = nullptr;
};
