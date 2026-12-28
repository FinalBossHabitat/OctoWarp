#include "runtime/extensions.h"
#include "blocks/specs.h"
#include <QJSValueIterator>
#include <QThread>
#include <QTimer>
#include <algorithm>

static const char *prelude = R"JS(
var Scratch = (function () {
  var registered = [];
  var number = function (v) {
    var n = Number(v);
    return isNaN(n) ? 0 : n;
  };
  return {
    ArgumentType: { ANGLE: 'angle', BOOLEAN: 'Boolean', COLOR: 'color',
      NUMBER: 'number', STRING: 'string', MATRIX: 'matrix', NOTE: 'note',
      IMAGE: 'image', COSTUME: 'costume', SOUND: 'sound' },
    BlockType: { BOOLEAN: 'Boolean', BUTTON: 'button', LABEL: 'label',
      COMMAND: 'command', CONDITIONAL: 'conditional', EVENT: 'event',
      HAT: 'hat', LOOP: 'loop', REPORTER: 'reporter', XML: 'xml' },
    TargetType: { SPRITE: 'sprite', STAGE: 'stage' },
    Cast: {
      toNumber: number,
      toString: function (v) { return String(v); },
      toBoolean: function (v) {
        if (typeof v === 'string')
          return !(v === '' || v === '0' || v.toLowerCase() === 'false');
        return Boolean(v);
      },
      compare: function (a, b) {
        var x = Number(a), y = Number(b);
        if (isNaN(x) || isNaN(y) || String(a).trim() === '' || String(b).trim() === '') {
          x = String(a).toLowerCase(); y = String(b).toLowerCase();
          return x < y ? -1 : x > y ? 1 : 0;
        }
        return x - y;
      }
    },
    translate: Object.assign(function (m) {
      return typeof m === 'string' ? m : m.default;
    }, { setup: function () {} }),
    extensions: {
      unsandboxed: false,
      isPenguinMod: false,
      register: function (e) { registered.push(e); }
    },
    canFetch: function () { return Promise.resolve(__web.allowed()); },
    fetch: function (url, options) {
      return new Promise(function (resolve, reject) {
        if (options && options.method && String(options.method).toUpperCase() !== 'GET')
          return reject(new TypeError('Only GET requests are available'));
        __web.get(String(url && url.url || url), function (status, reason, type, text, data) {
          if (!status)
            return reject(new TypeError('Failed to fetch'));
          resolve({
            ok: status >= 200 && status < 300, status: status, statusText: reason, url: String(url),
            headers: { get: function (n) { return String(n).toLowerCase() === 'content-type' ? type : null; } },
            text: function () { return Promise.resolve(text); },
            json: function () { return new Promise(function (ok) { ok(JSON.parse(text)); }); },
            arrayBuffer: function () { return Promise.resolve(data); }
          });
        });
      });
    },
    __registered: registered
  };
})();
var self = this, window = undefined;
)JS";

// What scripts see of the web: whole files, after the user said yes.
class WebBridge : public QObject {
  Q_OBJECT
public:
  explicit WebBridge(Web &w) : web(w) {}
  Q_INVOKABLE bool allowed() const { return web.on; }
  Q_INVOKABLE void get(const QString &url, QJSValue done) {
    auto job = web.get(url);
    auto tell = [me = QPointer<WebBridge>(this), j = std::weak_ptr(job), done]() mutable {
      auto job = j.lock();
      auto js = me ? qjsEngine(me.data()) : nullptr;
      if (job && js)
        done.call({job->status, job->reason, job->type, QString::fromUtf8(job->data), js->toScriptValue(job->data)});
      if (me && job)
        me->jobs.removeOne(job);
    };
    if (job->done)
      QTimer::singleShot(0, this, tell);
    else
      job->then = tell;
    jobs << job;
  }

private:
  Web &web;
  QList<Web::Job> jobs;
};

JsExtensions::JsExtensions(VM &v) : vm(v) { clear(); }
JsExtensions::~JsExtensions() {
  quit = true;
  if (guard) {
    guard->wait();
    delete guard;
  }
}
void JsExtensions::clear() {
  methods.clear();
  for (auto it = sources.begin(); it != sources.end(); ++it)
    removeCategory(it.key());
  sources.clear();
  QMutexLocker l(&engineLock);
  js = std::make_unique<QJSEngine>();
  js->installExtensions(QJSEngine::ConsoleExtension);
  js->globalObject().setProperty("__web", js->newQObject(new WebBridge(vm.web)));
  js->evaluate(prelude);
}
QJSValue JsExtensions::invoke(const QJSValue &fn, const QJSValue &self,
                              const QJSValueList &args) {
  // A helper thread interrupts scripts that never return.
  deadline = QDateTime::currentMSecsSinceEpoch() + 2000;
  auto r = fn.callWithInstance(self, args);
  deadline = 0;
  js->setInterrupted(false);
  return r;
}
QJSValue JsExtensions::toJs(const Value &v) {
  if (v.isNum())
    return v.raw();
  if (v.isBool())
    return v.truthy();
  return v.str();
}
Value JsExtensions::fromJs(const QJSValue &v) {
  if (v.isNumber())
    return v.toNumber();
  if (v.isBool())
    return v.toBool();
  if (v.isUndefined() || v.isNull())
    return QString();
  return v.toString();
}
void JsExtensions::setUnsandboxed(bool on) {
  js->globalObject().property("Scratch").property("extensions").setProperty("unsandboxed", on);
}
QString JsExtensions::load(const QString &source) {
  if (!guard) {
    guard = QThread::create([this] {
      while (!quit) {
        QThread::msleep(50);
        auto t = deadline.load();
        if (t && QDateTime::currentMSecsSinceEpoch() > t) {
          QMutexLocker l(&engineLock);
          js->setInterrupted(true);
        }
      }
    });
    guard->start();
  }
  auto queue = js->globalObject().property("Scratch").property("__registered");
  int before = queue.property("length").toInt();
  // Compile first, then run under the watchdog.
  auto fn = js->evaluate("(function(Scratch){" + source + "\n})", "extension.js");
  if (!fn.isError())
    fn = invoke(fn, QJSValue(), {js->globalObject().property("Scratch")});
  if (fn.isError())
    throw QString("Extension error: %1 (line %2)")
        .arg(fn.toString())
        .arg(fn.property("lineNumber").toInt());
  if (queue.property("length").toInt() <= before)
    throw QString("The file did not register an extension.");
  auto self = queue.property(before);
  auto info = self.property("getInfo").callWithInstance(self);
  if (info.isError() || !info.isObject())
    throw QString("The extension's getInfo() failed.");
  auto id = info.property("id").toString();
  static const QRegularExpression good("^[a-zA-Z0-9]+$");
  if (!good.match(id).hasMatch())
    throw QString("The extension has an invalid id.");
  if (auto c = findCategory(id); c && !sources.contains(id))
    throw QString("Extension id \"%1\" is already in use.").arg(id);
  auto text = [](const QJSValue &v) {
    return v.isUndefined() || v.isNull() ? QString() : v.toString();
  };
  auto clean = [](QString s) {
    // These characters delimit parts in the block definition format.
    return s.replace('\n', ' ').replace('{', '(').replace('}', ')')
        .replace('[', '(').replace(']', ')').replace('|', '/');
  };
  auto menuInfo = info.property("menus");
  QHash<QString, QString> menuOptions;
  for (QJSValueIterator it(menuInfo); it.hasNext();) {
    it.next();
    auto items = it.value();
    if (items.isObject() && !items.isArray())
      items = items.property("items");
    if (items.isString())
      items = self.property(items.toString()).callWithInstance(self);
    QStringList options;
    int n = items.property("length").toInt();
    for (int i = 0; i < n; ++i) {
      auto o = items.property(i);
      auto label = o.isObject() ? text(o.property("text")) : text(o);
      auto value = o.isObject() ? text(o.property("value")) : text(o);
      options << clean(label) + "=" + clean(value);
    }
    menuOptions[it.name()] = options.join('|');
    defineMenu({id + "_menu_" + it.name(), it.name(), options.join('|'), id});
  }
  QString lines;
  auto blocks = info.property("blocks");
  int count = blocks.property("length").toInt();
  QHash<QString, Method> found;
  static const QRegularExpression slot("\\[(.+?)\\]");
  for (int i = 0; i < count; ++i) {
    auto b = blocks.property(i);
    if (b.isString()) {
      lines += "-\n";
      continue;
    }
    auto type = text(b.property("blockType"));
    auto op = text(b.property("opcode"));
    static const QHash<QString, QString> shapes = {
        {"command", "c"}, {"reporter", "r"}, {"Boolean", "b"}, {"hat", "h"}};
    if (!shapes.contains(type) || op.isEmpty())
      continue;
    auto label = text(b.property("text"));
    if (label.isEmpty())
      label = op;
    auto args = b.property("arguments");
    QString out;
    qsizetype last = 0;
    for (auto m = slot.globalMatch(label); m.hasNext();) {
      auto hit = m.next();
      out += clean(label.mid(last, hit.capturedStart() - last));
      last = hit.capturedEnd();
      auto name = hit.captured(1);
      auto a = args.property(name);
      auto kind = text(a.property("type")), def = clean(text(a.property("defaultValue")));
      auto menu = text(a.property("menu"));
      if (kind == "Boolean")
        out += "{" + name + ":b}";
      else if (!menu.isEmpty() && menuOptions.contains(menu))
        out += menuInfo.property(menu).property("acceptReporters").toBool()
                   ? "{" + name + ":m=" + id + "_menu_" + menu + "}"
                   : "[" + name + ":" + menuOptions[menu] + "]";
      else
        out += "{" + name + ":" +
               (kind == "number" || kind == "note" ? "n"
                : kind == "angle"                  ? "a"
                : kind == "color"                  ? "c"
                                                   : "t") +
               "=" + def + "}";
    }
    out += clean(label.mid(last));
    lines += QString(b.property("hideFromPalette").toBool() ? "." : "") +
             shapes[type] + " " + id + "_" + op + " " + out.simplified() + "\n";
    auto name = text(b.property("func"));
    auto fnv = self.property(name.isEmpty() ? op : name);
    if (fnv.isCallable())
      found[id + "_" + op] = {self, fnv, type == "hat"};
  }
  auto color = QColor(text(info.property("color1")));
  defineCategory(id, clean(text(info.property("name"))),
                 color.isValid() ? color : QColor("#0fbd8c"), lines, true);
  methods.insert(found);
  sources[id] = source;
  return id;
}
Value JsExtensions::call(Ctx &ctx, const ExtCall &call, Value *args) {
  auto m = methods.value(call.op);
  auto o = js->newObject();
  for (int i = 0; i < call.names.size(); ++i)
    o.setProperty(call.names[i], toJs(args[i]));
  auto util = js->newObject();
  auto target = js->newObject();
  target.setProperty("x", ctx.t.x);
  target.setProperty("y", ctx.t.y);
  target.setProperty("direction", ctx.t.dir);
  target.setProperty("isStage", ctx.t.stage());
  util.setProperty("target", target);
  auto r = invoke(m.fn, m.self, {o, util});
  if (r.isError()) {
    qWarning().noquote() << call.op << r.toString();
    return QString();
  }
  auto then = r.property("then");
  if (r.isObject() && then.isCallable()) {
    // Promises settle when the engine runs its job queue.
    auto box = js->newObject();
    auto hook = js->evaluate("(function(p,b){p.then(function(v){b.v=v;b.d=1},"
                             "function(e){b.v=String(e);b.d=1})})");
    hook.call({r, box});
    ctx.th.pollResult = true;
    ctx.th.poll = [this, box](Ctx &, Value &v) {
      if (!box.property("d").toInt())
        return false;
      v = fromJs(box.property("v"));
      return true;
    };
    return QString();
  }
  return fromJs(r);
}
#include "extensions.moc"
