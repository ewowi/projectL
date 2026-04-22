#include <doctest/doctest.h>
#include "core/ProducerModule.h"
#include "core/ConsumerModule.h"

// Concrete producer: declares a small float array as its pixel buffer.
class TestProducer : public ProducerModule {
public:
    const char* name()     const override { return "TestProducer"; }
    const char* category() const override { return "effect"; }
    void setup()    override { declareBuffer(data_, 4, sizeof(float)); }
    void loop()     override {}
    void teardown() override {}
    void healthReport(char* buf, size_t len) const override { snprintf(buf, len, "ok"); }
    size_t classSize() const override { return sizeof(*this); }
    float data_[4] = {1.0f, 2.0f, 3.0f, 4.0f};
};

// Concrete consumer: wires to a producer and exposes what it received.
class TestConsumer : public ConsumerModule {
public:
    const char* name()     const override { return "TestConsumer"; }
    const char* category() const override { return "driver"; }
    void setup()    override {}
    void loop()     override {}
    void teardown() override {}
    void healthReport(char* buf, size_t len) const override { snprintf(buf, len, "ok"); }
    size_t classSize() const override { return sizeof(*this); }
    ProducerModule* producer() const { return producer_; }
};

TEST_SUITE("ProducerModule") {
    TEST_CASE("buffer is null before setup") {
        TestProducer p;
        CHECK(p.bufferPtr()  == nullptr);
        CHECK(p.bufferLen()  == 0);
        CHECK(p.bufferBytes() == 0);
    }

    TEST_CASE("declareBuffer registers pointer, length and elemSize") {
        TestProducer p;
        p.setup();
        CHECK(p.bufferPtr()      == static_cast<void*>(p.data_));
        CHECK(p.bufferLen()      == 4);
        CHECK(p.bufferElemSize() == sizeof(float));
        CHECK(p.bufferBytes()    == 4 * sizeof(float));
    }

    TEST_CASE("bufferPtr gives read access to the underlying array") {
        TestProducer p;
        p.setup();
        const float* floats = static_cast<const float*>(p.bufferPtr());
        CHECK(floats[0] == doctest::Approx(1.0f));
        CHECK(floats[3] == doctest::Approx(4.0f));
    }
}

TEST_SUITE("ConsumerModule") {
    TEST_CASE("producer_ is null before wiring") {
        TestConsumer c;
        CHECK(c.producer() == nullptr);
    }

    TEST_CASE("setInput('producer', ...) wires the producer") {
        TestProducer p;
        TestConsumer c;
        p.setup();
        c.setInput("producer", &p);
        CHECK(c.producer() == &p);
    }

    TEST_CASE("setInput ignores unknown keys") {
        TestProducer p;
        TestConsumer c;
        c.setInput("source", &p);   // DriverLayer-style key, not handled
        CHECK(c.producer() == nullptr);
    }

    TEST_CASE("consumer reads producer buffer after wiring") {
        TestProducer p;
        TestConsumer c;
        p.setup();
        c.setInput("producer", &p);
        REQUIRE(c.producer() != nullptr);
        const float* floats = static_cast<const float*>(c.producer()->bufferPtr());
        CHECK(floats[1] == doctest::Approx(2.0f));
    }
}
