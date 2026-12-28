#include "base/addons.h"
#include "base/lang.h"
#include <QFile>
#include <QJsonDocument>
#include <QSettings>
#include <functional>

const QVector<AddonInfo> &addonList() {
  static const QVector<AddonInfo> list = {
      {"find-bar", "Find bar", "Finds blocks, costumes and sounds by name.", {}},
      {"middle-click-popup", "Insert blocks by name", "Middle-click the script area or press Ctrl+Space, then type part of a block.", {{"popup_scale", "Block size", "", 20, 100}}},
      {"jump-to-def", "Jump to block definition", "Middle-click a custom block to go to its definition.", {}},
      {"editor-devtools", "Developer tools", "Extra script area commands.", {{"enableCleanUpPlus", "Clean up into columns"}, {"enablePasteBlocksAtMouse", "Paste blocks at the mouse"}}},
      {"reorder-custom-inputs", "Reorder custom block inputs", "Adds arrows to the Make a Block window.", {{"InsertInputsAfter", "Add new inputs after the selected one"}}},
      {"editor-searchable-dropdowns", "Searchable menus", "Adds a search field to long block menus.", {}},
      {"data-category-tweaks-v2", "Variable category tweaks", "Changes how variables and lists are arranged.", {{"separateListCategory", "Separate list category"}, {"separateLocalVariables", "Separate variables of this sprite"}, {"moveReportersDown", "Put blocks above the variable list"}}},
      {"block-switching", "Block switching", "Right-click a block to change it into a similar one.", {{"noop", "Show the current block too"}}},
      {"block-cherry-picking", "Drag single blocks", "Hold Ctrl to drag one block out of a script.", {{"invertDrag", "Swap: Ctrl drags the whole stack"}}},
      {"block-duplicate", "Duplicate by dragging", "Hold Alt to drag a copy of a script.", {}},
      {"swap-local-global", "Change variable scope", "Right-click a variable or list to move it between this sprite and all sprites.", {}},
      {"rename-broadcasts", "Rename messages", "Adds a rename command to message menus.", {}},
      {"editor-comment-previews", "Comment previews", "Shows comments when the mouse rests on them.", {{"hover-view", "On collapsed comments"}, {"hover-view-block", "On blocks with a comment"}, {"hover-view-procedure", "On custom blocks, from their definition"}}},
      {"block-count", "Block count", "Shows how many blocks the project has.", {}},
      {"variable-manager", "Variable manager", "Adds a tab with every variable and list.", {}},
      {"hide-new-variables", "Hide new variables", "New variables and lists do not appear on the stage.", {}},
      {"folders", "Folders", "Groups sprites, costumes and sounds. A name such as animals//cat puts cat in animals.", {}},
      {"move-to-top-bottom", "Move to top or bottom", "Adds two commands to the costume and sound menus.", {}},
      {"expanded-backpack", "Expanded backpack", "Shows more of the backpack at once.", {{"rows", "Rows", "", 1, 4}, {"upscale", "Larger previews"}}},
      {"drag-drop", "Drop files", "Drop files on the window to add them.", {}},
      {"pause", "Pause button", "Adds a pause button next to the green flag.", {}},
      {"mute-project", "Mute button", "Ctrl-click the green flag to mute the project.", {}},
      {"vol-slider", "Volume slider", "Adds a volume slider next to the green flag.", {{"defVol", "Starting volume", "", 0, 100}, {"always", "Always show"}}},
      {"clones", "Clone counter", "Shows the number of clones above the stage.", {{"showicononly", "Show only an icon and the number"}}},
      {"fps", "Frame counter", "Shows how many pictures the project draws in a second.", {}},
      {"mouse-pos", "Mouse position", "Shows where the mouse is on the stage.", {}},
      {"disable-stage-drag-select", "Keep sprites in place", "Sprites cannot be dragged on the stage in the editor.", {{"drag_while_stopped", "Allow it while the project is stopped"}}},
      {"color-picker", "Hex colors", "Adds a hex field to the color picker.", {}},
      {"pick-colors-from-stage", "Pick colors from the stage", "Adds an eyedropper to the costume editor.", {}},
      {"onion-skinning", "Onion skinning", "Shows neighboring costumes behind the drawing.", {{"default", "On from the start"}, {"previous", "Previous costumes", "", 0, 10}, {"next", "Next costumes", "", 0, 10}, {"opacity", "Opacity", "", 0, 100}, {"opacityStep", "Fade per costume", "", 0, 100}, {"layering", "Position", "front=In front|behind=Behind"}, {"mode", "Look", "merge=Original colors|tint=Tinted"}}},
      {"paint-snap", "Snapping", "Aligns shapes with the page and with each other while dragging.", {{"enable-default", "On from the start"}, {"threshold", "Distance", "", 1, 50}, {"pageCenter", "Page center"}, {"pageAxes", "Page center lines"}, {"pageEdges", "Page edges"}, {"objectEdges", "Edges of shapes"}, {"objectCenters", "Centers of shapes"}, {"boxCenter", "From the center of the selection"}}},
      {"paint-skew", "Skewing", "Hold Ctrl and drag an edge handle to skew the selection.", {}},
      {"bitmap-copy", "Copy images", "Copied bitmap selections can be pasted in other programs.", {}},
      {"disable-paste-offset", "Paste in place", "Pastes shapes exactly where they were copied.", {}},
      {"vector-tools", "Vector tools", "Adds a menu of drawing tools to the costume editor: optimizing, resizing, recoloring, tapered lines and more.", {}},
      {"mp3-sounds", "Save edited sounds as MP3", "Edited sounds take less space. Turn this off to keep them as WAV.", {}},
  };
  return list;
}
static const Korean texts{
    {"Find bar", "찾기 막대"},
    {"Finds blocks, costumes and sounds by name.", "블록, 모양, 소리를 이름으로 찾습니다."},
    {"Insert blocks by name", "이름으로 블록 넣기"},
    {"Middle-click the script area or press Ctrl+Space, then type part of a block.", "스크립트 영역을 휠 클릭하거나 Ctrl+Space를 누르고 블록 이름을 입력합니다."},
    {"Block size", "블록 크기"},
    {"Jump to block definition", "블록 정의로 이동"},
    {"Middle-click a custom block to go to its definition.", "나만의 블록을 휠 클릭하면 정의로 이동합니다."},
    {"Developer tools", "개발자 도구"},
    {"Extra script area commands.", "스크립트 영역에 명령을 추가합니다."},
    {"Clean up into columns", "열 맞춰 정리하기"},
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
    {"Adds a volume slider next to the green flag.", "초록 깃발 옆에 음량 슬라이더를 추가합니다."},
    {"Starting volume", "시작 음량"},
    {"Always show", "항상 표시"},
    {"Clone counter", "복제본 수"},
    {"Shows the number of clones above the stage.", "무대 위에 복제본 수를 표시합니다."},
    {"Show only an icon and the number", "아이콘과 숫자만 표시"},
    {"Frame counter", "FPS (초당 화면 수)"},
    {"Shows how many pictures the project draws in a second.", "프로젝트가 1초에 화면을 몇 번 그리는지 표시합니다."},
    {"Mouse position", "마우스 위치"},
    {"Shows where the mouse is on the stage.", "무대에서 마우스가 있는 좌표를 표시합니다."},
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
    {"Adds a menu of drawing tools to the costume editor: optimizing, resizing, recoloring, tapered lines and more.", "모양 편집기에 최적화, 크기 조절, 색 조절, 선 굵기 등의 도구 메뉴를 추가합니다."},
    {"Save edited sounds as MP3", "편집한 소리를 MP3로 저장"},
    {"Edited sounds take less space. Turn this off to keep them as WAV.", "편집한 소리의 용량을 줄입니다. 끄면 WAV로 저장합니다."},
};

static QJsonObject defaults() {
  QFile f(":/addons.json");
  auto all = f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
  // Tools of OctoWarp itself, which settings files from elsewhere do not list.
  auto addons = all["addons"].toObject();
  for (auto id : {"vector-tools", "mp3-sounds"})
    if (!addons.contains(id))
      addons[id] = QJsonObject{{"enabled", true}};
  all["addons"] = addons;
  return all;
}
static QJsonObject &state() {
  static QJsonObject s = [] {
    auto all = defaults();
    auto addons = all["addons"].toObject();
    auto saved = QJsonDocument::fromJson(QSettings("OctoWarp", "OctoWarp").value("addons").toByteArray()).object()["addons"].toObject();
    for (auto it = saved.begin(); it != saved.end(); ++it)
      addons[it.key()] = *it;
    all["addons"] = addons;
    return all;
  }();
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
void resetAddons() {
  state() = defaults();
  store();
}
