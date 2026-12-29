#pragma once
#include <QString>
#include <array>
struct SDL_Gamepad;

// The first game controller that is plugged in. Buttons and axes have the
// order that browsers and TurboWarp use.
class Gamepad {
public:
  enum Button { A, B, X, Y, LeftBumper, RightBumper, LeftTrigger, RightTrigger, Back, Start,
                LeftStick, RightStick, Up, Down, Left, Right, ButtonEnd };
  ~Gamepad();
  void poll();
  bool connected() const { return pad; }
  QString name() const;
  std::array<bool, ButtonEnd> buttons{};
  std::array<double, 4> axes{}; // left x and y, right x and y; down is positive

private:
  SDL_Gamepad *pad = nullptr;
  bool tried = false, ready = false;
};
