#include "cold_chain/screens.hpp"

#include <cstdio>
#include <cstdlib>

namespace cold_chain {
namespace {

using Text = char[24];

constexpr int kMargin = 4;

// The largest letters that fit, up to `scale`.
void Banner(Picture& picture, const char* text) {
    picture.Fill(0, 0, Picture::kWidth, 33, true);
    const int scale = Picture::TextWidth(text, 3) <= Picture::kWidth - 2 * kMargin ? 3 : 2;
    picture.Text((Picture::kWidth - Picture::TextWidth(text, scale)) / 2, scale == 3 ? 6 : 10, scale,
                 text, false);
}

// One of the three lines at the bottom.
void BottomLine(Picture& picture, int line, const char* text) {
    picture.Text(kMargin / 2, 84 + 20 * line, 2, text);
}

const char* NameOf(Profile profile) {
    switch (profile) {
        case Profile::kCold:
            return "COLD STORAGE";
        case Profile::kRedCells:
            return "RED CELLS";
        case Profile::kPlatelets:
            return "PLATELETS";
    }
    return "";
}

void PrintLimits(Text& out, const char* before, const Limits& limits) {
    std::snprintf(out, sizeof(out), "%s%d TO %d", before, limits.low / 100, limits.high / 100);
}

}  // namespace

void DrawReading(Picture& picture, const ReadingFacts& facts) {
    Banner(picture, facts.banner);
    Text text = "--.-";
    if (facts.load.status == SensorStatus::kOk) {
        const int tenths = (std::abs(facts.load.centi_celsius) + 5) / 10;
        std::snprintf(text, sizeof(text), "%s%d.%d",
                      facts.load.centi_celsius < 0 && tenths > 0 ? "-" : "", tenths / 10,
                      tenths % 10);
    }
    picture.Text(kMargin, 41, 5, text);
    picture.Text(Picture::kWidth - 14, 41, 2, "C");

    if (facts.trip == nullptr) {
        return;
    }
    PrintLimits(text, "LIMIT ", facts.trip->limits);
    BottomLine(picture, 0, text);
    if (facts.not_sent == 0) {
        BottomLine(picture, 1, "ALL SENT");
    } else {
        std::snprintf(text, sizeof(text), "%lu NOT SENT", static_cast<unsigned long>(facts.not_sent));
        BottomLine(picture, 1, text);
    }
    if (facts.stored != LogStatus::kOk) {
        BottomLine(picture, 2, facts.stored == LogStatus::kFull ? "MEMORY FULL" : "NOT STORED");
    } else if (facts.lid_is_open) {
        BottomLine(picture, 2, "LID OPEN");
    } else if (!facts.is_paired) {
        BottomLine(picture, 2, "NOT PAIRED");
    } else if (!facts.clock_is_set) {
        BottomLine(picture, 2, "CLOCK NOT SET");
    } else if (facts.forecast_is_off) {
        BottomLine(picture, 2, "NO FORECAST");
    } else {
        std::snprintf(text, sizeof(text), "TRIP %lu",
                      static_cast<unsigned long>(facts.trip->number));
        BottomLine(picture, 2, text);
    }
}

void DrawChoice(Picture& picture, Profile choice, bool start_failed) {
    Banner(picture, start_failed ? "TRY AGAIN" : "LIMITS?");
    Limits limits;
    FindLimits(choice, limits);
    Text text;
    PrintLimits(text, "", limits);
    picture.Text(kMargin, 42, 3, text);
    picture.Text(kMargin, 70, 2, NameOf(choice));
    BottomLine(picture, 1, "PRESS: NEXT");
    BottomLine(picture, 2, "HOLD: START");
}

void DrawLoss(Picture& picture, const std::uint32_t* count) {
    Banner(picture, "NOT SENT");
    Text text;
    if (count == nullptr) {
        std::snprintf(text, sizeof(text), "OLD READINGS");
    } else {
        std::snprintf(text, sizeof(text), "%lu READINGS", static_cast<unsigned long>(*count));
    }
    picture.Text(kMargin, 44, 2, text);
    picture.Text(kMargin, 64, 2, "WILL BE LOST");
    BottomLine(picture, 1, "PRESS: BACK");
    BottomLine(picture, 2, "HOLD: ERASE");
}

}  // namespace cold_chain
