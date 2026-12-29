#include "blocks/specs.h"
#include "base/lang.h"

// Korean texts of the interface.
static const Korean texts{
    {"Web", "웹"},
    {"Web downloads", "웹 다운로드"},
    {"Lets projects load files from the web. OctoWarp asks before it contacts a site.", "프로젝트가 웹에서 파일을 불러올 수 있게 합니다. 사이트에 접속하기 전에 먼저 물어봅니다."},
    {"This project wants to load files from the web. Web downloads are turned off.\n\nIf you turn them on, OctoWarp still asks before it contacts a site. You can turn them off again in Advanced Settings.", "이 프로젝트가 웹에서 파일을 불러오려고 합니다. 웹 다운로드는 꺼져 있습니다.\n\n켜더라도 사이트에 접속하기 전에 먼저 물어봅니다. 고급 설정에서 다시 끌 수 있습니다."},
    {"This project wants to download files from this site:", "이 프로젝트가 다음 사이트에서 파일을 내려받으려고 합니다:"},
    {"The site sees your internet address and the file addresses the project asks for. Your answer counts until another project is opened.", "사이트는 사용자의 인터넷 주소와 프로젝트가 요청하는 파일 주소를 알 수 있습니다. 이 선택은 다른 프로젝트를 열 때까지 유지됩니다."},
    {"The connection is not encrypted.", "연결이 암호화되지 않습니다."},
    {"Not now", "나중에"},
    {"Don't allow", "허용 안 함"},
    {"Allow", "허용함"},
    {"Turn on", "켜기"},
    {"Fetch", "가져오기"},
    {"This project contains the custom extension \"%1\". It cannot see your files, and it reaches the web only when you allow it. Load it?", "이 프로젝트에는 사용자 확장 \"%1\"이(가) 있습니다. 사용자의 파일은 볼 수 없고, 웹에는 허용한 경우에만 접속합니다. 불러올까요?"},
    {"width", "너비"},
    {"height", "높이"},
    {"min x", "최소 x"},
    {"min y", "최소 y"},
    {"max x", "최대 x"},
    {"max y", "최대 y"},
    {"dissolve edge", "흩어짐 가장자리"},
    {"gradient dark", "그라데이션 어두운"},
    {"gradient middle", "그라데이션 중간"},
    {"gradient bright", "그라데이션 밝은"},
    {"lighting", "조명"},
    {"rim light", "테두리 빛"},
    {"glow size", "빛남 크기"},
    {"motion blur direction", "움직임 흐림 방향"},
    {"wave frequency", "물결 빈도"},
    {"animation speed", "움직임 속도"},
    {"dissolve grain", "흩어짐 입자 크기"},
    {"spiral", "나선"},
    {"flow speed x", "가로 흐름 속도"},
    {"flow speed y", "세로 흐름 속도"},
    {"fluid scale", "유체 크기"},
    {"hole size", "구멍 크기"},
    {"mask softness", "마스크 부드러움"},
    {"mask tail", "마스크 꼬리"},
    {"brush stroke length", "붓자국 길이"},
    {"gradient steps", "그라데이션 단계"},
    {"light angle", "빛 각도"},
    {"light falloff", "빛 감쇠"},
    {"rim width", "테두리 빛 굵기"},
    {"horizontal", "가로"},
    {"vertical", "세로"},
    {"Object", "객체"},
    {"Array", "배열"},
    {"keys", "키"},
    {"values", "값"},
    {"datas", "데이터"},
    {"font", "글꼴"},
    {"outline color", "윤곽선 색"},
    {"outline width", "윤곽선 굵기"},
    {"alignment", "정렬"},
    {"index", "번호"},
    {"data URI", "데이터 URI"},
    {"format", "형식"},
    {"header", "헤더"},
    {"asset ID", "에셋 ID"},
    {"Switch to", "바꾸기"},
    {"Switch block", "블록 바꾸기"},
    {"Type part of a block", "블록 이름의 일부를 입력하세요"},
    {"Move left", "왼쪽으로 이동"},
    {"Move right", "오른쪽으로 이동"},
    {"Could not save", "저장할 수 없습니다"},
    {"move to top", "맨 위로 이동"},
    {"move to bottom", "맨 아래로 이동"},
    {"%1 blocks", "블록 %1개"},
    {"Clones: %1", "복제본: %1"},
    {"Rename costume", "모양 이름 바꾸기"},
    {"Rename sound", "소리 이름 바꾸기"},
    {"folder", "폴더"},
    {"New folder...", "새 폴더..."},
    {"New Folder", "새 폴더"},
    {"Folder name:", "폴더 이름:"},
    {"Remove from folder", "폴더에서 빼기"},
    {"Used by another sprite", "다른 스프라이트에서 사용 중"},
    {"\"%1\" is used in %2.", "\"%1\"은(는) %2에서 사용 중입니다."},
    {"Change scope", "범위 바꾸기"},
    {"Search variables and lists", "변수와 리스트 찾기"},
    {"Value", "값"},
    {"One item per line", "한 줄에 항목 하나"},
    {"Import addon settings", "애드온 설정 가져오기"},
    {"Settings (*.json)", "설정 (*.json)"},
    {"Could not import the settings", "설정을 가져올 수 없습니다"},
    {"This is not an addon settings file.", "애드온 설정 파일이 아닙니다."},
    {"Export addon settings", "애드온 설정 내보내기"},
    {"Reset", "초기화"},
    {"Done", "완료"},
    {"Convert to this sprite only", "이 스프라이트에서만 사용하도록 바꾸기"},
    {"Convert to all sprites", "모든 스프라이트에서 사용하도록 바꾸기"},
    {"Temporary Variables", "임시 변수"},
    {"Stretch", "늘이기"},
    {"Animated Text", "글자 애니메이션"},
    {"Clipping & Blending", "자르기와 혼합"},
    {"Tint", "색조"},
    {"Sprite VFX", "특수 효과"},
    {"Math", "수학"},
    {"Clones+", "복제본+"},
    {"Local Storage", "저장 공간"},
    {"Text Loader", "글자 불러오기"},
    {"Asset Manager", "에셋 관리"},
    {"Character Layers", "캐릭터 순서"},
    {"type", "타자"},
    {"rainbow", "무지개"},
    {"zoom", "확대"},
    {"shake", "흔들기"},
    {"left", "왼쪽"},
    {"center", "가운데"},
    {"right", "오른쪽"},
    {"smooth", "부드럽게"},
    {"linear", "일정하게"},
    {"additive", "더하기"},
    {"additive with alpha", "더하기(투명도 포함)"},
    {"default", "기본"},
    {"default behind", "뒤에 그리기"},
    {"subtract", "빼기"},
    {"subtract with alpha", "빼기(투명도 포함)"},
    {"multiply", "곱하기"},
    {"invert", "반전"},
    {"mask", "마스크"},
    {"erase", "지우기"},
    {"blur", "흐림"},
    {"motion blur", "움직임 흐림"},
    {"glow", "빛남"},
    {"outline", "윤곽선"},
    {"chromatic aberration", "색 번짐"},
    {"wave", "물결"},
    {"ripple", "파문"},
    {"heat haze", "아지랑이"},
    {"glitch", "글리치"},
    {"scroll x", "가로 스크롤"},
    {"scroll y", "세로 스크롤"},
    {"contrast", "대비"},
    {"posterize", "색 단순화"},
    {"tint", "색조"},
    {"noise", "노이즈"},
    {"dissolve", "흩어짐"},
    {"polar coordinates", "극좌표"},
    {"fluid", "유체"},
    {"gradient map", "그라데이션"},
    {"ring mask", "고리 마스크"},
    {"brush strokes", "붓자국"},
    {"directional lighting", "방향 조명"},
    {"rim lighting", "테두리 조명"},
    {"Use the microphone?", "마이크를 사용할까요?"},
    {"This project uses the loudness of your microphone. The sound stays on this computer.", "이 프로젝트는 마이크 음량을 사용합니다. 소리는 이 컴퓨터를 벗어나지 않습니다."},
    {"Load from your computer", "컴퓨터에서 가져오기"},
    {"Scratch projects (*.sb3)", "스크래치 프로젝트 (*.sb3)"},
    {"Project", "프로젝트"},
    {"Could not open the project", "프로젝트를 열 수 없습니다"},
    {"Could not save the project", "프로젝트를 저장할 수 없습니다"},
    {"Save to your computer", "컴퓨터에 저장하기"},
    {"Replace project", "프로젝트 바꾸기"},
    {"Replace \"%1\"?", "\"%1\" 파일을 바꿀까요?"},
    {"Unsaved changes", "저장하지 않은 변경 사항"},
    {"Save your changes to \"%1\"?", "\"%1\"의 변경 사항을 저장할까요?"},
    {"Switch To Light Mode", "밝은 테마로 전환"},
    {"Switch To Dark Mode", "어두운 테마로 전환"},
    {"Block Colors", "블록 색상"},
    {"Original", "기본"},
    {"High Contrast", "고대비"},
    {"Dark", "어두움"},
    {"Accent", "강조 색"},
    {"Red", "빨강"},
    {"Purple", "보라"},
    {"Blue", "파랑"},
    {"Language", "언어"},
    {"Settings", "설정"},
    {"New", "새로 만들기"},
    {"New window", "새 창"},
    {"Save as...", "다른 이름으로 저장..."},
    {"Restore points", "복원 지점"},
    {"Restore Points", "복원 지점"},
    {"File", "파일"},
    {"Undo", "되돌리기"},
    {"Redo", "다시 실행"},
    {"Change Username", "사용자 이름 바꾸기"},
    {"New username:", "새 사용자 이름:"},
    {"Advanced Settings", "고급 설정"},
    {"Edit", "편집"},
    {"Addons", "애드온"},
    {"Advanced", "고급"},
    {"Project title", "프로젝트 이름"},
    {"Drag blocks from the left into the script area and press the green flag to run them.", "왼쪽의 블록을 스크립트 영역으로 끌어다 놓고 초록 깃발을 눌러 실행하세요."},
    {"Help", "도움말"}, {"Undo and redo", "되돌리기, 다시 실행"}, {"Find in this sprite", "이 스프라이트에서 찾기"}, {"Zoom", "확대/축소"}, {"Ctrl+Wheel", "Ctrl+휠"}, {"Shift+Green flag", "Shift+초록 깃발"},
    {"The project opens without it. Its blocks are kept, but they do nothing.", "이 확장 없이 프로젝트를 엽니다. 확장의 블록은 그대로 남지만 작동하지 않습니다."},
    {"Code", "코드"},
    {"Costumes", "모양"},
    {"Sounds", "소리"},
    {"Backdrops", "배경"},
    {"Find (Ctrl+F)", "찾기 (Ctrl+F)"},
    {"Find", "찾기"},
    {"Copy blocks", "블록 복사"},
    {"Paint", "그리기"},
    {"Upload", "업로드하기"},
    {"Upload Sound", "소리 업로드하기"},
    {"Upload Sprite", "스프라이트 업로드하기"},
    {"Upload Backdrop", "배경 업로드하기"},
    {"Upload Costume", "모양 업로드하기"},
    {"Edit costume", "모양 편집"},
    {"Rename", "이름 바꾸기"},
    {"Reorder", "순서 바꾸기"},
    {"duplicate", "복사"},
    {"export", "내보내기"},
    {"add to backpack", "개인 저장소에 추가"},
    {"delete", "삭제하기"},
    {"Backpack", "개인 저장소"},
    {"Delete this item from your backpack?", "개인 저장소에서 이 항목을 삭제할까요?"},
    {"Go", "시작하기"},
    {"Pause", "일시 정지"},
    {"Resume", "계속하기"},
    {"Stop", "멈추기"},
    {"Mute", "음소거"},
    {"Unmute", "음소거 해제"},
    {"Volume", "음량"},
    {"Turbo Mode", "터보 모드"},
    {"Enter full screen mode", "전체 화면"},
    {"Exit full screen mode", "전체 화면 나가기"},
    {"Drag to resize the stage. Double-click to reset.", "끌어서 무대 크기를 바꿉니다. 두 번 클릭하면 처음 크기로 돌아갑니다."},
    {"Sprite", "스프라이트"},
    {"Sprite name", "스프라이트 이름"},
    {"Rename sprite", "스프라이트 이름 바꾸기"},
    {"x position", "x 좌표"},
    {"y position", "y 좌표"},
    {"Show", "보이기"},
    {"Show sprite", "스프라이트 보이기"},
    {"Hide sprite", "스프라이트 숨기기"},
    {"Size", "크기"},
    {"Direction", "방향"},
    {"Direction and rotation style", "방향과 회전 방식"},
    {"Reorder sprites", "스프라이트 순서 바꾸기"},
    {"Export sprite", "스프라이트 내보내기"},
    {"Sprites (*.sprite3)", "스프라이트 (*.sprite3)"},
    {"Could not export the sprite", "스프라이트를 내보낼 수 없습니다"},
    {"Stage", "무대"},
    {"Turn off Turbo Mode", "터보 모드 끄기"},
    {"Turn on Turbo Mode", "터보 모드 켜기"},
    {"Playback speed", "배속"},
    {"Waits, the timer and sounds change with it.", "기다리기, 타이머, 소리도 함께 바뀝니다."},
    {"Only how smooth it looks. The speed stays the same.", "보이는 부드러움만 바뀌고 속도는 그대로입니다."},
    {"Any other number", "직접 입력"},
    {"Automatic", "자동"},
    {"Steps of the project per second", "프로젝트가 1초에 실행되는 횟수"},
    {"Most projects run faster with more steps. The number beside the stage only makes them smoother.", "늘리면 대부분의 프로젝트가 빨라집니다. 부드럽게만 보려면 무대 위 배속 버튼에서 프레임을 고르세요."},
    {"New message", "새로운 메시지"},
    {"New Message", "새로운 메시지"},
    {"New message name:", "새로운 메시지 이름:"},
    {"New List", "새로운 리스트"},
    {"New Variable", "새로운 변수"},
    {"New list", "새로운 리스트"},
    {"New variable", "새로운 변수"},
    {"New list name:", "새로운 리스트 이름:"},
    {"New variable name:", "새로운 변수 이름:"},
    {"Name", "이름"},
    {"For all sprites", "모든 스프라이트에서 사용"},
    {"For this sprite only", "이 스프라이트에서만 사용"},
    {"Name already in use", "이미 사용 중인 이름입니다"},
    {"\"%1\" already exists.", "\"%1\"은(는) 이미 있습니다."},
    {"Rename List", "리스트 이름 바꾸기"},
    {"Rename Variable", "변수 이름 바꾸기"},
    {"Rename list", "리스트 이름 바꾸기"},
    {"Rename variable", "변수 이름 바꾸기"},
    {"Rename \"%1\" to:", "\"%1\"의 새 이름:"},
    {"Delete", "삭제하기"},
    {"Delete it and its %1 uses?", "사용 중인 블록 %1개와 함께 삭제할까요?"},
    {"Delete variable", "변수 삭제하기"},
    {"Delete list", "리스트 삭제하기"},
    {"Delete the variable \"%1\"", "\"%1\" 변수 삭제하기"},
    {"Delete the list \"%1\"", "\"%1\" 리스트 삭제하기"},
    {"Rename Message", "메시지 이름 바꾸기"},
    {"Rename message", "메시지 이름 바꾸기"},
    {"block name", "블록 이름"},
    {"Make a Block", "블록 만들기"},
    {"Make a Variable", "변수 만들기"},
    {"Make a List", "리스트 만들기"},
    {"Edit Block", "블록 편집하기"},
    {"Remove", "지우기"},
    {"Input name", "입력값 이름"},
    {"Label text", "라벨 내용"},
    {"Add an input\nnumber or text", "입력값 추가하기\n숫자 또는 문자열"},
    {"number or text", "숫자 또는 문자열"},
    {"Add an input\nboolean", "입력값 추가하기\n논리값"},
    {"boolean", "논리값"},
    {"Add a label", "라벨 넣기"},
    {"label text", "라벨"},
    {"Run without screen refresh", "화면 새로고침 없이 실행하기"},
    {"This sprite already has a block with that name.", "이 스프라이트에 같은 이름의 블록이 이미 있습니다."},
    {"Make block", "블록 만들기"},
    {"Edit block", "블록 편집"},
    {"Block in use", "사용 중인 블록"},
    {"To delete a block definition, first remove all uses of the block.", "블록 정의를 삭제하려면 먼저 이 블록을 사용하는 곳을 모두 지우세요."},
    {"Delete block", "블록 삭제"},
    {"No matches in this sprite", "이 스프라이트에서 찾지 못했습니다"},
    {"Add sprite", "스프라이트 추가"},
    {"Delete sprite", "스프라이트 삭제"},
    {"Add costume", "모양 추가"},
    {"Add sound", "소리 추가"},
    {"Delete costume", "모양 삭제"},
    {"Delete sound", "소리 삭제"},
    {"Export", "내보내기"},
    {"Could not export the file", "파일을 내보낼 수 없습니다"},
    {"Search", "검색"},
    {"Sprites and images (*.sprite3 *.svg *.png *.jpg *.jpeg *.bmp *.gif)", "스프라이트와 이미지 (*.sprite3 *.svg *.png *.jpg *.jpeg *.bmp *.gif)"},
    {"Images (*.svg *.png *.jpg *.jpeg *.bmp *.gif)", "이미지 (*.svg *.png *.jpg *.jpeg *.bmp *.gif)"},
    {"Sounds (*.wav *.mp3 *.ogg *.flac)", "소리 (*.wav *.mp3 *.ogg *.flac)"},
    {"The file is too large.", "파일이 너무 큽니다."},
    {"This is not a valid SVG image.", "올바른 SVG 이미지가 아닙니다."},
    {"This image could not be read.", "이미지를 읽을 수 없습니다."},
    {"This sound could not be read.", "소리를 읽을 수 없습니다."},
    {"This kind of file is not supported.", "지원하지 않는 파일 형식입니다."},
    {"Could not add %1", "%1을(를) 추가할 수 없습니다"},
    {"Could not add to the backpack", "개인 저장소에 추가할 수 없습니다"},
    {"Could not use this item", "이 항목을 사용할 수 없습니다"},
    {"A copy of unsaved work is kept on this computer every five minutes. The newest ten are kept.", "저장하지 않은 작업의 사본을 5분마다 이 컴퓨터에 보관합니다. 최근 10개까지 남습니다."},
    {"No restore points yet", "복원 지점이 아직 없습니다"},
    {"Create now", "지금 만들기"},
    {"Load", "불러오기"},
    {"Music", "음악"},
    {"Pen", "펜"},
    {"Text to Speech", "텍스트 음성 변환(TTS)"},
    {"Makey Makey", "메이키 메이키"},
    {"TurboWarp Blocks", "터보워프 블록"},
    {"Custom Extension", "사용자 지정 확장 기능"},
    {"Choose an Extension", "확장 기능 고르기"},
    {"Load a custom extension", "사용자 지정 확장 기능 불러오기"},
    {"JavaScript (*.js)", "자바스크립트 (*.js)"},
    {"Could not load the extension", "확장 기능을 불러올 수 없습니다"},
    {"Load custom extension?", "사용자 지정 확장 기능을 불러올까요?"},
    {"Could not load %1", "%1을(를) 불러올 수 없습니다"},
    {"Extensions not loaded", "불러오지 못한 확장 기능"},
    {"Featured", "주요 설정"},
    {"Frames per second", "초당 프레임 수"},
    {"Interpolation", "프레임 보간"},
    {"Makes movement look smoother without changing project speed.", "프로젝트 속도는 그대로 두고 움직임을 부드럽게 표시합니다."},
    {"High Quality Pen", "고품질 펜"},
    {"Draws pen lines at the resolution of the screen.", "펜 선을 화면 해상도에 맞춰 그립니다."},
    {"Warp Timer", "워프 타이머"},
    {"Stops long loops in blocks that run without screen refresh from freezing the editor.", "화면 새로고침 없이 실행하는 블록의 긴 반복이 편집기를 멈추지 않게 합니다."},
    {"Remove Limits", "제한 해제"},
    {"Infinite Clones", "복제본 무제한"},
    {"Removes the limit of 300 clones.", "복제본 300개 제한을 없앱니다."},
    {"Remove Fencing", "무대 밖 이동 허용"},
    {"Lets sprites move fully off the stage.", "스프라이트가 무대 밖으로 완전히 나갈 수 있게 합니다."},
    {"Remove Miscellaneous Limits", "기타 제한 해제"},
    {"Removes limits on sound effects, pen size and list length.", "소리 효과, 펜 굵기, 리스트 길이의 제한을 없앱니다."},
    {"Danger Zone", "주의가 필요한 설정"},
    {"Custom Stage Size", "무대 크기"},
    {"Stage width", "무대 너비"},
    {"Stage height", "무대 높이"},
    {"Store settings in project", "프로젝트에 설정 저장"},
    {"Saves these settings as a comment on the stage, as TurboWarp does.", "터보워프처럼 무대의 메모에 설정을 저장합니다."},
    {"Store settings", "설정 저장"},
    {"Apply", "적용"},
    {"OK", "확인"},
    {"Cancel", "취소"},
    {"Yes", "예"},
    {"No", "아니요"},
    {"Save", "저장"},
    {"Discard", "저장 안 함"},
    {"Dots in the script area", "스크립트 영역의 점"},
    {"All Around", "회전하기"},
    {"Left/Right", "왼쪽/오른쪽"},
    {"Do not rotate", "회전하지 않기"},
    {"Stage selected: no motion blocks", "선택한 무대: 동작 블록이 없습니다"},
    {"Say something...", "메모를 입력하세요..."},
    {"Delete comment", "메모 삭제"},
    {"Delete blocks", "블록 삭제"},
    {"Add block", "블록 추가"},
    {"Move blocks", "블록 이동"},
    {"Paste blocks", "블록 붙여넣기"},
    {"Edit input", "입력값 편집"},
    {"Edit field", "메뉴 변경"},
    {"Go to definition", "정의로 이동"},
    {"Duplicate", "복사하기"},
    {"Copy", "복사"},
    {"Copy All Below", "아래 블록까지 복사"},
    {"Add Comment", "메모 넣기"},
    {"Save to Backpack", "개인 저장소에 저장"},
    {"Delete %1 Blocks", "블록 %1개 삭제하기"},
    {"Delete Block", "블록 삭제하기"},
    {"Paste", "붙여넣기"},
    {"Delete all %1 blocks?", "블록 %1개를 모두 삭제할까요?"},
    {"Edit comment", "메모 편집"},
    {"Add comment", "메모 추가"},
    {"Add an extension", "확장 기능 추가하기"},
    {"Answer", "대답"},
    {"Submit answer", "대답 보내기"},
    {"Normal readout", "변수값 보기"},
    {"Large readout", "변수값 크게 보기"},
    {"Slider", "슬라이더 사용하기"},
    {"Change slider range", "슬라이더 범위 바꾸기"},
    {"Import", "가져오기"},
    {"Hide", "숨기기"},
    {"Minimum value", "최솟값"},
    {"Maximum value", "최댓값"},
    {"Import list", "리스트 가져오기"},
    {"Export list", "리스트 내보내기"},
    {"Text files (*.txt)", "텍스트 파일 (*.txt)"},
    {"Text files (*.txt *.csv *.tsv);;All files (*)", "텍스트 파일 (*.txt *.csv *.tsv);;모든 파일 (*)"},
    {"(empty)", "(비어 있음)"},
    {"length %1", "길이 %1"},
    {"Add a costume to start drawing.", "모양을 추가해 그리기를 시작하세요."},
    {"Costume", "모양"},
    {"Costume name", "모양 이름"},
    {"Ungroup", "그룹화 해제"},
    {"Forward", "앞으로"},
    {"Backward", "뒤로"},
    {"Front", "맨 앞으로"},
    {"Back", "맨 뒤로"},
    {"Fill", "채우기 색"},
    {"Outline", "윤곽선 색"},
    {"Line width", "선 굵기"},
    {"Flip Horizontal", "좌우 뒤집기"},
    {"Flip Vertical", "상하 뒤집기"},
    {"Select", "선택"},
    {"Reshape", "형태 고치기"},
    {"Brush", "붓"},
    {"Eraser", "지우개"},
    {"Text", "텍스트"},
    {"Line", "선"},
    {"Circle", "원"},
    {"Rectangle", "직사각형"},
    {"Zoom out", "축소"},
    {"Reset zoom", "확대 초기화"},
    {"Zoom in", "확대"},
    {"Convert to Bitmap", "비트맵으로 바꾸기"},
    {"Convert to Vector", "벡터로 바꾸기"},
    {"Type text", "글자 입력"},
    {"Sans Serif", "Sans Serif"},
    {"This sprite has no sounds yet.", "이 스프라이트에는 아직 소리가 없습니다."},
    {"Sound", "소리"},
    {"Sound name", "소리 이름"},
    {"Undo sound edit", "소리 편집 되돌리기"},
    {"Redo sound edit", "소리 편집 다시 실행"},
    {"Paste sound", "소리 붙여넣기"},
    {"As new", "새 소리로 복사"},
    {"Delete selection", "선택 부분 삭제"},
    {"Trim", "잘라내기"},
    {"Trim sound", "소리 자르기"},
    {"Play", "재생"},
    {"Louder", "크게"},
    {"Softer", "작게"},
    {"%1 seconds   ·   %2 Hz %3   ·   drag over the waveform to select a part", "%1초   ·   %2 Hz %3   ·   파형을 끌어 일부를 선택하세요"},
    {"This sound could not be decoded.", "이 소리를 해독할 수 없습니다."},
    {"No microphone is available.", "사용할 수 있는 마이크가 없습니다."},
    {"mono", "모노"},
    {"stereo", "스테레오"},
    {"Color", "색"},
    {"Saturation", "채도"},
    {"Brightness", "명도"},
    {"Click the stage", "무대를 클릭하세요"},
    {"Eyedropper", "스포이트"},
    {"random position", "무작위 위치"},
    {"mouse-pointer", "마우스 포인터"},
    {"random direction", "무작위 방향"},
    {"edge", "벽"},
    {"myself", "나 자신"},
    {"next backdrop", "다음 배경"},
    {"previous backdrop", "이전 배경"},
    {"random backdrop", "무작위 배경"},
    {"backdrop #", "배경 번호"},
    {"backdrop name", "배경 이름"},
    {"volume", "음량"},
    {"direction", "방향"},
    {"costume #", "모양 번호"},
    {"costume name", "모양 이름"},
    {"size", "크기"},
    {"space", "스페이스"},
    {"up arrow", "위쪽 화살표"},
    {"down arrow", "아래쪽 화살표"},
    {"right arrow", "오른쪽 화살표"},
    {"left arrow", "왼쪽 화살표"},
    {"any", "아무"},
    {"enter", "엔터"},
    {"left-right", "왼쪽-오른쪽"},
    {"don't rotate", "회전하지 않기"},
    {"all around", "회전하기"},
    {"color", "색깔"},
    {"fisheye", "어안 렌즈"},
    {"whirl", "소용돌이"},
    {"pixelate", "픽셀화"},
    {"mosaic", "모자이크"},
    {"brightness", "밝기"},
    {"ghost", "투명도"},
    {"saturation", "채도"},
    {"transparency", "투명도"},
    {"front", "맨 앞쪽"},
    {"back", "맨 뒤쪽"},
    {"forward", "앞으로"},
    {"backward", "뒤로"},
    {"number", "번호"},
    {"name", "이름"},
    {"pitch", "음 높이"},
    {"pan left/right", "음향 위치 왼쪽/오른쪽"},
    {"loudness", "음량"},
    {"timer", "타이머"},
    {"all", "모두"},
    {"this script", "이 스크립트"},
    {"other scripts in sprite", "이 스프라이트에 있는 다른 스크립트"},
    {"draggable", "드래그 할 수 있는"},
    {"not draggable", "드래그 할 수 없는"},
    {"year", "년"},
    {"month", "월"},
    {"date", "일"},
    {"day of week", "요일"},
    {"hour", "시"},
    {"minute", "분"},
    {"second", "초"},
    {"abs", "절댓값"},
    {"floor", "버림"},
    {"ceiling", "올림"},
    {"sqrt", "제곱근"},
    {"define", "정의하기"},
    {"Motion", "동작"},
    {"Looks", "형태"},
    {"Events", "이벤트"},
    {"Control", "제어"},
    {"Sensing", "감지"},
    {"Operators", "연산"},
    {"Variables", "변수"},
    {"Lists", "리스트"},
    {"My Blocks", "나만의 블록"},
};
// Block messages; the parts are named as in the English definitions.
static const char *messages = R"(
motion_movesteps={STEPS} 만큼 움직이기
motion_turnright=@cw 방향으로 {DEGREES} 도 회전하기
motion_turnleft=@ccw 방향으로 {DEGREES} 도 회전하기
motion_goto={TO} (으)로 이동하기
motion_gotoxy=x: {X} y: {Y} (으)로 이동하기
motion_glideto={SECS} 초 동안 {TO} (으)로 이동하기
motion_glidesecstoxy={SECS} 초 동안 x: {X} y: {Y} (으)로 이동하기
motion_pointindirection={DIRECTION} 도 방향 보기
motion_pointtowards={TOWARDS} 쪽 보기
motion_changexby=x 좌표를 {DX} 만큼 바꾸기
motion_setx=x 좌표를 {X} (으)로 정하기
motion_changeyby=y 좌표를 {DY} 만큼 바꾸기
motion_sety=y 좌표를 {Y} (으)로 정하기
motion_ifonedgebounce=벽에 닿으면 튕기기
motion_setrotationstyle=회전 방식을 {STYLE} (으)로 정하기
motion_xposition=x 좌표
motion_yposition=y 좌표
motion_direction=방향
looks_sayforsecs={MESSAGE} 을(를) {SECS} 초 동안 말하기
looks_say={MESSAGE} 말하기
looks_thinkforsecs={MESSAGE} 을(를) {SECS} 초 동안 생각하기
looks_think={MESSAGE} 생각하기
looks_switchcostumeto=모양을 {COSTUME} (으)로 바꾸기
looks_nextcostume=다음 모양으로 바꾸기
looks_switchbackdropto=배경을 {BACKDROP} (으)로 바꾸기
looks_switchbackdroptoandwait=배경을 {BACKDROP} (으)로 바꾸고 기다리기
looks_nextbackdrop=다음 배경으로 바꾸기
looks_changesizeby=크기를 {CHANGE} 만큼 바꾸기
looks_setsizeto=크기를 {SIZE} % 로 정하기
looks_changeeffectby={EFFECT} 효과를 {CHANGE} 만큼 바꾸기
looks_seteffectto={EFFECT} 효과를 {VALUE} (으)로 정하기
looks_cleargraphiceffects=그래픽 효과 지우기
looks_show=보이기
looks_hide=숨기기
looks_gotofrontback={FRONT_BACK} (으)로 순서 바꾸기
looks_goforwardbackwardlayers={FORWARD_BACKWARD} {NUM} 단계 보내기
looks_costumenumbername=모양 {NUMBER_NAME}
looks_backdropnumbername=배경 {NUMBER_NAME}
looks_size=크기
sound_playuntildone={SOUND_MENU} 끝까지 재생하기
sound_play={SOUND_MENU} 재생하기
sound_stopallsounds=모든 소리 끄기
sound_changeeffectby={EFFECT} 효과를 {VALUE} 만큼 바꾸기
sound_seteffectto={EFFECT} 효과를 {VALUE} 로 정하기
sound_cleareffects=소리 효과 지우기
sound_changevolumeby=음량을 {VOLUME} 만큼 바꾸기
sound_setvolumeto=음량을 {VOLUME} % 로 정하기
sound_volume=음량
event_whenflagclicked=@flag 클릭했을 때
event_whenkeypressed={KEY_OPTION} 키를 눌렀을 때
event_whenthisspriteclicked=이 스프라이트를 클릭했을 때
event_whenstageclicked=무대를 클릭했을 때
event_whenbackdropswitchesto=배경이 {BACKDROP} (으)로 바뀌었을 때
event_whengreaterthan={WHENGREATERTHANMENU} > {VALUE} 일 때
event_whenbroadcastreceived={BROADCAST_OPTION} 신호를 받았을 때
event_broadcast={BROADCAST_INPUT} 신호 보내기
event_broadcastandwait={BROADCAST_INPUT} 신호 보내고 기다리기
control_wait={DURATION} 초 기다리기
control_repeat={TIMES} 번 반복하기 {SUBSTACK}
control_forever=무한 반복하기 {SUBSTACK}
control_if=만약 {CONDITION} (이)라면 {SUBSTACK}
control_if_else=만약 {CONDITION} (이)라면 {SUBSTACK} 아니면 {SUBSTACK2}
control_wait_until={CONDITION} 까지 기다리기
control_repeat_until={CONDITION} 까지 반복하기 {SUBSTACK}
control_while={CONDITION} 인 동안 반복하기 {SUBSTACK}
control_stop=멈추기 {STOP_OPTION}
control_start_as_clone=복제되었을 때
control_create_clone_of={CLONE_OPTION} 복제하기
control_delete_this_clone=이 복제본 삭제하기
sensing_touchingobject={TOUCHINGOBJECTMENU} 에 닿았는가?
sensing_touchingcolor={COLOR} 색에 닿았는가?
sensing_coloristouchingcolor={COLOR} 색이 {COLOR2} 색에 닿았는가?
sensing_distanceto={DISTANCETOMENU} 까지의 거리
sensing_askandwait={QUESTION} 라고 묻고 기다리기
sensing_answer=대답
sensing_keypressed={KEY_OPTION} 키를 눌렀는가?
sensing_mousedown=마우스를 클릭했는가?
sensing_mousex=마우스의 x좌표
sensing_mousey=마우스의 y좌표
sensing_setdragmode=드래그 모드를 {DRAG_MODE} 상태로 정하기
sensing_loudness=음량
sensing_timer=타이머
sensing_resettimer=타이머 초기화
sensing_of={OBJECT} 의 {PROPERTY}
sensing_current=현재 {CURRENTMENU}
sensing_dayssince2000=2000년 이후 현재까지 날짜 수
sensing_online=온라인인가?
sensing_username=사용자 이름
operator_random={FROM} 부터 {TO} 사이의 난수
operator_and={OPERAND1} 그리고 {OPERAND2}
operator_or={OPERAND1} 또는 {OPERAND2}
operator_not={OPERAND} 이(가) 아니다
operator_join={STRING1} 와(과) {STRING2} 결합하기
operator_letter_of={STRING} 의 {LETTER} 번째 글자
operator_length={STRING} 의 길이
operator_contains={STRING1} 이(가) {STRING2} 을(를) 포함하는가?
operator_mod={NUM1} 나누기 {NUM2} 의 나머지
operator_round={NUM} 의 반올림
operator_mathop={OPERATOR} ( {NUM} )
data_setvariableto={VARIABLE} 을(를) {VALUE} 로 정하기
data_changevariableby={VARIABLE} 을(를) {VALUE} 만큼 바꾸기
data_showvariable={VARIABLE} 변수 보이기
data_hidevariable={VARIABLE} 변수 숨기기
data_addtolist={ITEM} 을(를) {LIST} 에 추가하기
data_deleteoflist={LIST} 리스트의 {INDEX} 번째 항목 삭제하기
data_deletealloflist={LIST} 의 항목을 모두 삭제하기
data_insertatlist={ITEM} 을(를) {LIST} 리스트의 {INDEX} 번째에 넣기
data_replaceitemoflist={LIST} 리스트의 {INDEX} 번째 항목을 {ITEM} (으)로 바꾸기
data_itemoflist={LIST} 리스트의 {INDEX} 번째 항목
data_itemnumoflist={LIST} 리스트에서 {ITEM} 항목의 위치
data_lengthoflist={LIST} 의 길이
data_listcontainsitem={LIST} 이(가) {ITEM} 을(를) 포함하는가?
data_showlist={LIST} 리스트 보이기
data_hidelist={LIST} 리스트 숨기기
procedures_return={VALUE} 반환하기
pen_clear=모두 지우기
pen_stamp=도장찍기
pen_penDown=펜 내리기
pen_penUp=펜 올리기
pen_setPenColorToColor=펜 색깔을 {COLOR} (으)로 정하기
pen_changePenColorParamBy=펜 {COLOR_PARAM} 을(를) {VALUE} 만큼 바꾸기
pen_setPenColorParamTo=펜 {COLOR_PARAM} 을(를) {VALUE} (으)로 정하기
pen_changePenSizeBy=펜 굵기를 {SIZE} 만큼 바꾸기
pen_setPenSizeTo=펜 굵기를 {SIZE} (으)로 정하기
music_playDrumForBeats={DRUM} 타악기를 {BEATS} 박자로 연주하기
music_restForBeats={BEATS} 박자 쉬기
music_playNoteForBeats={NOTE} 번 음을 {BEATS} 박자로 연주하기
music_setInstrument=악기를 {INSTRUMENT} (으)로 정하기
music_setTempo=빠르기를 {TEMPO} 로 정하기
music_changeTempo=빠르기를 {TEMPO} 만큼 바꾸기
music_getTempo=빠르기
text2speech_speakAndWaitBlock={WORDS} 말하기
text2speech_setVoiceBlock=음성을 {VOICE} 로 정하기
text2speech_setLanguageBlock=언어를 {LANGUAGE} 로 정하기
makeymakey_whenMakeyKeyPressed={KEY} 키를 눌렀을 때
makeymakey_whenCodePressed={SEQUENCE} 를 순서대로 눌렀을 때
tw_getLastKeyPressed=마지막으로 누른 키
tw_getButtonIsDown={MOUSE_BUTTON} 마우스 버튼을 눌렀는가?
)"
// Raw strings have a size limit, so the extensions are a part of their own.
R"(lmsTempVars2_setThreadVariable=스레드 변수 {VAR} 을(를) {STRING} (으)로 정하기
lmsTempVars2_changeThreadVariable=스레드 변수 {VAR} 을(를) {NUM} 만큼 바꾸기
lmsTempVars2_getThreadVariable=스레드 변수 {VAR}
lmsTempVars2_threadVariableExists=스레드 변수 {VAR} 이(가) 있는가?
lmsTempVars2_forEachThreadVariable={VAR} 을(를) 1부터 {NUM} 까지 바꾸며 반복하기 {SUBSTACK}
lmsTempVars2_listThreadVariables=사용 중인 스레드 변수
lmsTempVars2_setRuntimeVariable=런타임 변수 {VAR} 을(를) {STRING} (으)로 정하기
lmsTempVars2_changeRuntimeVariable=런타임 변수 {VAR} 을(를) {NUM} 만큼 바꾸기
lmsTempVars2_getRuntimeVariable=런타임 변수 {VAR}
lmsTempVars2_runtimeVariableExists=런타임 변수 {VAR} 이(가) 있는가?
lmsTempVars2_deleteRuntimeVariable=런타임 변수 {VAR} 삭제하기
lmsTempVars2_deleteAllRuntimeVariables=런타임 변수 모두 삭제하기
lmsTempVars2_listRuntimeVariables=사용 중인 런타임 변수
stretch_setStretch=늘이기를 x: {X} y: {Y} (으)로 정하기
stretch_changeStretch=늘이기를 x: {DX} y: {DY} 만큼 바꾸기
stretch_setStretchX=가로 늘이기를 {X} (으)로 정하기
stretch_setStretchY=세로 늘이기를 {Y} (으)로 정하기
stretch_changeStretchX=가로 늘이기를 {DX} 만큼 바꾸기
stretch_changeStretchY=세로 늘이기를 {DY} 만큼 바꾸기
stretch_getX=가로 늘이기
stretch_getY=세로 늘이기
text_setText={TEXT} 글자 보이기
text_animateTextInput={TEXT} 글자를 {ANIMATE} 효과로 보이기
text_animateText={TEXT} 글자를 {ANIMATE} 효과로 보이기
text_clearText=스프라이트 보이기
text_setFontInput=글꼴을 {FONT} (으)로 정하기
text_setFont=글꼴을 {FONT} (으)로 정하기
text_setColor=글자 색을 {COLOR} (으)로 정하기
text_setWidthInput=너비를 {WIDTH} , 정렬을 {ALIGN} (으)로 정하기
text_setWidth=너비를 {WIDTH} , 정렬을 {ALIGN} (으)로 정하기
text_setOutlineWidth=윤곽선 굵기를 {WIDTH} (으)로 정하기
text_setOutlineColor=윤곽선 색을 {COLOR} (으)로 정하기
text_addLine={TEXT} 줄 추가하기
text_setAlignment=글자를 {ALIGN} 정렬하기
text_setWidthValue=글자 너비를 {WIDTH} (으)로 정하기
text_resetWidth=글자 너비 초기화하기
text_startAnimate={ANIMATE} 효과 시작하기
text_animateUntilDone={ANIMATE} 효과를 끝까지 보이기
text_isAnimating=글자 효과가 재생 중인가?
text_setTypeDelay=타자 간격을 {NUM} 초로 정하기
text_textActive=글자를 보이는 중인가?
text_getDisplayedText=보이는 글자
text_getTextAttribute=글자의 {ATTRIBUTE}
xeltallivclipblend_setClipbox=보이는 영역을 x1: {X1} y1: {Y1} x2: {X2} y2: {Y2} (으)로 정하기
xeltallivclipblend_clearClipbox=보이는 영역 제한 없애기
xeltallivclipblend_getClipbox=보이는 영역의 {PROP}
xeltallivclipblend_setBlend2={BLENDMODE} 혼합 사용하기
xeltallivclipblend_getBlend=혼합 방식
SPtintOnly_tintSprite={TARGET} 의 색조를 {COLOR} (으)로 정하기
spritevfx_setEffect={EFFECT} 특수 효과를 {VALUE} (으)로 정하기
spritevfx_changeEffect={EFFECT} 특수 효과를 {VALUE} 만큼 바꾸기
spritevfx_getEffect={EFFECT} 특수 효과
spritevfx_animateEffect={EFFECT} 특수 효과를 {SECS} 초 동안 {VALUE} (으)로 {EASE} 바꾸기
spritevfx_setColor={COLORTYPE} 색을 {COLOR} (으)로 정하기
spritevfx_getColor={COLORTYPE} 색
spritevfx_setParam=특수 효과 설정 {PARAM} 을(를) {VALUE} (으)로 정하기
spritevfx_getParam=특수 효과 설정 {PARAM}
spritevfx_animateParam=특수 효과 설정 {PARAM} 을(를) {SECS} 초 동안 {VALUE} (으)로 {EASE} 바꾸기
spritevfx_setGradientSource=그라데이션 기준을 {SOURCE} (으)로 정하기
spritevfx_clearEffects=특수 효과 지우기
spritevfx_clearAllEffects=모든 스프라이트의 특수 효과 지우기
spritevfx_isWorking=특수 효과가 작동하는가?
spritevfx_getError=특수 효과 오류
skyhigh173JSON_json_is_valid={json} 이(가) 올바른 JSON인가?
skyhigh173JSON_json_is=JSON {json} 이(가) {types} 인가?
skyhigh173JSON_json_new=새 {json}
skyhigh173JSON_json_get_all={json} 의 모든 {Stype}
skyhigh173JSON_json_has_key={json} 에 {key} 키가 있는가?
skyhigh173JSON_json_has_value={json} 에 {value} 값이 있는가?
skyhigh173JSON_json_minify={json} 줄이기
skyhigh173JSON_json_length={json} 의 길이
skyhigh173JSON_json_get={json} 의 {item} 값
skyhigh173JSON_json_set={json} 의 {item} 을(를) {value} (으)로 정한 값
skyhigh173JSON_json_delete={json} 에서 {item} 을(를) 지운 값
skyhigh173JSON_json_merge={json1} 와(과) {json2} 합치기
skyhigh173JSON_json_array_get=배열 {json} 의 {item} 번째 항목
skyhigh173JSON_json_array_push=배열 {json} 에 {item} 추가하기
skyhigh173JSON_json_array_set=배열 {json} 의 {pos} 번째를 {item} (으)로 바꾸기
skyhigh173JSON_json_array_insert=배열 {json} 의 {pos} 번째에 {item} 넣기
skyhigh173JSON_json_array_delete=배열 {json} 의 {item} 번째 항목 지우기
skyhigh173JSON_json_array_remove_all=배열 {json} 에서 {item} 모두 지우기
skyhigh173JSON_json_array_itemH=배열 {json} 에서 {item} 의 위치
skyhigh173JSON_json_array_reverse=배열 {json} 뒤집기
skyhigh173JSON_json_array_concat=배열 {json} 와(과) {json2} 잇기
skyhigh173JSON_json_vm_getlist={list} 리스트를 배열로
skyhigh173JSON_json_vm_setlist={list} 리스트를 {json} (으)로 정하기
truefantommath_clamp_block={A} 을(를) {B} 와(과) {C} 사이로 제한
truefantommath_scale_block={A} 을(를) {m1} ~ {M1} 범위에서 {m2} ~ {M2} 범위로 변환
truefantommath_trunc2_block={A} 을(를) 소수 {B} 자리까지 버림
truefantommath_trunc_block={A} 의 소수점 버림
truefantommath_is_multiple_of_block={A} 이(가) {B} 의 배수인가?
truefantommath_log_with_base_block=밑이 {B} 인 {A} 의 로그
truefantommath_is_number_block={A} 이(가) 숫자인가?
lmsclonesplus_whenCloneStartsWithVar={INPUTA} 이(가) {INPUTB} 인 상태로 복제되었을 때
lmsclonesplus_createCloneOfMyselfWithVar={INPUTA} 을(를) {INPUTB} (으)로 정한 나 자신 복제하기
lmsclonesplus_createCloneWithVar={INPUTA} 을(를) {INPUTB} (으)로 정한 원본 복제하기
lmsclonesplus_touchingCloneWithVar={INPUTA} 이(가) {INPUTB} 인 복제본에 닿았는가?
lmsclonesplus_touchingMainSprite=원본 스프라이트에 닿았는가?
lmsclonesplus_setVariableOfClone={INPUTC} 이(가) {INPUTD} 인 복제본의 {INPUTA} 을(를) {INPUTB} (으)로 정하기
lmsclonesplus_getVariableOfClone={INPUTB} 이(가) {INPUTC} 인 복제본의 변수 {INPUTA}
lmsclonesplus_setVariableOfMainSprite=원본 스프라이트의 {INPUTA} 을(를) {INPUTB} (으)로 정하기
lmsclonesplus_getVariableOfMainSprite=원본 스프라이트의 변수 {INPUT}
lmsclonesplus_cloneExists={INPUTA} 이(가) {INPUTB} 인 복제본이 있는가?
lmsclonesplus_getThingOfClone={INPUTB} 이(가) {INPUTC} 인 복제본의 {INPUTA}
lmsclonesplus_getThingOfMainSprite=원본 스프라이트의 {INPUT}
lmsclonesplus_stopScriptsInSprite={INPUT} 의 스크립트 멈추기
lmsclonesplus_stopScriptsInClone={INPUTA} 이(가) {INPUTB} 인 복제본의 스크립트 멈추기
lmsclonesplus_stopScriptsInMainSprite=원본 스프라이트의 스크립트 멈추기
lmsclonesplus_deleteClonesInSprite={INPUT} 의 복제본 삭제하기
lmsclonesplus_deleteCloneWithVar={INPUTA} 이(가) {INPUTB} 인 복제본 삭제하기
lmsclonesplus_spriteCloneCount={INPUT} 의 복제본 수
truefantommath_exactly_cont_block={A} 이(가) {B} 을(를) 정확히 포함하는가?
truefantommath_sign_of={A} 의 부호
truefantommath_true_math_op=라디안 {OPERATOR} {NUM}
truefantommath_is_int_block={A} 이(가) 정수인가?
truefantommath_is_float_block={A} 이(가) 소수인가?
truefantommath_is_safe_number_block={A} 이(가) 안전한 정수인가?
table_foreach={TABLE} 의 각 {PART} 에 대해 {VARIABLE} 반복하기 {SUBSTACK}
table_arrange={TABLE} 의 행을 {HOW}
table_swaprows={TABLE} 의 {ROW} 행과 {OTHER} 행 서로 바꾸기
table_replace={TABLE} 의 모든 {VALUE} 을(를) {NEW} (으)로 바꾸기
table_clear={TABLE} 의 항목을 모두 삭제하기
table_copy={FROM} 을(를) {TABLE} (으)로 복사하기
table_count={TABLE} 에 있는 {VALUE} 의 개수
table_header={TABLE} 에서 이름이 {NAME} 인 열
table_lookup={TABLE} 의 {ROW} 행 {NAME}
table_math={TABLE} 의 {COLUMN} 열 {HOW}
table_empty={TABLE} 이(가) 비었는가?
table_columntolist={TABLE} 의 {COLUMN} 열을 {LIST} 에 복사하기
table_listtocolumn={TABLE} 의 {COLUMN} 열을 {LIST} (으)로 정하기
table_set={TABLE} 의 {ROW} 행 {COLUMN} 열을 {VALUE} (으)로 정하기
table_change={TABLE} 의 {ROW} 행 {COLUMN} 열을 {VALUE} 만큼 바꾸기
table_get={TABLE} 의 {ROW} 행 {COLUMN} 열
table_addrow={TABLE} 에 행 추가하기
table_addcolumn={TABLE} 에 열 추가하기
table_insertrow={TABLE} 의 {ROW} 번째에 행 넣기
table_insertcolumn={TABLE} 의 {COLUMN} 번째에 열 넣기
table_deleterow={TABLE} 의 {ROW} 행 삭제하기
table_deletecolumn={TABLE} 의 {COLUMN} 열 삭제하기
table_resize={TABLE} 의 크기를 {ROWS} 행 {COLUMNS} 열로 정하기
table_fill={TABLE} 을(를) {VALUE} (으)로 채우기
table_sort={TABLE} 을(를) {COLUMN} 열 기준 {ORDER} 으로 정렬하기
table_rows={TABLE} 의 행 수
table_columns={TABLE} 의 열 수
table_find={TABLE} 의 {COLUMN} 열에서 {VALUE} 이(가) 있는 행
table_contains={TABLE} 이(가) {VALUE} 을(를) 포함하는가?
table_rowtolist={TABLE} 의 {ROW} 행을 {LIST} 에 복사하기
table_listtorow={TABLE} 의 {ROW} 행을 {LIST} (으)로 정하기
table_text={TABLE} 을(를) {FORMAT} (으)로
table_load={TABLE} 을(를) 글자 {TEXT} (으)로 정하기
table_show={TABLE} 테이블 보이기
table_hide={TABLE} 테이블 숨기기
lmsclonesplus_isClone=복제본인가?
lmsclonesplus_cloneCount=복제본 수
localstorage_setProjectId=저장 공간 이름을 {ID} (으)로 정하기
localstorage_get={KEY} 키의 값
localstorage_set={KEY} 키를 {VALUE} (으)로 정하기
localstorage_remove={KEY} 키 삭제하기
localstorage_getAll=저장된 모든 이름
localstorage_removeAll=저장 공간 비우기
localstorage_keyCount=저장된 키의 수
localstorage_itemOfKey={NUM} 번째 키
fetch_get={URL} 가져오기
textloader_readTextFile={BASE_URL} 의 파일 {FILE_PATH} 에서 글자 읽기
files_download={text} 을(를) {file} (으)로 다운로드하기
textloader_readTextUrl={URL} 에서 글자 읽기
textloader_prefetch=에셋 미리 받기 {BASE_URL} 맵 {MAPS} 음악 {BGM} 보유 {OWNED} 캐릭터 리스트 {LIST} 받은 리스트 {DONE}
AssetsManager_addCostume={URL} 에서 모양 {NAME} 추가하기
AssetsManager_addSound={URL} 에서 소리 {NAME} 추가하기
AssetsManager_addPack=묶음 {PACK} 의 {KIND} 모두 추가하기 이름 {NAMES} 데이터 {URLS}
AssetsManager_renameCostume=모양 {COSTUME} 의 이름을 {NAME} (으)로 바꾸기
AssetsManager_renameSound=소리 {SOUND} 의 이름을 {NAME} (으)로 바꾸기
AssetsManager_deleteCostume=모양 {COSTUME} 삭제하기
AssetsManager_deleteSound=소리 {SOUND} 삭제하기
AssetsManager_getAllSprites=모든 스프라이트
AssetsManager_getAllCostumes=모든 모양
AssetsManager_getAllSounds=모든 소리
AssetsManager_getCostumeAtIndex={INDEX} 번째 모양의 이름
AssetsManager_getSoundAtIndex={INDEX} 번째 소리의 이름
AssetsManager_getCostumeData=모양 {COSTUME} 의 {ATTRIBUTE}
AssetsManager_getSoundData=소리 {SOUND} 의 {ATTRIBUTE}
rngdepth_sort=모든 캐릭터를 y좌표 순서로 정렬하기
rngdepth_join=이 캐릭터를 다른 캐릭터 바로 위에 놓기
rng_tintSprite={TARGET} 의 색조를 {COLOR} (으)로 정하기
rng_readTextFile={BASE_URL} 의 파일 {FILE_PATH} 에서 글자 읽기
rng_readTextUrl={URL} 에서 글자 읽기
rng_prefetch=에셋 미리 받기 {BASE_URL} 맵 {MAPS} 음악 {BGM} 보유 {OWNED} 캐릭터 리스트 {LIST} 받은 리스트 {DONE}
rng_mapSharpen={PREFIX} (으)로 시작하는 모양을 선명하게 그리기
rng_mapExact={PREFIX} (으)로 시작하는 모양을 화면 크기에 맞춰 선명하게 그리기
rng_mapPixels=선명하게 그린 모양의 화소 (백만)
rng_depthSort=모든 캐릭터를 y좌표 순서로 정렬하기
rng_depthJoin=이 캐릭터를 다른 캐릭터 바로 위에 놓기
rng_whenKey={KEY} 키를 눌렀을 때
rng_setFPS=게임 속도는 그대로 두고 1초에 {FPS} 번 그리기
rng_drawOnly=화면을 그릴 때만 이 스크립트 실행하기
rng_getFPS=1초에 그리는 횟수
)";
QString koreanMessage(const QString &op) {
  static const auto all = [] {
    QHash<QString, QString> t;
    for (auto &line : QString::fromUtf8(messages).split('\n', Qt::SkipEmptyParts))
      t[line.section('=', 0, 0)] = line.section('=', 1);
    return t;
  }();
  return all.value(op);
}
