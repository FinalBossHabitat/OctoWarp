#include "editor/editor.h"
#include "project/folder.h"
#include "project/git.h"

// Versions and working together. The project is saved as a folder of text
// files that Git can follow, see project/folder.h and project/merge.h.

static QString scriptName(const QString &start) {
  if (start.startsWith('\n'))
    return T("Custom block \"%1\"").arg(start.mid(1));
  auto spec = findSpec(start);
  if (!spec)
    return start.isEmpty() ? T("Script") : start;
  QStringList words;
  for (auto &p : spec->parts)
    if (p.kind == Part::Label)
      words << p.text;
    else if (p.kind != Part::Icon)
      words << "( )";
  return T("Script \"%1\"").arg(words.join(' '));
}
static QString describe(const MergeConflict &c) {
  static const QHash<QString, const char *> kinds{{"variables", "Variable \"%1\""}, {"lists", "List \"%1\""}, {"tables", "Table \"%1\""},
                                                  {"broadcasts", "Message \"%1\""}, {"costumes", "Costume \"%1\""}, {"sounds", "Sound \"%1\""},
                                                  {"customFonts", "Font \"%1\""}, {"comments", "Comment"}, {"sprite", "Deleted in one version, changed in the other"}};
  auto what = c.kind == "blocks" ? scriptName(c.name) : kinds.contains(c.kind) ? T(kinds[c.kind]) : T("Setting \"%1\"").arg(c.kind);
  if (what.contains("%1"))
    what = what.arg(c.name);
  return (c.sprite.isEmpty() ? T("Project") : c.sprite) + ": " + what;
}
static std::optional<QSet<QString>> askConflicts(QWidget *parent, const QVector<MergeConflict> &conflicts) {
  Modal m(parent, T("Changed by both"), {620, 0});
  auto note = new QLabel(T("You and somebody else changed the same things. Choose which version to keep. Everything else has been combined."));
  note->setWordWrap(true);
  m.body->addWidget(note);
  auto list = new QTreeWidget;
  list->setObjectName("table");
  list->setColumnCount(2);
  list->setHeaderLabels({T("What"), T("Keep")});
  list->setRootIsDecorated(false);
  list->setMinimumHeight(260);
  list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
  list->header()->setStretchLastSection(false);
  QVector<QComboBox *> boxes;
  for (auto &c : conflicts) {
    auto item = new QTreeWidgetItem(list, {describe(c)});
    item->setToolTip(0, describe(c));
    auto box = new QComboBox;
    box->addItems({T("Mine"), T("Theirs")});
    list->setItemWidget(item, 1, box);
    boxes << box;
  }
  m.body->addWidget(list);
  auto row = new QHBoxLayout;
  for (int i = 0; i < 2; ++i) {
    auto b = new QPushButton(i ? T("All theirs") : T("All mine"));
    QObject::connect(b, &QPushButton::clicked, &m, [&boxes, i] {
      for (auto box : boxes)
        box->setCurrentIndex(i);
    });
    row->addWidget(b);
  }
  row->addStretch();
  m.body->addLayout(row);
  m.buttons();
  if (m.exec() != QDialog::Accepted)
    return {};
  QSet<QString> theirs;
  for (int i = 0; i < boxes.size(); ++i)
    if (boxes[i]->currentIndex())
      theirs << conflicts[i].key;
  return theirs;
}

QString Editor::projectFolder() const {
  return isProjectFolder(project.path) ? QFileInfo(project.path).absolutePath() : QString();
}
void Editor::startVersions() {
  auto parent = QFileDialog::getExistingDirectory(this, T("Where should the project folder go?"));
  if (parent.isEmpty())
    return;
  static const QRegularExpression odd("[^\\w -]", QRegularExpression::UseUnicodePropertiesOption);
  auto folder = parent + "/" + title->text().replace(odd, "_").trimmed();
  if (QFileInfo::exists(folder) && !QDir(folder).isEmpty())
    return warn(T("Versions and working together"), T("The folder \"%1\" already exists.").arg(folder));
  if (!saveTo(folder + "/project.json"))
    return;
  try {
    Git git(folder);
    git.start();
    if (!askGitName(git))
      return;
    git.save(T("First version"));
  } catch (QString error) {
    warn(T("Versions and working together"), error);
  }
}
void Editor::joinProject() {
  if (!discard())
    return;
  auto address = askText(this, T("Join a project"), T("Address of the Git repository:")).trimmed();
  if (address.isEmpty())
    return;
  auto parent = QFileDialog::getExistingDirectory(this, T("Where should the project folder go?"));
  if (parent.isEmpty())
    return;
  auto name = QFileInfo(address).fileName().remove(QRegularExpression("\\.git$"));
  auto folder = parent + "/" + (name.isEmpty() ? "project" : name);
  QGuiApplication::setOverrideCursor(Qt::WaitCursor);
  try {
    Git::copy(address, folder);
    QGuiApplication::restoreOverrideCursor();
  } catch (QString error) {
    QGuiApplication::restoreOverrideCursor();
    return warn(T("Join a project"), error);
  }
  if (isProjectFolder(folder))
    openFile(folder + "/project.json");
  else
    warn(T("Join a project"), T("The repository was copied to \"%1\", but it does not contain a project saved by OctoWarp.").arg(folder));
}
// Git writes a name and an address into every version.
bool Editor::askGitName(Git &git) {
  for (auto [key, label] : {std::pair{"user.name", "Your name, shown beside your versions:"}, {"user.email", "Your e-mail address. Everyone with access to the repository can see it:"}}) {
    if (!git.setting(key).isEmpty())
      continue;
    auto text = askText(this, T("Versions and working together"), T(label)).trimmed();
    if (text.isEmpty())
      return false;
    git.setSetting(key, text);
  }
  return true;
}
void Editor::syncProject() {
  Git git(projectFolder());
  auto run = [&](auto fn) {
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    try {
      fn();
      QGuiApplication::restoreOverrideCursor();
      return true;
    } catch (QString error) {
      QGuiApplication::restoreOverrideCursor();
      if (!error.isEmpty())
        warn(T("Could not exchange the changes"), error);
      return false;
    }
  };
  if (git.address().isEmpty()) {
    auto to = askText(this, T("Send and receive"), T("Address of an empty Git repository, for example from GitHub:")).trimmed();
    if (to.isEmpty() || !run([&] { git.setAddress(to); }))
      return;
  }
  if (!askGitName(git) || !saveTo(project.path))
    return;
  auto result = Git::UpToDate;
  bool done = run([&] {
    git.save(T("Changes"));
    result = git.sync([&](const QVector<MergeConflict> &c) {
      QGuiApplication::setOverrideCursor(Qt::ArrowCursor);
      auto answer = askConflicts(this, c);
      QGuiApplication::restoreOverrideCursor();
      return answer;
    });
  });
  // Also after a failure, as the versions may have been combined before it.
  if (!done || result == Git::Received || result == Git::Merged)
    openFile(project.path);
  if (done)
    QMessageBox::information(this, T("Send and receive"),
                             result == Git::UpToDate   ? T("Everything is up to date.")
                             : result == Git::Sent     ? T("Your changes were sent.")
                             : result == Git::Received ? T("The changes of the others are here.")
                                                       : T("Your changes and those of the others were combined and sent."));
}
void Editor::versionsDialog() {
  if (!Git::installed())
    return warn(T("Versions and working together"), T("This needs the program Git. Install it from git-scm.com and start OctoWarp again."));
  auto folder = projectFolder();
  Modal m(this, T("Versions and working together"), {600, 0});
  auto note = new QLabel(folder.isEmpty()
                             ? T("Git keeps every version of a project and lets several people work on it. For this the project is saved as a folder of text files. Changes to different sprites and scripts are combined automatically.")
                             : folder);
  note->setWordWrap(true);
  note->setTextFormat(Qt::PlainText);
  note->setObjectName("hint");
  m.body->addWidget(note);
  auto row = new QHBoxLayout;
  std::function<void()> then; // runs when this window is closed
  auto button = [&](const QString &text, auto fn) {
    auto b = new QPushButton(text);
    connect(b, &QPushButton::clicked, &m, [&, fn] {
      then = fn;
      m.accept();
    });
    row->addWidget(b);
    return b;
  };
  Git git(folder);
  if (folder.isEmpty()) {
    button(T("Start with this project..."), [this] {
      startVersions();
      if (!projectFolder().isEmpty())
        versionsDialog();
    })->setObjectName("primary");
    button(T("Join a project..."), [this] { joinProject(); });
    row->addStretch();
    m.body->addLayout(row);
  } else {
    if (!git.ready())
      try {
        git.start();
      } catch (QString error) {
        return warn(T("Versions and working together"), error);
      }
    auto message = new QLineEdit;
    message->setPlaceholderText(T("What did you change?"));
    message->setAccessibleName(T("What did you change?"));
    m.body->addWidget(message);
    auto list = new QTreeWidget;
    list->setObjectName("table");
    auto keep = new QPushButton(T("Save a version"));
    keep->setObjectName("primary");
    row->addWidget(keep);
    button(T("Send and receive"), [this] { syncProject(); })->setToolTip(git.address());
    row->addStretch();
    m.body->addLayout(row);
    list->setHeaderLabels({T("Version"), T("By"), T("When")});
    list->setRootIsDecorated(false);
    list->setMinimumHeight(280);
    list->header()->setStretchLastSection(false);
    for (int i = 0; i < 3; ++i)
      list->header()->setSectionResizeMode(i, i ? QHeaderView::ResizeToContents : QHeaderView::Stretch);
    m.body->addWidget(list);
    auto fill = [&, list] {
      list->clear();
      for (auto &v : git.versions()) {
        auto i = new QTreeWidgetItem(list, {v.what, v.who, QLocale().toString(v.when, QLocale::ShortFormat)});
        i->setData(0, Qt::UserRole, v.id);
        i->setToolTip(0, v.what);
      }
    };
    fill();
    connect(keep, &QPushButton::clicked, &m, [&, message, fill] {
      if (!askGitName(git) || !saveTo(project.path))
        return;
      try {
        if (!git.save(message->text().trimmed().isEmpty() ? T("Changes") : message->text().trimmed()))
          QMessageBox::information(&m, T("Save a version"), T("Nothing changed since the last version."));
        message->clear();
        fill();
      } catch (QString error) {
        warn(T("Save a version"), error);
      }
    });
    auto back = new QPushButton(T("Load the selected version"));
    m.body->addWidget(back, 0, Qt::AlignLeft);
    connect(back, &QPushButton::clicked, &m, [&, list] {
      auto i = list->currentItem();
      if (!i || !discard())
        return;
      try {
        auto p = git.at(i->data(0, Qt::UserRole).toString());
        p.path = project.path;
        m.reject();
        load(std::move(p), title->text());
        markModified(); // saving makes it the newest version again
      } catch (QString error) {
        warn(T("Could not open the project"), error);
      }
    });
  }
  if (m.exec() == QDialog::Accepted && then)
    then();
}

static const Korean texts{
    {"Versions and working together", "버전 관리와 공동 작업"},
    {"Versions and working together (Git)...", "버전 관리와 공동 작업 (Git)..."},
    {"Custom block \"%1\"", "나만의 블록 \"%1\""},
    {"Script", "스크립트"},
    {"Script \"%1\"", "스크립트 \"%1\""},
    {"Variable \"%1\"", "변수 \"%1\""},
    {"List \"%1\"", "리스트 \"%1\""},
    {"Table \"%1\"", "표 \"%1\""},
    {"Message \"%1\"", "신호 \"%1\""},
    {"Costume \"%1\"", "모양 \"%1\""},
    {"Sound \"%1\"", "소리 \"%1\""},
    {"Font \"%1\"", "글꼴 \"%1\""},
    {"Setting \"%1\"", "설정 \"%1\""},
    {"Deleted in one version, changed in the other", "한쪽은 삭제하고 다른 쪽은 수정함"},
    {"Changed by both", "양쪽에서 바꾼 것"},
    {"You and somebody else changed the same things. Choose which version to keep. Everything else has been combined.", "나와 다른 사람이 같은 것을 바꿨습니다. 어느 쪽을 남길지 고르세요. 나머지는 모두 합쳐졌습니다."},
    {"What", "대상"},
    {"Keep", "남길 것"},
    {"Mine", "내 것"},
    {"Theirs", "상대방 것"},
    {"All mine", "모두 내 것"},
    {"All theirs", "모두 상대방 것"},
    {"Where should the project folder go?", "프로젝트 폴더를 어디에 만들까요?"},
    {"The folder \"%1\" already exists.", "\"%1\" 폴더가 이미 있습니다."},
    {"First version", "첫 버전"},
    {"Changes", "변경 사항"},
    {"Join a project", "프로젝트에 참여"},
    {"Join a project...", "프로젝트에 참여..."},
    {"Address of the Git repository:", "Git 저장소 주소:"},
    {"The repository was copied to \"%1\", but it does not contain a project saved by OctoWarp.", "저장소를 \"%1\"에 복사했지만, OctoWarp가 저장한 프로젝트가 들어 있지 않습니다."},
    {"Your name, shown beside your versions:", "버전 옆에 표시할 이름:"},
    {"Your e-mail address. Everyone with access to the repository can see it:", "이메일 주소. 저장소를 볼 수 있는 모든 사람에게 보입니다:"},
    {"Could not exchange the changes", "변경 사항을 주고받지 못했습니다"},
    {"Send and receive", "보내고 받기"},
    {"Address of an empty Git repository, for example from GitHub:", "비어 있는 Git 저장소 주소 (예: GitHub에서 만든 것):"},
    {"Everything is up to date.", "이미 최신 상태입니다."},
    {"Your changes were sent.", "내 변경 사항을 보냈습니다."},
    {"The changes of the others are here.", "다른 사람의 변경 사항을 받았습니다."},
    {"Your changes and those of the others were combined and sent.", "내 변경 사항과 다른 사람의 변경 사항을 합쳐서 보냈습니다."},
    {"This needs the program Git. Install it from git-scm.com and start OctoWarp again.", "Git 프로그램이 필요합니다. git-scm.com에서 설치한 뒤 OctoWarp를 다시 시작하세요."},
    {"Git keeps every version of a project and lets several people work on it. For this the project is saved as a folder of text files. Changes to different sprites and scripts are combined automatically.", "Git은 프로젝트의 모든 버전을 보관하고 여러 사람이 함께 작업할 수 있게 합니다. 이를 위해 프로젝트를 텍스트 파일 폴더로 저장합니다. 서로 다른 스프라이트와 스크립트를 바꾼 것은 자동으로 합쳐집니다."},
    {"Start with this project...", "이 프로젝트로 시작..."},
    {"What did you change?", "무엇을 바꿨나요?"},
    {"Save a version", "버전 저장"},
    {"Version", "버전"},
    {"By", "만든 사람"},
    {"When", "시각"},
    {"Nothing changed since the last version.", "마지막 버전 이후로 바뀐 것이 없습니다."},
    {"Load the selected version", "선택한 버전 불러오기"},
    {"Scratch projects (*.sb3 project.json)", "스크래치 프로젝트 (*.sb3 project.json)"},
};
