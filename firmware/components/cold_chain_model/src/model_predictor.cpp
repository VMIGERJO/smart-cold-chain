#include "cold_chain/model_predictor.hpp"

#include <algorithm>
#include <cmath>

#include "tensorflow/lite/micro/schema/schema_generated.h"

namespace cold_chain {
namespace {

// No load changes this much in an hour. A model that says so is broken.
constexpr float kLargestChange = 30.0F;

bool IsRow(const TfLiteTensor* tensor, std::size_t values) {
    return tensor != nullptr && tensor->type == kTfLiteFloat32 &&
           tensor->bytes == values * sizeof(float);
}

}  // namespace

ModelPredictor::ModelPredictor(Sha256 sha256, const ModelBytes& model)
    : ready_(Load(sha256, model)) {}

bool ModelPredictor::Load(Sha256 sha256, const ModelBytes& model) {
    // Damaged bytes can send the interpreter to wrong places in memory, and stop the whole device.
    Digest digest{};
    if (model.data == nullptr || !sha256(model.data, model.size, digest) ||
        digest != model.sha256) {
        return false;
    }
    const tflite::Model* graph = tflite::GetModel(model.data);
    if (graph->version() != TFLITE_SCHEMA_VERSION ||
        operations_.AddFullyConnected() != kTfLiteOk) {
        return false;
    }
    interpreter_.emplace(graph, operations_, memory_.data(), memory_.size());
    return interpreter_->AllocateTensors() == kTfLiteOk && interpreter_->inputs_size() == 1 &&
           interpreter_->outputs_size() == 1 && IsRow(interpreter_->input(0), kModelInputs) &&
           IsRow(interpreter_->output(0), kForecastMinutes.size());
}

bool ModelPredictor::Predict(const History& history, Forecast& out) {
    ModelInputs inputs;
    float now = 0;
    if (!ready_ || !MakeModelInputs(history, inputs) || !RecentLoad(history, now)) {
        return false;
    }
    std::copy(inputs.begin(), inputs.end(), interpreter_->typed_input_tensor<float>(0));
    if (interpreter_->Invoke() != kTfLiteOk) {
        return false;
    }
    const float* change = interpreter_->typed_output_tensor<float>(0);
    Forecast forecast{};
    for (std::size_t i = 0; i < forecast.size(); ++i) {
        // Written so that a result that is not a number fails too.
        if (!(std::abs(change[i]) <= kLargestChange)) {
            return false;
        }
        forecast[i] = static_cast<std::int16_t>(std::lround((now + change[i]) * 100.0F));
    }
    out = forecast;
    return true;
}

}  // namespace cold_chain
