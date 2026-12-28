#pragma once
#include "runtime/vm.h"
#include <QJSEngine>
#include <QThread>
#include <atomic>

// Loads TurboWarp style custom extensions written in JavaScript. They run in
// an engine without file, network or page access.
class JsExtensions : public QObject, public ExtensionHost {
  Q_OBJECT
public:
  explicit JsExtensions(VM &vm);
  ~JsExtensions() override;
  // Returns the extension's id; throws a QString on failure.
  QString load(const QString &source);
  // Tells extensions that they are not in a sandbox. They still run in the
  // engine above; this lets those load that would refuse to.
  void setUnsandboxed(bool on);
  bool has(const QString &op) const override { return methods.contains(op); }
  Value call(Ctx &ctx, const ExtCall &call, Value *args) override;
  void clear();
  QHash<QString, QString> sources;

private:
  struct Method {
    QJSValue self, fn;
    bool hat = false;
  };
  QJSValue toJs(const Value &v);
  Value fromJs(const QJSValue &v);
  QJSValue invoke(const QJSValue &fn, const QJSValue &self,
                  const QJSValueList &args);
  VM &vm;
  std::unique_ptr<QJSEngine> js;
  QHash<QString, Method> methods;
  QThread *guard = nullptr;
  QMutex engineLock;
  std::atomic<bool> quit{false};
  std::atomic<qint64> deadline{0};
};
