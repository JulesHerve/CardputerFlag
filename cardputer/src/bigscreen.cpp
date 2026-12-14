#include "bigscreen.h"

#include <M5GFX.h>
#include <lgfx/v1/panel/Panel_LCD.hpp>

#include "app.h"

namespace bigscreen {
namespace {

constexpr int kSck = 40, kMosi = 14, kMiso = 39;  // the card's bus; MISO is the card's alone
constexpr int kCs = 5, kReset = 3, kDc = 6, kLed = 4;

static_assert(fh::kWidth == 320 && fh::kHeight == 240, "the app draws at the screen's own size");

// M5GFX has no driver for the ILI9341, only its ILI9342 sibling.
struct Panel_ILI9341 : lgfx::Panel_LCD {
  Panel_ILI9341() {
    _cfg.memory_width = _cfg.panel_width = 240;
    _cfg.memory_height = _cfg.panel_height = 320;
  }

 protected:
  const uint8_t* getInitCommands(uint8_t listno) const override {
    // Command, argument count, arguments. 0xFF 0xFF ends the list.
    static constexpr uint8_t list[] = {
        0xEF, 3, 0x03, 0x80, 0x02,
        0xCF, 3, 0x00, 0xC1, 0x30,
        0xED, 4, 0x64, 0x03, 0x12, 0x81,
        0xE8, 3, 0x85, 0x00, 0x78,
        0xCB, 5, 0x39, 0x2C, 0x00, 0x34, 0x02,
        0xF7, 1, 0x20,
        0xEA, 2, 0x00, 0x00,
        0xC0, 1, 0x23,
        0xC1, 1, 0x10,
        0xC5, 2, 0x3E, 0x28,
        0xC7, 1, 0x86,
        0xB1, 2, 0x00, 0x18,
        0xB6, 3, 0x08, 0x82, 0x27,
        0xF2, 1, 0x00,
        0x26, 1, 0x01,
        0xE0, 15, 0x0F, 0x31, 0x2B, 0x0C, 0x0E, 0x08, 0x4E, 0xF1, 0x37, 0x07, 0x10, 0x03, 0x0E, 0x09, 0x00,
        0xE1, 15, 0x00, 0x0E, 0x14, 0x03, 0x11, 0x07, 0x31, 0xC1, 0x48, 0x08, 0x0F, 0x0C, 0x31, 0x36, 0x0F,
        0x11, 0 + CMD_INIT_DELAY, 120,  // leave sleep
        0x29, 0,                        // display on
        0xFF, 0xFF,
    };
    return listno == 0 ? list : nullptr;
  }
};

class Screen : public lgfx::LGFX_Device {
 public:
  Screen() {
    auto bus = bus_.config();
    bus.spi_host = SPI2_HOST;  // Arduino's SPI, which the card uses
    bus.spi_mode = 0;
    bus.freq_write = 40000000;  // lower this if long wires give a speckled picture
    bus.spi_3wire = false;
    bus.use_lock = true;
    bus.dma_channel = SPI_DMA_CH_AUTO;
    bus.pin_sclk = kSck;
    bus.pin_mosi = kMosi;
    bus.pin_miso = kMiso;
    bus.pin_dc = kDc;
    bus_.config(bus);
    panel_.setBus(&bus_);

    auto panel = panel_.config();
    panel.pin_cs = kCs;
    panel.pin_rst = kReset;
    panel.pin_busy = -1;
    panel.offset_rotation = 4;  // the module is not mirrored like the ILI9342
    panel.readable = false;
    panel.invert = false;
    panel.rgb_order = false;
    panel.bus_shared = true;
    panel_.config(panel);

    auto light = light_.config();
    light.pin_bl = kLed;
    light.invert = false;
    light.freq = 12000;
    light.pwm_channel = 6;  // the small screen's backlight has 7
    light_.config(light);
    panel_.setLight(&light_);

    setPanel(&panel_);
  }

 private:
  lgfx::Bus_SPI bus_;
  Panel_ILI9341 panel_;
  lgfx::Light_PWM light_;
};

Screen screen;

}  // namespace

void begin() {
  screen.init();
  screen.setRotation(3);  // landscape; 1 turns the picture the other way up
  screen.fillScreen(0);
  screen.setBrightness(100);
}

void show(const uint16_t* rows, int top, int count) {
  screen.startWrite();
  screen.pushImage(0, top, fh::kWidth, count, reinterpret_cast<const lgfx::rgb565_t*>(rows));
  screen.endWrite();  // waits, so the card can have the bus back
}

void brightness(int level) { screen.setBrightness(level); }

}  // namespace bigscreen
