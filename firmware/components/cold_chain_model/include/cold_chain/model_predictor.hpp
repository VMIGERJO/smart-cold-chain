#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "cold_chain/forecast.hpp"
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"

namespace cold_chain {

// A trained model in the TensorFlow Lite format. Must be aligned to 16 bytes and stay in memory.
struct ModelBytes {
    const std::uint8_t* data = nullptr;
    std::size_t size = 0;
    Digest sha256{};
};

// Made by model/train.py.
extern const ModelBytes kForecastModel;

// The AI model: a small neural network, run by LiteRT for Microcontrollers.
class ModelPredictor : public Predictor {
public:
    explicit ModelPredictor(Sha256 sha256, const ModelBytes& model = kForecastModel);
    ModelPredictor(const ModelPredictor&) = delete;
    ModelPredictor& operator=(const ModelPredictor&) = delete;

    // False if the model did not load. Predict then always returns false.
    bool Ready() const { return ready_; }
    // Working memory that the model really uses, in bytes.
    std::size_t MemoryUsed() const { return ready_ ? interpreter_->arena_used_bytes() : 0; }

    bool Predict(const History& history, Forecast& out) override;

private:
    bool Load(Sha256 sha256, const ModelBytes& model);

    static constexpr std::size_t kMemory = 4 * 1024;
    alignas(16) std::array<std::uint8_t, kMemory> memory_{};
    tflite::MicroMutableOpResolver<1> operations_;
    std::optional<tflite::MicroInterpreter> interpreter_;
    bool ready_ = false;
};

}  // namespace cold_chain
