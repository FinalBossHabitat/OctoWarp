#include "runtime/gamepad.h"
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_stdinc.h>

Gamepad::~Gamepad() {
  if (pad)
    SDL_CloseGamepad(pad);
  if (ready)
    SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
}
void Gamepad::poll() {
  if (!tried) {
    tried = true;
    // The window belongs to Qt, so SDL never sees it in front or gets its messages.
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_THREAD, "1");
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
    ready = SDL_InitSubSystem(SDL_INIT_GAMEPAD);
  }
  if (!ready)
    return;
  SDL_UpdateGamepads();
  // Only the state is read, and nobody else empties the queue.
  SDL_FlushEvents(SDL_EVENT_JOYSTICK_AXIS_MOTION, SDL_EVENT_FINGER_DOWN - 1);
  if (pad && !SDL_GamepadConnected(pad)) {
    SDL_CloseGamepad(pad);
    pad = nullptr;
  }
  if (!pad && SDL_HasGamepad()) {
    int count = 0;
    if (auto ids = SDL_GetGamepads(&count)) {
      for (int i = 0; i < count && !pad; ++i)
        pad = SDL_OpenGamepad(ids[i]);
      SDL_free(ids);
    }
  }
  buttons.fill(false);
  axes.fill(0);
  if (!pad)
    return;
  static const std::pair<Button, SDL_GamepadButton> map[] = {
      {A, SDL_GAMEPAD_BUTTON_SOUTH}, {B, SDL_GAMEPAD_BUTTON_EAST}, {X, SDL_GAMEPAD_BUTTON_WEST}, {Y, SDL_GAMEPAD_BUTTON_NORTH},
      {LeftBumper, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER}, {RightBumper, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER},
      {Back, SDL_GAMEPAD_BUTTON_BACK}, {Start, SDL_GAMEPAD_BUTTON_START},
      {LeftStick, SDL_GAMEPAD_BUTTON_LEFT_STICK}, {RightStick, SDL_GAMEPAD_BUTTON_RIGHT_STICK},
      {Up, SDL_GAMEPAD_BUTTON_DPAD_UP}, {Down, SDL_GAMEPAD_BUTTON_DPAD_DOWN},
      {Left, SDL_GAMEPAD_BUTTON_DPAD_LEFT}, {Right, SDL_GAMEPAD_BUTTON_DPAD_RIGHT}};
  for (auto [ours, theirs] : map)
    buttons[ours] = SDL_GetGamepadButton(pad, theirs);
  auto axis = [this](SDL_GamepadAxis a) { return SDL_GetGamepadAxis(pad, a) / 32767.; };
  buttons[LeftTrigger] = axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > .3;
  buttons[RightTrigger] = axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > .3;
  axes = {axis(SDL_GAMEPAD_AXIS_LEFTX), axis(SDL_GAMEPAD_AXIS_LEFTY), axis(SDL_GAMEPAD_AXIS_RIGHTX), axis(SDL_GAMEPAD_AXIS_RIGHTY)};
}
QString Gamepad::name() const { return pad ? QString::fromUtf8(SDL_GetGamepadName(pad)) : QString(); }
