#pragma once

#include <mutex>
#include <string>

// The program outside the emulator that plays the rest of the world. The chip asks, and the bench
// answers, one line at a time over the second serial port:
//
//   boot <reset reason>        ok
//   minute                     <load °C> <air °C> <battery V> <flags>[;<command>]...
//   lcd <bytes>, lcd           ok      a piece of what goes to the display, and its end
//   pins <buzzer><light>       ok
//   send <bytes>               ok      a radio message leaves
//   listen <milliseconds>      <bytes> or -
//   said <text>                ok      the answer to a console command
//
// Flags: l and a: that probe is plugged out. h: the model hangs. o: the lid is open.
// Commands: "press <ms>" holds the button that long; "say <line>" types on the console.
class TestBench {
public:
    TestBench();
    std::string Ask(const std::string& question);

private:
    std::mutex mutex_;
};
