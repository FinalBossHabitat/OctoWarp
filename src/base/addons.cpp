#include "base/addons.h"
#include "base/lang.h"
#include <QFile>
#include <QHash>
#include <QJsonDocument>
#include <QSettings>
#include <functional>

const QVector<AddonInfo> &addonList() {
  static const QVector<AddonInfo> list = {
      {"find-bar", "Find bar", "Finds blocks, costumes and sounds by name.", {}},
      {"middle-click-popup", "Insert blocks by name", "Middle-click the script area or press Ctrl+Space, then type part of a block.", {{"popup_scale", "Block size", "", 20, 100}}},
      {"jump-to-def", "Jump to block definition", "Middle-click a custom block to go to its definition.", {}},
      {"script-list", "Script list", "Lists the scripts of the sprite beside the script area and jumps to them.", {{"side", "Position", "right=Right|left=Left"}}},
      {"script-areas", "Script areas", "Shows a tinted area behind every script.", {{"notes", "Show comments above their script"}}},
      {"block-folding", "Folding blocks", "Arrows hide the blocks below a hat or inside of another block.", {}},
      {"editor-devtools", "Developer tools", "Extra script area commands.", {{"enablePasteBlocksAtMouse", "Paste blocks at the mouse"}}},
      {"reorder-custom-inputs", "Reorder custom block inputs", "Adds arrows to the Make a Block window.", {{"InsertInputsAfter", "Add new inputs after the selected one"}}},
      {"editor-searchable-dropdowns", "Searchable menus", "Adds a search field to long block menus.", {}},
      {"data-category-tweaks-v2", "Variable category tweaks", "Changes how variables and lists are arranged.", {{"separateListCategory", "Separate list category"}, {"separateLocalVariables", "Separate variables of this sprite"}, {"moveReportersDown", "Put blocks above the variable list"}}},
      {"block-switching", "Block switching", "Right-click a block to change it into a similar one.", {{"noop", "Show the current block too"}}},
      {"block-cherry-picking", "Drag single blocks", "Hold Ctrl to drag one block out of a script.", {{"invertDrag", "Swap: Ctrl drags the whole stack"}}},
      {"block-duplicate", "Duplicate by dragging", "Hold Alt to drag a copy of a script.", {}},
      {"tables", "Tables", "Adds blocks for values in rows and columns.", {}},
      {"swap-local-global", "Change variable scope", "Right-click a variable or list to move it between this sprite and all sprites.", {}},
      {"rename-broadcasts", "Rename messages", "Adds a rename command to message menus.", {}},
      {"editor-comment-previews", "Comment previews", "Shows comments when the mouse rests on them.", {{"hover-view", "On collapsed comments"}, {"hover-view-block", "On blocks with a comment"}, {"hover-view-procedure", "On custom blocks, from their definition"}}},
      {"block-count", "Block count", "Shows how many blocks the project has.", {}},
      {"variable-manager", "Variable manager", "Adds a tab with every variable and list.", {}},
      {"hide-new-variables", "Hide new variables", "New variables and lists do not appear on the stage.", {}},
      {"folders", "Folders", "Groups sprites, costumes and sounds. A name such as animals//cat puts cat in animals.", {}},
      {"move-to-top-bottom", "Move to top or bottom", "Adds two commands to the costume and sound menus.", {}},
      {"backpack", "Backpack", "Keeps scripts, costumes, sounds and sprites for other projects, below the script area.", {}},
      {"sound-buttons", "Choose sound editor buttons", "Only the chosen buttons are shown. Turn this off to show all of them.", {{"undo", "Undo and redo"}, {"clipboard", "Copy and paste"}, {"new", "As new"}, {"delete", "Delete"}, {"trim", "Trim"}, {"volume", "Louder and softer"}, {"speed", "Faster and slower"}, {"mute", "Mute"}, {"fade", "Fade in and out"}, {"reverse", "Reverse"}, {"effects", "Robot and echo"}}},
      {"expanded-backpack", "Expanded backpack", "Shows more of the backpack at once.", {{"rows", "Rows", "", 1, 4}, {"upscale", "Larger previews"}}},
      {"drag-drop", "Drop files", "Drop files on the window to add them.", {}},
      {"editor-compact", "Compact window", "Smaller bars, and buttons without names.", {}},
      {"editor-stage-left", "Stage on the left", "Puts the stage on the left side of the window.", {}},
      {"window-buttons", "Choose window buttons", "Only the chosen buttons are shown. Turn this off to show all of them.", {{"advanced", "Advanced"}, {"help", "Help"}, {"speed", "Speed and frames"}, {"full", "Full screen"}}},
      {"pause", "Pause button", "Adds a pause button next to the green flag.", {}},
      {"mute-project", "Mute button", "Ctrl-click the green flag to mute the project.", {}},
      {"vol-slider", "Volume slider", "Adds a volume slider that appears when the mouse is on the speaker.", {{"defVol", "Starting volume", "", 0, 100}, {"always", "Always show"}}},
      {"clones", "Clone counter", "Shows the number of clones next to the stop button.", {{"showicononly", "Show only an icon and the number"}}},
      {"fps", "Frame counter", "Shows next to the stop button how many pictures the project draws in a second.", {}},
      {"mouse-pos", "Mouse position", "Shows next to the stop button where the mouse is.", {}},
      {"disable-stage-drag-select", "Keep sprites in place", "Sprites cannot be dragged on the stage in the editor.", {{"drag_while_stopped", "Allow it while the project is stopped"}}},
      {"paint-layout", "Costume editor layout", "Puts the parts of the costume editor where you like them.", {{"tools", "Drawing tools", "left=Left|right=Right|top=Top"}, {"panel", "Layers", "right=Right|left=Left"}, {"list", "Costume list", "left=Left|right=Right"}}},
      {"paint-tools", "Choose drawing tools", "Only the chosen tools are shown. Turn this off to show all of them.", {{"reshape", "Reshape"}, {"brush", "Brush"}, {"eraser", "Eraser"}, {"pen", "Outline Pen"}, {"fill", "Fill"}, {"text", "Text"}, {"line", "Line"}, {"circle", "Circle"}, {"rect", "Rectangle"}, {"polygon", "Polygon and star"}}},
      {"paint-buttons", "Choose costume editor buttons", "Only the chosen buttons are shown. Turn this off to show all of them.", {{"undo", "Undo and redo"}, {"group", "Group and ungroup"}, {"order", "Forward, backward, front and back"}, {"window", "Big window"}, {"clipboard", "Copy, cut and paste"}, {"delete", "Delete"}, {"flip", "Flip"}, {"convert", "Convert to bitmap or vector"}, {"page", "Canvas color"}, {"zoom", "Zoom"}, {"optimize", "Optimize"}, {"resize", "Resize"}, {"recolor", "Colors"}, {"font", "Fonts"}, {"widths", "Widths"}, {"outline", "Lines to shapes"}, {"textshape", "Text to shapes"}, {"blend", "Blending"}, {"layers", "Layers"}, {"combine", "Combine shapes and center"}, {"snap", "Snapping"}, {"onion", "Onion skinning"}}},
      {"color-picker", "Hex colors", "Adds a hex field to the color picker.", {}},
      {"pick-colors-from-stage", "Pick colors from the stage", "Adds an eyedropper to the costume editor.", {}},
      {"onion-skinning", "Onion skinning", "Shows neighboring costumes behind the drawing.", {{"default", "On from the start"}, {"previous", "Previous costumes", "", 0, 10}, {"next", "Next costumes", "", 0, 10}, {"opacity", "Opacity", "", 0, 100}, {"opacityStep", "Fade per costume", "", 0, 100}, {"layering", "Position", "front=In front|behind=Behind"}, {"mode", "Look", "merge=Original colors|tint=Tinted"}}},
      {"paint-snap", "Snapping", "Aligns shapes with the page and with each other while dragging.", {{"enable-default", "On from the start"}, {"threshold", "Distance", "", 1, 50}, {"pageCenter", "Page center"}, {"pageAxes", "Page center lines"}, {"pageEdges", "Page edges"}, {"objectEdges", "Edges of shapes"}, {"objectCenters", "Centers of shapes"}, {"boxCenter", "From the center of the selection"}}},
      {"paint-skew", "Skewing", "Hold Ctrl and drag an edge handle to skew the selection.", {}},
      {"bitmap-copy", "Copy images", "Copied bitmap selections can be pasted in other programs.", {}},
      {"disable-paste-offset", "Paste in place", "Pastes shapes exactly where they were copied.", {}},
      {"search-sprites", "Search lists", "Adds a search field above the sprites, costumes, backdrops and sounds when there are 8 or more.", {}},
      {"remove-sprite-confirm", "Ask before deleting sprites", "Asks whether a sprite should really be deleted.", {}},
      {"2d-color-picker", "Color square", "Pick a color on a square instead of with two sliders. Hold Shift to change only one of the two values.", {}},
      {"editor-number-arrow-keys", "Change numbers with the arrow keys", "Press the up or down key in a field with a number.", {{"regular", "Arrow key", "none=Nothing|hundredth=0.01|tenth=0.1|one=1|ten=10"}, {"shift", "With Shift", "none=Nothing|hundredth=0.01|tenth=0.1|one=1|ten=10"}, {"alt", "With Alt", "none=Nothing|hundredth=0.01|tenth=0.1|one=1|ten=10"}}},
      {"gamepad", "Gamepad", "Play projects with a gamepad. The button in the menu bar chooses what its buttons press.", {{"hide", "Hide the button while no gamepad is connected"}}},
      {"mediarecorder", "Record a video", "Adds a button to the menu bar that films the stage, with its sound.", {}},
      {"blocks2image", "Save blocks as a picture", "Right-click a script or the script area to save it as a picture.", {}},
      {"editor-stepping", "Outline running blocks", "Shows which block every script is at.", {}},
      {"mp3-sounds", "Save edited sounds as MP3", "Edited sounds take less space. Turn this off to keep them as WAV.", {}},
  };
  return list;
}
static const Korean texts{
    {"Search lists", "목록에서 찾기"},
    {"Adds a search field above the sprites, costumes, backdrops and sounds when there are 8 or more.", "스프라이트, 모양, 배경, 소리가 8개 이상이면 목록 위에 검색창을 추가합니다."},
    {"Ask before deleting sprites", "스프라이트를 삭제하기 전에 묻기"},
    {"Asks whether a sprite should really be deleted.", "스프라이트를 정말 삭제할지 물어봅니다."},
    {"Color square", "사각형에서 색 고르기"},
    {"Pick a color on a square instead of with two sliders. Hold Shift to change only one of the two values.", "슬라이더 두 개 대신 사각형에서 색을 고릅니다. Shift를 누르면 한 값만 바뀝니다."},
    {"Change numbers with the arrow keys", "화살표 키로 숫자 바꾸기"},
    {"Press the up or down key in a field with a number.", "숫자 칸에서 위쪽이나 아래쪽 화살표 키를 누릅니다."},
    {"Arrow key", "화살표 키만"},
    {"With Shift", "Shift와 함께"},
    {"With Alt", "Alt와 함께"},
    {"Nothing", "없음"},
    {"Gamepad", "게임패드"},
    {"Play projects with a gamepad. The button in the menu bar chooses what its buttons press.", "게임패드로 프로젝트를 플레이합니다. 메뉴 막대의 버튼에서 각 버튼이 누를 키를 고릅니다."},
    {"Hide the button while no gamepad is connected", "게임패드가 연결되지 않았으면 버튼 숨기기"},
    {"Record a video", "동영상 녹화"},
    {"Adds a button to the menu bar that films the stage, with its sound.", "무대를 소리와 함께 녹화하는 버튼을 메뉴 막대에 추가합니다."},
    {"Save blocks as a picture", "블록을 그림으로 저장"},
    {"Right-click a script or the script area to save it as a picture.", "스크립트나 스크립트 영역을 오른쪽 클릭해 그림으로 저장합니다."},
    {"Outline running blocks", "실행 중인 블록 표시"},
    {"Shows which block every script is at.", "스크립트마다 지금 실행 중인 블록에 테두리를 보여줍니다."},
    {"Script list", "스크립트 목록"},
    {"Lists the scripts of the sprite beside the script area and jumps to them.", "스크립트 영역 옆에 스프라이트의 스크립트를 모아 보여주고, 누르면 그곳으로 이동합니다."},
    {"Adds blocks for values in rows and columns.", "값을 행과 열로 저장하는 테이블 블록을 추가합니다."},
    {"Script areas", "스크립트 구역 표시"},
    {"Shows a tinted area behind every script.", "스크립트마다 뒤에 반투명 사각형을 보여줍니다."},
    {"Show comments above their script", "연결된 메모를 스크립트 위에 표시"},
    {"Folding blocks", "블록 접기"},
    {"Arrows hide the blocks below a hat or inside of another block.", "화살표를 눌러 모자 블록 아래나 감싸는 블록 안의 블록을 접습니다."},
    {"Costume editor layout", "모양 편집기 배치"},
    {"Puts the parts of the costume editor where you like them.", "모양 편집기의 도구와 목록을 원하는 자리에 놓습니다."},
    {"Drawing tools", "그리기 도구"},
    {"Costume list", "모양 목록"},
    {"Left", "왼쪽"},
    {"Right", "오른쪽"},
    {"Top", "위쪽"},
    {"Choose drawing tools", "그리기 도구 고르기"},
    {"Only the chosen tools are shown. Turn this off to show all of them.", "고른 도구만 보여줍니다. 끄면 모두 보여줍니다."},
    {"Choose costume editor buttons", "모양 편집기 버튼 고르기"},
    {"Only the chosen buttons are shown. Turn this off to show all of them.", "고른 버튼만 보여줍니다. 끄면 모두 보여줍니다."},
    {"Keeps scripts, costumes, sounds and sprites for other projects, below the script area.", "다른 프로젝트에서도 쓸 스크립트, 모양, 소리, 스프라이트를 화면 아래에 모아 둡니다."},
    {"Choose sound editor buttons", "소리 편집기 버튼 고르기"},
    {"Copy and paste", "복사와 붙여넣기"},
    {"Louder and softer", "크게와 작게"},
    {"Combine shapes and center", "도형 합치기와 가운데로"},
    {"Faster and slower", "빠르게와 느리게"},
    {"Fade in and out", "점점 크게와 점점 작게"},
    {"Robot and echo", "로봇과 울림"},
    {"Compact window", "컴팩트 화면"},
    {"Smaller bars, and buttons without names.", "위쪽 막대를 줄이고 버튼을 이름 없이 작게 보여줍니다."},
    {"Stage on the left", "무대를 왼쪽에 놓기"},
    {"Puts the stage on the left side of the window.", "무대와 스프라이트 목록을 창 왼쪽에 놓습니다."},
    {"Choose window buttons", "창 버튼 고르기"},
    {"Full screen", "전체 화면"},
    {"Speed and frames", "배속과 프레임"},
    {"Undo and redo", "되돌리기와 다시 실행"},
    {"Group and ungroup", "그룹과 그룹 해제"},
    {"Forward, backward, front and back", "앞뒤 순서 바꾸기"},
    {"Copy, cut and paste", "복사, 잘라내기, 붙여넣기"},
    {"Flip", "뒤집기"},
    {"Convert to bitmap or vector", "비트맵/벡터로 바꾸기"},
    {"Zoom", "확대와 축소"},
    {"Find bar", "찾기 막대"},
    {"Finds blocks, costumes and sounds by name.", "블록, 모양, 소리를 이름으로 찾습니다."},
    {"Insert blocks by name", "이름으로 블록 넣기"},
    {"Middle-click the script area or press Ctrl+Space, then type part of a block.", "스크립트 영역을 휠 클릭하거나 Ctrl+Space를 누르고 블록 이름을 입력합니다."},
    {"Block size", "블록 크기"},
    {"Jump to block definition", "블록 정의로 이동"},
    {"Middle-click a custom block to go to its definition.", "나만의 블록을 휠 클릭하면 정의로 이동합니다."},
    {"Developer tools", "개발자 도구"},
    {"Extra script area commands.", "스크립트 영역에 명령을 추가합니다."},
    {"Paste blocks at the mouse", "마우스 위치에 블록 붙여넣기"},
    {"Reorder custom block inputs", "나만의 블록 입력값 순서 바꾸기"},
    {"Adds arrows to the Make a Block window.", "블록 만들기 창에 이동 화살표를 추가합니다."},
    {"Add new inputs after the selected one", "선택한 입력값 뒤에 새 입력값 추가"},
    {"Searchable menus", "메뉴 검색"},
    {"Adds a search field to long block menus.", "긴 블록 메뉴에 검색창을 추가합니다."},
    {"Variable category tweaks", "변수 카테고리 개선"},
    {"Changes how variables and lists are arranged.", "변수와 리스트의 배치를 바꿉니다."},
    {"Separate list category", "리스트 카테고리 분리"},
    {"Separate variables of this sprite", "이 스프라이트의 변수 분리"},
    {"Put blocks above the variable list", "변수 목록 위에 블록 놓기"},
    {"Block switching", "블록 전환"},
    {"Right-click a block to change it into a similar one.", "블록을 마우스 오른쪽 버튼으로 눌러 비슷한 블록으로 바꿉니다."},
    {"Show the current block too", "현재 블록도 표시"},
    {"Drag single blocks", "블록 하나만 끌기"},
    {"Hold Ctrl to drag one block out of a script.", "Ctrl을 누른 채 끌면 블록 하나만 빼냅니다."},
    {"Swap: Ctrl drags the whole stack", "반대로: Ctrl을 누르면 전체 끌기"},
    {"Duplicate by dragging", "끌어서 복사하기"},
    {"Hold Alt to drag a copy of a script.", "Alt를 누른 채 끌면 스크립트를 복사합니다."},
    {"Change variable scope", "변수 범위 바꾸기"},
    {"Right-click a variable or list to move it between this sprite and all sprites.", "변수나 리스트를 오른쪽 클릭해 전용/전역을 바꿉니다."},
    {"Rename messages", "메시지 이름 바꾸기"},
    {"Adds a rename command to message menus.", "메시지 메뉴에 이름 바꾸기를 추가합니다."},
    {"Comment previews", "메모 미리보기"},
    {"Shows comments when the mouse rests on them.", "마우스를 올리면 메모 내용을 보여줍니다."},
    {"On collapsed comments", "접힌 메모"},
    {"On blocks with a comment", "메모가 있는 블록"},
    {"On custom blocks, from their definition", "나만의 블록(정의의 메모)"},
    {"Block count", "블록 개수"},
    {"Shows how many blocks the project has.", "프로젝트의 블록 개수를 표시합니다."},
    {"Variable manager", "변수 관리자"},
    {"Adds a tab with every variable and list.", "모든 변수와 리스트를 보는 탭을 추가합니다."},
    {"Hide new variables", "새 변수 숨기기"},
    {"New variables and lists do not appear on the stage.", "새로 만든 변수와 리스트를 무대에 표시하지 않습니다."},
    {"Folders", "폴더"},
    {"Groups sprites, costumes and sounds. A name such as animals//cat puts cat in animals.", "스프라이트, 모양, 소리를 폴더로 묶습니다. 이름이 동물//고양이면 동물 폴더에 들어갑니다."},
    {"Move to top or bottom", "맨 위/맨 아래로 이동"},
    {"Adds two commands to the costume and sound menus.", "모양과 소리 메뉴에 두 명령을 추가합니다."},
    {"Expanded backpack", "넓은 개인 저장소"},
    {"Shows more of the backpack at once.", "개인 저장소를 한 번에 더 많이 보여줍니다."},
    {"Larger previews", "미리보기 확대"},
    {"Drop files", "파일 끌어다 놓기"},
    {"Drop files on the window to add them.", "창에 파일을 끌어다 놓아 추가합니다."},
    {"Pause button", "일시 정지 버튼"},
    {"Adds a pause button next to the green flag.", "초록 깃발 옆에 일시 정지 버튼을 추가합니다."},
    {"Mute button", "음소거"},
    {"Ctrl-click the green flag to mute the project.", "Ctrl을 누른 채 초록 깃발을 누르면 음소거합니다."},
    {"Volume slider", "음량 슬라이더"},
    {"Adds a volume slider that appears when the mouse is on the speaker.", "초록 깃발 옆에 음량 슬라이더를 추가합니다."},
    {"Starting volume", "시작 음량"},
    {"Always show", "항상 표시"},
    {"Clone counter", "복제본 수"},
    {"Shows the number of clones next to the stop button.", "정지 버튼 옆에 복제본 수를 표시합니다."},
    {"Show only an icon and the number", "아이콘과 숫자만 표시"},
    {"Frame counter", "FPS (초당 화면 수)"},
    {"Shows next to the stop button how many pictures the project draws in a second.", "1초에 화면을 몇 번 그리는지 정지 버튼 옆에 표시합니다."},
    {"Mouse position", "마우스 위치"},
    {"Shows next to the stop button where the mouse is.", "무대에서 마우스가 있는 좌표를 정지 버튼 옆에 표시합니다."},
    {"Keep sprites in place", "무대에서 끌기 막기"},
    {"Sprites cannot be dragged on the stage in the editor.", "편집 중 무대에서 스프라이트를 끌 수 없게 합니다."},
    {"Allow it while the project is stopped", "프로젝트가 멈춰 있으면 허용"},
    {"Hex colors", "색상 코드 입력"},
    {"Adds a hex field to the color picker.", "색 선택기에 색상 코드 입력칸을 추가합니다."},
    {"Pick colors from the stage", "무대에서 색 고르기"},
    {"Adds an eyedropper to the costume editor.", "모양 편집기에 스포이트를 추가합니다."},
    {"Onion skinning", "어니언 스킨"},
    {"Shows neighboring costumes behind the drawing.", "앞뒤 모양을 그림에 겹쳐 보여줍니다."},
    {"On from the start", "처음부터 켜기"},
    {"Previous costumes", "이전 모양 수"},
    {"Next costumes", "다음 모양 수"},
    {"Opacity", "불투명도"},
    {"Fade per costume", "모양마다 흐려지는 정도"},
    {"Position", "위치"},
    {"Look", "표시 방식"},
    {"Snapping", "맞춤 안내선"},
    {"Aligns shapes with the page and with each other while dragging.", "도형을 끌 때 페이지와 다른 도형에 맞춥니다."},
    {"Distance", "거리"},
    {"Page center", "페이지 중심"},
    {"Page center lines", "페이지 중심선"},
    {"Page edges", "페이지 가장자리"},
    {"Edges of shapes", "도형 가장자리"},
    {"Centers of shapes", "도형 중심"},
    {"From the center of the selection", "선택 영역의 중심 기준"},
    {"Skewing", "기울이기"},
    {"Hold Ctrl and drag an edge handle to skew the selection.", "Ctrl을 누른 채 가장자리 손잡이를 끌어 기울입니다."},
    {"Copy images", "이미지 복사"},
    {"Copied bitmap selections can be pasted in other programs.", "복사한 비트맵을 다른 프로그램에 붙여넣을 수 있습니다."},
    {"Paste in place", "제자리에 붙여넣기"},
    {"Pastes shapes exactly where they were copied.", "복사한 자리에 그대로 붙여넣습니다."},
    {"In front", "앞"},
    {"Behind", "뒤"},
    {"Original colors", "원래 색"},
    {"Tinted", "색 입히기"},
    {"Save edited sounds as MP3", "편집한 소리를 MP3로 저장"},
    {"Edited sounds take less space. Turn this off to keep them as WAV.", "편집한 소리의 용량을 줄입니다. 끄면 WAV로 저장합니다."},
};

static QJsonObject defaults() {
  QFile f(":/addons.json");
  auto all = f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
  // Tools of OctoWarp itself, which settings files from elsewhere do not list.
  auto addons = all["addons"].toObject();
  for (auto id : {"mp3-sounds", "script-list", "script-areas", "block-folding", "paint-layout", "paint-tools", "paint-buttons", "sound-buttons", "window-buttons", "backpack", "tables"})
    if (!addons.contains(id)) {
      // Everything is shown, and in the place that is named first.
      QJsonObject values;
      for (auto &a : addonList())
        if (QLatin1String(a.id) == QLatin1String(id))
          for (auto &s : a.settings)
            values[s.key] = *s.choices ? QJsonValue(QString(s.choices).section('=', 0, 0)) : QJsonValue(true);
      addons[id] = QJsonObject{{"enabled", QLatin1String(id) != QLatin1String("backpack")}, {"settings", values}};
    }
  all["addons"] = addons;
  all["revision"] = 2;
  return all;
}
QJsonObject savedAddons(const QByteArray &json) {
  auto all = defaults();
  auto addons = all["addons"].toObject();
  auto file = QJsonDocument::fromJson(json).object();
  auto saved = file["addons"].toObject();
  // Settings from before these existed say "off" for them, which nobody chose.
  const int revision = file["revision"].toInt();
  const bool compact = saved["window-mode"].toObject()["settings"].toObject()["mode"].toInt(-1) == 0;
  if (!saved.isEmpty() && revision < 1)
    for (auto id : {"search-sprites", "2d-color-picker", "editor-number-arrow-keys", "gamepad", "mediarecorder", "blocks2image", "remove-sprite-confirm"}) {
      auto a = saved[id].toObject();
      if (a.isEmpty())
        a = addons[id].toObject();
      a["enabled"] = !compact;
      saved[id] = a;
    }
  if (revision < 2 && saved.contains("gamepad")) { // its button now waits for a gamepad
    auto a = saved["gamepad"].toObject();
    auto settings = a["settings"].toObject();
    settings["hide"] = true;
    a["settings"] = settings;
    saved["gamepad"] = a;
  }
  for (auto it = saved.begin(); it != saved.end(); ++it)
    addons[it.key()] = *it;
  all["addons"] = addons;
  return all;
}
static QJsonObject &state() {
  static QJsonObject s = savedAddons(QSettings("OctoWarp", "OctoWarp").value("addons").toByteArray());
  return s;
}
static void store() {
  QSettings("OctoWarp", "OctoWarp").setValue("addons", QJsonDocument(state()).toJson(QJsonDocument::Compact));
}
static void change(const QString &id, const std::function<void(QJsonObject &)> &fn) {
  auto all = state()["addons"].toObject();
  auto a = all[id].toObject();
  fn(a);
  all[id] = a;
  state()["addons"] = all;
  store();
}
bool addonOn(const QString &id) { return state()["addons"][id]["enabled"].toBool(); }
QJsonValue addonValue(const QString &id, const QString &s) { return state()["addons"][id]["settings"][s]; }
bool addonFlag(const QString &id, const QString &s) { return addonOn(id) && addonValue(id, s).toBool(); }
void setAddonOn(const QString &id, bool on) {
  change(id, [&](QJsonObject &a) { a["enabled"] = on; });
}
void setAddonValue(const QString &id, const QString &name, const QJsonValue &v) {
  change(id, [&](QJsonObject &a) {
    auto s = a["settings"].toObject();
    s[name] = v;
    a["settings"] = s;
  });
}
QJsonObject addonSettings() { return state(); }
bool importAddons(const QJsonObject &file) {
  if (!file["addons"].isObject())
    return false;
  auto all = state()["addons"].toObject(), next = file["addons"].toObject();
  for (auto it = next.begin(); it != next.end(); ++it)
    all[it.key()] = *it;
  state()["addons"] = all;
  store();
  return true;
}
static int chosenMode() { return addonValue("window-mode", "mode").toInt(-1); }
void resetAddons() {
  int mode = chosenMode();
  state() = defaults();
  store();
  if (mode >= 0)
    setWindowMode(mode);
}

// ---------------------------------------------------------------- pieces of the window

static const char *stageLeft = "editor-stage-left";
static const AddonSetting *settingOf(const QString &piece) {
  for (auto &a : addonList())
    if (piece.section('/', 0, 0) == a.id)
      for (auto &s : a.settings)
        if (piece.section('/', 1) == s.key)
          return &s;
  return nullptr;
}
static QJsonObject addonDefault(const QString &id) { return defaults()["addons"].toObject()[id].toObject(); }
bool &arranging() {
  static bool on = false;
  return on;
}
bool pieceOn(const QString &piece) {
  auto id = piece.section('/', 0, 0), key = piece.section('/', 1);
  return key.isEmpty() ? addonOn(id) : !addonOn(id) || addonValue(id, key).toBool(true);
}
// An addon that was off showed everything, and that is where choosing starts.
static void begin(const QString &id) {
  if (!addonOn(id))
    change(id, [&](QJsonObject &a) { a = addonDefault(id); a["enabled"] = true; });
}
void setPiece(const QString &piece, bool on) {
  auto id = piece.section('/', 0, 0), key = piece.section('/', 1);
  if (key.isEmpty()) {
    setAddonOn(id, on);
    return;
  }
  begin(id);
  setAddonValue(id, key, on);
}
QString pieceName(const QString &piece) {
  if (piece == stageLeft)
    return T("Stage");
  if (auto s = settingOf(piece); s && !piece.startsWith("script-list"))
    return T(s->label);
  for (auto &a : addonList())
    if (piece.section('/', 0, 0) == a.id)
      return T(a.name);
  return piece;
}
QStringList piecePlaces(const QString &piece) {
  if (piece == stageLeft)
    return {"right", "left"};
  QStringList out;
  if (auto s = settingOf(piece))
    for (auto &c : QString(s->choices).split('|', Qt::SkipEmptyParts))
      out << c.section('=', 0, 0);
  return out;
}
QString piecePlace(const QString &piece) {
  if (piece == stageLeft)
    return addonOn(piece) ? "left" : "right";
  auto id = piece.section('/', 0, 0);
  auto now = addonOn(id) ? addonValue(id, piece.section('/', 1)).toString() : QString();
  return now.isEmpty() ? piecePlaces(piece).value(0) : now;
}
void setPiecePlace(const QString &piece, const QString &place) {
  if (piece == stageLeft) {
    setAddonOn(piece, place == "left");
    return;
  }
  begin(piece.section('/', 0, 0));
  setAddonValue(piece.section('/', 0, 0), piece.section('/', 1), place);
}
void resetPieces() {
  for (auto id : {"paint-layout", "paint-tools", "paint-buttons", "sound-buttons", "window-buttons", "script-list", "backpack", stageLeft, "find-bar",
                  "variable-manager", "block-count", "pause", "mute-project", "vol-slider", "editor-compact", "fps", "clones", "mouse-pos", "piece-order", "search-sprites", "mediarecorder", "gamepad"})
    change(id, [&](QJsonObject &a) { a = addonDefault(id); });
  if (int mode = chosenMode(); mode >= 0)
    setWindowMode(mode);
}
// The first mode that has something; the later ones do too. The simple mode is
// Scratch, the standard one is TurboWarp with its addons, and the last one adds
// what only OctoWarp has. The backpack is not among them, it is only there for
// those who ask for it.
static const QVector<QPair<QString, int>> &modeParts() {
  static const QVector<QPair<QString, int>> list = {
      {"window-buttons/full", 0}, {"window-buttons/speed", 0}, {"paint-tools/brush", 0}, {"paint-tools/eraser", 0}, {"paint-tools/fill", 0}, {"paint-tools/line", 0},
      {"paint-tools/circle", 0}, {"paint-tools/rect", 0}, {"paint-buttons/undo", 0}, {"sound-buttons/undo", 0}, {"sound-buttons/delete", 0},
      {"sound-buttons/volume", 0},
      // Scratch
      {"window-buttons/help", 1}, {"paint-tools/text", 1}, {"paint-tools/reshape", 1}, {"paint-buttons/group", 1}, {"paint-buttons/order", 1},
      {"paint-buttons/clipboard", 1}, {"paint-buttons/delete", 1}, {"paint-buttons/flip", 1}, {"paint-buttons/convert", 1}, {"paint-buttons/zoom", 1},
      {"sound-buttons/clipboard", 1}, {"sound-buttons/new", 1}, {"sound-buttons/speed", 1}, {"sound-buttons/mute", 1}, {"sound-buttons/fade", 1},
      {"sound-buttons/reverse", 1}, {"sound-buttons/effects", 1},
      // Not in Scratch, but easy and helpful from the start
      {"search-sprites", 1}, {"2d-color-picker", 1}, {"editor-number-arrow-keys", 1}, {"gamepad", 1}, {"mediarecorder", 1}, {"blocks2image", 1},
      {"remove-sprite-confirm", 1},
      // TurboWarp
      {"window-buttons/advanced", 2}, {"find-bar", 2}, {"variable-manager", 2}, {"block-count", 2}, {"pause", 2}, {"mute-project", 2}, {"vol-slider", 2},
      {"fps", 2}, {"clones", 2}, {"mouse-pos", 2}, {"middle-click-popup", 2}, {"jump-to-def", 2}, {"editor-devtools", 2}, {"reorder-custom-inputs", 2},
      {"editor-searchable-dropdowns", 2}, {"data-category-tweaks-v2", 2}, {"block-switching", 2}, {"block-cherry-picking", 2}, {"block-duplicate", 2},
      {"swap-local-global", 2}, {"rename-broadcasts", 2}, {"editor-comment-previews", 2}, {"hide-new-variables", 2}, {"folders", 2},
      {"move-to-top-bottom", 2}, {"drag-drop", 2}, {"disable-stage-drag-select", 2}, {"color-picker", 2}, {"pick-colors-from-stage", 2},
      {"onion-skinning", 2}, {"paint-snap", 2}, {"paint-skew", 2}, {"bitmap-copy", 2}, {"disable-paste-offset", 2}, {"paint-buttons/snap", 2},
      {"paint-buttons/onion", 2},
      // OctoWarp
      {"tables", 3}, {"script-list", 3}, {"script-areas", 3}, {"block-folding", 3}, {"paint-tools/pen", 3}, {"paint-tools/polygon", 3},
      {"paint-buttons/window", 3}, {"paint-buttons/page", 3}, {"paint-buttons/optimize", 3}, {"paint-buttons/resize", 3}, {"paint-buttons/recolor", 3},
      {"paint-buttons/font", 3}, {"paint-buttons/widths", 3}, {"paint-buttons/outline", 3}, {"paint-buttons/textshape", 3}, {"paint-buttons/blend", 3},
      {"paint-buttons/layers", 3}, {"paint-buttons/combine", 3}, {"sound-buttons/trim", 3}};
  return list;
}
int windowMode() {
  for (int mode = 0; mode < 4; ++mode) {
    bool same = addonOn("editor-compact") == !mode;
    for (auto &[piece, from] : modeParts())
      same = same && pieceOn(piece) == (from <= mode);
    if (same)
      return mode;
  }
  return -1;
}
void setWindowMode(int mode) {
  for (auto &[piece, from] : modeParts())
    if (pieceOn(piece) != (from <= mode))
      setPiece(piece, from <= mode);
  setAddonOn("editor-compact", !mode);
  setAddonValue("window-mode", "mode", mode);
}

// ---------------------------------------------------------------- the order of pieces

static QHash<QString, QStringList> &rows() {
  static QHash<QString, QStringList> r;
  return r;
}
QStringList orderRow(const QString &row, const QStringList &usual) {
  QStringList out;
  for (auto &key : addonValue("piece-order", row).toString().split(',', Qt::SkipEmptyParts))
    if (usual.contains(key) && !out.contains(key))
      out << key;
  // What is new stands behind its usual neighbor.
  for (int i = 0; i < usual.size(); ++i)
    if (!out.contains(usual[i]))
      out.insert(i ? out.indexOf(usual[i - 1]) + 1 : 0, usual[i]);
  return rows()[row] = out;
}
void moveInRow(const QString &row, const QString &key, const QString &beside, bool after) {
  auto now = rows().value(row);
  if (key == beside || !now.contains(beside) || !now.removeOne(key))
    return;
  now.insert(now.indexOf(beside) + after, key);
  rows()[row] = now;
  setAddonValue("piece-order", row, now.join(','));
}
