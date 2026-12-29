// The logger in an emulated ESP32-S3. The program is the same as on the board, down to the drivers.
// The parts around the chip are simulated, because the emulator has no pins.
#include "cold_chain/logger_app.hpp"
#include "simulated_board.hpp"

extern "C" void app_main() {
    static SimulatedBoard board;
    cold_chain::RunLogger(board);
}
