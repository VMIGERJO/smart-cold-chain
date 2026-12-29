// Cold chain M7: the display driver against a display that follows the datasheet (CC-10).
#include "cold_chain/sharp_display.hpp"

#include <gtest/gtest.h>

#include "simulated_lcd.hpp"

using namespace cold_chain;

namespace {

class Wires : public DisplayPort {
public:
    bool Send(const std::uint8_t* data, std::size_t size) override {
        if (connected) {
            lcd.Receive(data, size);
        }
        return connected;
    }
    SimulatedLcd lcd;
    bool connected = true;
};

void ExpectSame(const SimulatedLcd& lcd, const Picture& picture) {
    for (int y = 0; y < Picture::kHeight; ++y) {
        for (int x = 0; x < Picture::kWidth; ++x) {
            ASSERT_EQ(lcd.IsBlack(static_cast<std::size_t>(x), static_cast<std::size_t>(y)),
                      picture.IsBlack(x, y))
                << x << ' ' << y;
        }
    }
}

TEST(SharpDisplay, CC10_ShowsThePicture) {
    Wires wires;
    SharpDisplay display(wires);
    Picture picture;
    picture.Fill(0, 0, 3, 5, true);
    picture.Fill(167, 143, 1, 1, true);
    picture.Text(10, 30, 5, "-21.4");
    ASSERT_TRUE(display.Show(picture));
    ExpectSame(wires.lcd, picture);
    EXPECT_TRUE(wires.lcd.Shows("-21.4", 5));
    EXPECT_FALSE(wires.lcd.Shows("-21.5", 5));
}

TEST(SharpDisplay, SendsOnlyTheLinesThatChanged) {
    Wires wires;
    SharpDisplay display(wires);
    Picture picture;
    display.Show(picture);
    EXPECT_EQ(wires.lcd.LinesReceived(), 144U);
    display.Show(picture);
    EXPECT_EQ(wires.lcd.LinesReceived(), 144U);
    picture.Fill(20, 7, 2, 1, true);
    picture.Fill(20, 100, 2, 2, true);
    display.Show(picture);
    EXPECT_EQ(wires.lcd.LinesReceived(), 147U);
    ExpectSame(wires.lcd, picture);
}

TEST(SharpDisplay, SendsEverythingAgainAfterAFault) {
    Wires wires;
    SharpDisplay display(wires);
    Picture picture;
    display.Show(picture);
    picture.Text(0, 0, 3, "TOO WARM");
    wires.connected = false;
    EXPECT_FALSE(display.Show(picture));
    wires.connected = true;
    EXPECT_TRUE(display.Show(picture));
    EXPECT_EQ(wires.lcd.LinesReceived(), 288U);
    ExpectSame(wires.lcd, picture);
}

TEST(SharpDisplay, ChangesTheDirectionOfTheVoltageEverySecond) {
    Wires wires;
    SharpDisplay display(wires);
    display.Show(Picture{});
    const std::size_t before = wires.lcd.DirectionChanges();
    for (int second = 0; second < 10; ++second) {
        display.KeepAlive();
    }
    EXPECT_EQ(wires.lcd.DirectionChanges(), before + 10);
    EXPECT_EQ(wires.lcd.LinesReceived(), 144U);
}

TEST(Picture, LeavesOutWhatFallsOutside) {
    Picture picture;
    picture.Fill(-5, -5, 7, 7, true);
    picture.Fill(166, 142, 90, 90, true);
    picture.Text(160, 140, 5, "88");
    EXPECT_TRUE(picture.IsBlack(1, 1));
    EXPECT_FALSE(picture.IsBlack(2, 2));
    EXPECT_TRUE(picture.IsBlack(167, 143));
}

}  // namespace
