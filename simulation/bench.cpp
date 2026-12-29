// The world around the firmware in the emulator: a simulated cool box, the other end of the radio
// link, someone's finger on the button, and a power cable that can be pulled out.
//
// The gateway side talks over standard input and output, in the same lines that a gateway board
// would use over its USB cable. What the chip does goes to --log, one line for each event, and
// pictures of the display to --pictures. firmware/emulator/main/test_bench.hpp explains the lines
// between the chip and this program.
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>
#include <optional>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include <unistd.h>

#include "cold_chain/record_receiver.hpp"
#include "emulator.hpp"
#include "esp_platform/psa_aes_gcm.hpp"
#include "random_key.hpp"
#include "sha256_host.hpp"
#include "simulated_flash.hpp"
#include "simulated_lcd.hpp"
#include "trip_options.hpp"

using namespace cold_chain;

namespace {

constexpr char kUsage[] =
    "\n    --log FILE [--pictures FOLDER] [--hang MINUTE] [--do MINUTE:COMMANDS]\n"
    "    -- QEMU AND ITS OPTIONS\n"
    "Commands for --do: \"press MILLISECONDS\" and \"say LINE\", with a ; between them.\n";

struct Options {
    TripOptions trip;
    std::string log;
    std::string pictures;
    std::uint32_t hang = 0;
    std::map<std::uint32_t, std::string> commands;
    std::vector<std::string> emulator;
};

Options ReadAll(const std::vector<std::string>& arguments) {
    Options options;
    options.trip.box.load_kg = 1;
    options.trip.box.ice_kg = 0.8;
    std::size_t i = 0;
    for (; i + 1 < arguments.size() && arguments[i] != "--"; i += 2) {
        const std::string& name = arguments[i];
        const std::string& value = arguments[i + 1];
        if (name == "--log") {
            options.log = value;
        } else if (name == "--pictures") {
            options.pictures = value;
        } else if (name == "--hang") {
            options.hang = ReadNumber(value);
        } else if (name == "--do") {
            const std::size_t colon = value.find(':');
            if (colon == std::string::npos) {
                throw std::invalid_argument("not a minute and commands: " + value);
            }
            options.commands[ReadNumber(value.substr(0, colon))] += ";" + value.substr(colon + 1);
        } else if (!options.trip.Read(name, value)) {
            throw std::invalid_argument("unknown option " + name);
        }
    }
    if (options.log.empty() || i + 1 >= arguments.size()) {
        throw std::invalid_argument("--log and a command are needed");
    }
    options.emulator.assign(arguments.begin() + static_cast<std::ptrdiff_t>(i) + 1,
                            arguments.end());
    return options;
}

std::vector<std::uint8_t> FromHex(const std::string& text) {
    std::vector<std::uint8_t> bytes;
    for (std::size_t i = 0; i + 1 < text.size(); i += 2) {
        bytes.push_back(static_cast<std::uint8_t>(std::stoul(text.substr(i, 2), nullptr, 16)));
    }
    return bytes;
}

std::string Hex(const std::uint8_t* bytes, std::size_t size) {
    std::string text;
    for (std::size_t i = 0; i < size; ++i) {
        std::array<char, 3> digits{};
        std::snprintf(digits.data(), digits.size(), "%02x", bytes[i]);
        text += digits.data();
    }
    return text;
}

// The computer's records, but with the time of the simulated trip.
class TripRecords : public HostRecords {
public:
    using HostRecords::HostRecords;
    std::uint32_t UnixSeconds() override { return seconds; }
    std::uint32_t seconds = 0;
};

// The radio of the gateway, and the air.
class GatewayRadio : public Radio, public Clock {
public:
    bool Send(const Message& message) override {
        to_device = message;
        return true;
    }
    bool Receive(Message& message, std::uint32_t) override {
        if (!to_gateway) {
            return false;
        }
        message = *to_gateway;
        to_gateway.reset();
        return true;
    }
    std::uint64_t NowMicros() override { return now; }

    std::optional<Message> to_gateway;
    std::optional<Message> to_device;
    std::uint64_t now = 0;
};

class Bench {
public:
    explicit Bench(const Options& options)
        : options_(options),
          log_(options.log),
          random_(options.trip.seed),
          box_(options.trip.box),
          // Short, because the path of a socket has a maximum length.
          emulator_(options.emulator, "/tmp/cold-chain-" + std::to_string(getpid())) {
        if (!log_) {
            throw std::runtime_error("cannot write " + options.log);
        }
        const RadioKey key = RandomKey();
        if (!keys_.Load() || !keys_.Change(key, true)) {
            throw std::runtime_error("the gateway has no key");
        }
        receiver_.emplace(radio_, keys_, esp_platform::PsaAes256Gcm(), radio_, records_, HostSha256,
                          LoraSettings{});
        // The logger gets the same key over its cable, right after its first measurement.
        options_.commands[1] = ";say key " + Hex(key.data(), key.size()) + options_.commands[1];
    }

    void Run() {
        emulator_.PowerOn();
        while (true) {
            std::istringstream line(emulator_.Receive());
            std::string question;
            line >> question;
            if (question == "minute") {
                if (minute_ == options_.trip.minutes) {
                    return;
                }
                NextMinute();
                emulator_.Send(World());
                continue;
            }
            std::string rest;
            std::getline(line >> std::ws, rest);
            emulator_.Send(Answer(question, rest));
            if (question == "lcd" && cut_soon_) {
                CutPower();
            }
        }
    }

private:
    void NextMinute() {
        ++minute_;
        const TripOptions& trip = options_.trip;
        box_.AdvanceMinute(trip.Air(minute_), During(trip.lid_open, minute_));
        records_.seconds = trip.start + minute_ * 60;
        radio_.now = std::uint64_t{minute_} * 60'000'000;
        cut_soon_ = During(trip.power_off, minute_);
    }

    std::string World() {
        const TripOptions& trip = options_.trip;
        std::string flags = "-";
        if (During(trip.probe_out, minute_)) {
            flags += 'l';
        }
        if (minute_ == options_.hang) {
            flags += 'h';
        }
        if (During(trip.lid_open, minute_)) {
            flags += 'o';
        }
        std::ostringstream out;
        out << box_.Load() << ' ' << trip.Air(minute_) << ' ' << trip.Battery(minute_) << ' '
            << flags;
        const auto commands = options_.commands.find(minute_);
        if (commands != options_.commands.end()) {
            out << commands->second;
        }
        return out.str();
    }

    std::string Answer(const std::string& question, const std::string& rest) {
        if (question == "listen") {
            if (!radio_.to_device) {
                return "-";
            }
            const std::string message = Hex(radio_.to_device->bytes.data(), radio_.to_device->size);
            radio_.to_device.reset();
            return message;
        }
        if (question == "send") {
            Deliver(FromHex(rest));
        } else if (question == "lcd") {
            Draw(rest);
        } else if (question == "boot") {
            drawing_.clear();  // a restart may have come halfway through a picture
            log_ << minute_ << " boot " << rest << std::endl;
        } else if (question == "pins" || question == "said") {
            log_ << minute_ << ' ' << question << ' ' << rest << std::endl;
        } else {
            throw std::runtime_error("the chip says " + question);
        }
        return "ok";
    }

    void Deliver(const std::vector<std::uint8_t>& bytes) {
        radio_.to_device.reset();
        if (During(options_.trip.out_of_reach, minute_)) {
            return;
        }
        Message message;
        message.size = bytes.size();
        std::copy(bytes.begin(), bytes.end(), message.bytes.begin());
        radio_.to_gateway = message;
        receiver_->Listen(0);
    }

    void Draw(const std::string& bytes) {
        if (!bytes.empty()) {
            const std::vector<std::uint8_t> piece = FromHex(bytes);
            drawing_.insert(drawing_.end(), piece.begin(), piece.end());
            return;
        }
        const std::size_t before = lcd_.LinesReceived();
        lcd_.Receive(drawing_.data(), drawing_.size());
        drawing_.clear();
        if (lcd_.LinesReceived() == before) {
            return;  // only the signal that keeps it healthy
        }
        const std::string shows = Text();
        if (shows != shown_) {
            shown_ = shows;
            log_ << minute_ << " shows " << shows << std::endl;
            if (!options_.pictures.empty()) {
                std::array<char, 32> name{};
                std::snprintf(name.data(), name.size(), "/%03u-%02u.pbm", minute_, ++pictures_);
                std::ofstream file(options_.pictures + name.data(), std::ios::binary);
                lcd_.Save(file);
            }
        }
    }

    // What the display says, as far as the tests look for it.
    std::string Text() const {
        std::string found;
        for (const char* text : {"OK", "TOO COLD", "TOO WARM", "COLD SOON", "WARM SOON", "NO MEMORY",
                                 "LIMITS?", "NOT SENT"}) {
            found += lcd_.Shows(text, 3) ? std::string("[") + text + "]" : "";
        }
        for (const char* text : {"NO READING", "CLOCK NOT SET", "NO FORECAST", "ALL SENT",
                                 "LOW BATTERY", "LID OPEN", "NOT PAIRED",
                                 "COLD STORAGE", "RED CELLS", "PLATELETS"}) {
            found += lcd_.Shows(text, 2) ? std::string("[") + text + "]" : "";
        }
        return found;
    }

    // Pulls out the cable a little after the measurement, while the chip stores the record or sends
    // it. When exactly is different every time.
    void CutPower() {
        const auto micros = static_cast<std::uint32_t>(random_() % 30'000);
        std::this_thread::sleep_for(std::chrono::microseconds(micros));
        emulator_.CutPower();
        drawing_.clear();
        log_ << minute_ << " power off" << std::endl;
        while (During(options_.trip.power_off, minute_ + 1)) {
            NextMinute();
        }
        cut_soon_ = false;
        emulator_.PowerOn();
    }

    Options options_;
    std::ofstream log_;
    std::mt19937 random_;
    CoolBox box_;
    Emulator emulator_;
    StandardStreams streams_;
    TripRecords records_{streams_};
    GatewayRadio radio_;
    SimulatedFlash key_flash_{2 * kSectorSize, 1};
    RadioKeys keys_{key_flash_, HostSha256};
    std::optional<RecordReceiver> receiver_;
    SimulatedLcd lcd_;
    std::vector<std::uint8_t> drawing_;
    std::string shown_;
    unsigned pictures_ = 0;
    std::uint32_t minute_ = 0;
    bool cut_soon_ = false;
};

}  // namespace

int main(int count, char** values) {
    try {
        const Options options = ReadAll({values + 1, values + count});
        Bench(options).Run();
        return 0;
    } catch (const std::invalid_argument& error) {
        std::cerr << error.what() << "\ncold_chain_bench " << TripOptions::Usage() << kUsage;
        return 2;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
