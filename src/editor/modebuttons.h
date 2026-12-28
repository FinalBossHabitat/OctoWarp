#pragma once
#include "ui/ui.h"

// How much of the window is shown, in four steps.
class ModeButtons : public QWidget {
public:
  ModeButtons(int columns, std::function<void()> picked);
  void follow(); // marks the mode of now, if it is one of them

private:
  std::array<QPushButton *, 4> buttons;
};
