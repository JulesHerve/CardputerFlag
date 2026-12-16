// What the app needs from the machine it runs on: the Cardputer, or the computer's simulator.
#pragma once
#include <stdint.h>

#include <string>
#include <vector>

namespace fh {

struct LocalTime {
  int year = 2026, month = 1, day = 1, hour = 0, minute = 0;
};

enum class Beep { Key, Correct, Wrong, Done };

enum class Key { None, Char, Up, Down, Left, Right, Ok, Back, Del, Tab };
struct KeyEvent {
  Key key = Key::None;
  char ch = 0;  // the character printed on the key, for Char
};

class Canvas;

struct Platform {
  virtual ~Platform() = default;

  // The SD card's /fh folder.
  virtual bool sdRead(const std::string& path, uint32_t offset, void* into, uint32_t length) = 0;
  /** Writes a file, or adds to its end. */
  virtual bool sdWrite(const std::string& path, const std::string& data, bool append = false) = 0;

  // Progress and settings, on the device's own flash.
  virtual std::string load(const std::string& name) = 0;
  virtual bool save(const std::string& name, const std::string& data) = 0;
  virtual void remove(const std::string& name) = 0;

  virtual int64_t now() = 0;  // milliseconds since 1970 (UTC)
  virtual uint32_t ticks() = 0;  // milliseconds since start
  virtual bool clockSet() = 0;
  virtual LocalTime localTime(int64_t ms) = 0;
  virtual void setClock(const LocalTime& local) = 0;
  virtual void setTimeZone(const std::string& posix) = 0;

  /** Rows [top, top + count) of the 320 x 240 picture, RGB565. A picture comes as a few of
   *  these, top first, and the next one reuses the memory. */
  virtual void present(const uint16_t* rows, int top, int count) = 0;
  /** Rows of the Cardputer's own 240 x 135 screen: the left part of rows 320 wide. */
  virtual void presentSmall(const uint16_t* rows, int top, int count) = 0;
  virtual void smallPower(bool on) = 0;
  virtual void beep(Beep kind) = 0;
  virtual void brightness(int level) = 0;  // 0-255
  virtual int battery() = 0;  // percent, or -1 if unknown

  // Wi-Fi is only used to set the clock. The password is kept by the device, not on the card.
  virtual std::vector<std::string> wifiScan() = 0;
  virtual bool wifiSync(const std::string& ssid, const std::string& password) = 0;
  virtual std::string wifiNetwork() = 0;  // the saved one, or ""
};

}  // namespace fh
