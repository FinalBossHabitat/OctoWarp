# OctoWarp 작업 가이드

OctoWarp는 C++20과 Qt 6.5 이상을 사용하는 데스크톱 프로젝트다.

## 코드 위치

- 앱 진입점과 테스트 명령은 `src/main.cpp`에서 확인한다.
- 편집기와 에셋 입출력은 `src/editor/`, 블록 작업 공간은 `src/blocks/`, 모양 편집은 `src/costumes/`에서 찾는다.
- 프로젝트 저장 형식은 `src/project/`, 실행 로직은 `src/runtime/`, 무대 표시는 `src/stage/`에서 다룬다.

## 작업과 검증

- 시작할 때 `git status --short`로 기존 변경을 확인하고 작업과 무관한 변경은 보존한다.
- 주변 코드의 들여쓰기와 Qt 사용 방식을 따른다. 사용자에게 보이는 문구를 추가할 때는 기존 번역 처리와 `src/editor/settings.cpp`를 확인한다.
- 처음 구성할 때는 README의 의존성을 설치한 뒤 `cmake -S . -B build -G Ninja`를 실행한다. 기존 build 디렉터리가 있으면 해당 생성기를 유지한다.
- `cmake --build build`로 빌드하고 `ctest --test-dir build --output-on-failure`로 Python 통합 테스트를 실행한다.
- UI 동작을 직접 확인할 때는 `./build/octowarp examples/Lagoon.sb3`를 사용한다. 예제 원본에 덮어쓰지 않는다.
- 마무리할 때 `git diff --check`와 변경 파일 목록을 확인하고 검증하지 못한 항목을 알린다.
