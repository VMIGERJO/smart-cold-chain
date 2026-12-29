"""Trains the forecast on simulated trips and writes it as C++ code for the device.

Needs TensorFlow, so GitHub runs it: see .github/workflows/train.yml. The rows come from
`build/cold_chain_forecast samples`, which calculates the inputs with the code of the device.
"""

import hashlib
import json
import os
import sys
from pathlib import Path

os.environ["TF_DETERMINISTIC_OPS"] = "1"

import keras
import numpy as np
import tensorflow as tf

INPUTS = 18
MINUTES = (15, 30, 45, 60)
SEED = 1
LAYERS = (32, 32)
EPOCHS = 30
BATCH = 1024

HEADER = """// Made by model/train.py from simulated trips. Do not edit.
#include "cold_chain/model_predictor.hpp"

namespace cold_chain {
namespace {

alignas(16) const std::uint8_t kBytes[] = {
"""


def load(folder: Path, name: str) -> tuple[np.ndarray, np.ndarray]:
    rows = np.fromfile(folder / f"simulated-samples-{name}.f32", np.float32)
    rows = rows.reshape(-1, INPUTS + len(MINUTES))
    return rows[:, :INPUTS], rows[:, INPUTS:]


def network() -> keras.Sequential:
    hidden = [keras.layers.Dense(size, activation="relu") for size in LAYERS]
    return keras.Sequential([keras.Input((INPUTS,)), *hidden, keras.layers.Dense(len(MINUTES))])


def train(inputs: np.ndarray, changes: np.ndarray) -> keras.Sequential:
    """Learns on scaled numbers, then puts the scaling in the first and last layer."""
    mean, spread, reach = inputs.mean(0), inputs.std(0), changes.std(0)
    model = network()
    steps = EPOCHS * (len(inputs) // BATCH + 1)
    model.compile(
        optimizer=keras.optimizers.Adam(keras.optimizers.schedules.CosineDecay(2e-3, steps)),
        # Counts large errors less than their square, so rare lid openings don't rule the rest.
        loss=keras.losses.Huber(0.5),
    )
    model.fit((inputs - mean) / spread, changes / reach, BATCH, EPOCHS, verbose=2)

    first, last = model.layers[0], model.layers[-1]
    weights, bias = first.get_weights()
    first.set_weights([weights / spread[:, None], bias - (mean / spread) @ weights])
    weights, bias = last.get_weights()
    last.set_weights([weights * reach, bias * reach])
    return model


def as_code(model: bytes) -> str:
    lines = [
        "    " + " ".join(f"0x{byte:02x}," for byte in model[i : i + 16])
        for i in range(0, len(model), 16)
    ]
    digest = [f"0x{byte:02x}" for byte in hashlib.sha256(model).digest()]
    footer = (
        "\n};\n\n}  // namespace\n\n"
        "const ModelBytes kForecastModel{kBytes,\n"
        "                                sizeof(kBytes),\n"
        "                                {" + ", ".join(digest[:16]) + ",\n"
        "                                 " + ", ".join(digest[16:]) + "}};\n\n"
        "}  // namespace cold_chain\n"
    )
    return HEADER + "\n".join(lines) + footer


def main(samples: Path, output: Path) -> None:
    keras.utils.set_random_seed(SEED)
    model = train(*load(samples, "train"))
    inputs, changes = load(samples, "validation")
    errors = np.abs(model.predict(inputs, BATCH, verbose=0) - changes).mean(0)

    lite = tf.lite.TFLiteConverter.from_keras_model(model).convert()
    output.mkdir(parents=True, exist_ok=True)
    (output / "model_data.cpp").write_text(as_code(lite))
    summary = {
        "bytes": len(lite),
        "parameters": model.count_params(),
        "mean error on validation trips, in °C": {
            f"{minutes} minutes": round(float(error), 4)
            for minutes, error in zip(MINUTES, errors, strict=True)
        },
    }
    print(json.dumps(summary, indent=2, ensure_ascii=False))


if __name__ == "__main__":
    main(Path(sys.argv[1]), Path(sys.argv[2]))
