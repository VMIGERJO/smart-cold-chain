#include "cold_chain/guarded_predictor.hpp"

namespace cold_chain {

GuardedPredictor::GuardedPredictor(Predictor& predictor, volatile std::uint32_t& note)
    : predictor_(predictor), note_(note), off_(note == kInside || note == kOff) {
    note_ = off_ ? kOff : 0;
}

bool GuardedPredictor::Predict(const History& history, Forecast& out) {
    if (off_) {
        return false;
    }
    note_ = kInside;
    const bool ok = predictor_.Predict(history, out);
    note_ = 0;
    return ok;
}

}  // namespace cold_chain
