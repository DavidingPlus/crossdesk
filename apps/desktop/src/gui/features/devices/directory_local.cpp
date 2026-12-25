#include "directory_view.h"
#ifdef _WIN32
#include "directory_session.h"
#include <future>

namespace crossdesk::directory {
namespace {
using namespace v2;
enum Command : int {
  Accept = -1,
  Cancel = 0,
  Groups = 30,
  Rename = 35,
  Card = 94,
  DeleteGroup = 217,
  RenameGroup = 220,
  Manage = 357,
  Login = 359,
  Logout = 360,
  Pair = 361,
  Disable = 362,
  Enroll = 363,
  Unbind = 364,
  Create = 365,
  Unpair = 371,
  ReadOnly = 373,
  Confirm = 375,
  CancelLogin = 377,
  Query = 381
};

class Directory {
  const ui::MainWindow* w;
  Local local;
  Presence online;
  Session session;
  Subscribe subscribe;
  std::future<Installation> task;
  Installation source;
  State state;
  Registration registration;
  std::string scope, filter, selected;
  Keys memberships;
  std::map<int, Json> visible;
  std::vector<int> actions;
  bool enabled = false, confirmed = false, writable = false;
  uint64_t last_presence = 0, quarantine = 0;
  slint::Timer timer;

  slint::SharedString Text(int key) const {
    return w->global<ui::GalleryStrings>().get_texts()->row_data(key).value_or(
        "");
  }
  bool Ready() const { return !state.data.empty() && state.data[0] == "ready"; }
  bool Can(std::string cap) const {
    return writable && state.caps.count(cap) &&
           (!Ready() || Set(state.data[6]).count(cap));
  }
  void Dismiss() {
    w->set_directory_panel(0);
    w->set_directory_input("");
    w->set_directory_detail("");
    w->set_directory_edit(false);
    w->set_directory_options(
        std::make_shared<slint::VectorModel<ui::DeviceGroupOption>>());
    actions.clear();
    memberships.clear();
    selected.clear();
  }
  void Options() {
    std::vector<ui::DeviceGroupOption> options;
    for (auto& g : state.data[7])
      options.push_back({Str(g[1]).c_str(), memberships.count(Str(g[0])) != 0});
    w->set_directory_options(
        std::make_shared<slint::VectorModel<ui::DeviceGroupOption>>(
            std::move(options)));
  }
  void Render(bool presence_only = false) {
    bool show = confirmed && Ready();
    w->set_directory_enabled(enabled);
    if (subscribe && !presence_only) {
      std::vector<std::string> ids;
      if (show && !source.test)
        for (auto& row : state.data[8])
          if (row[1] == scope && row[2] != registration.id && row[7] == false)
            ids.push_back(Str(row[2]));
      subscribe(std::move(ids));
    }
    if (!show) w->set_directory_open(false);
    w->set_directory_account(show ? Str(state.data[3]).c_str() : "");
    auto label = Text(filter == "-" ? 31 : 57);
    if (show) {
      for (auto& g : state.data[7])
        if (g[0] == filter) label = Str(g[1]).c_str();
    }
    w->set_directory_group(label);
    std::vector<ui::RecentConnection> rows;
    int key = w->get_directory_last_key();
    if (!presence_only) {
      visible.clear();
      if (show && w->get_directory_open()) {
        for (auto& r : state.data[8]) {
          if (filter == "-" ? !r[5].empty()
                            : !filter.empty() && !Set(r[5], true).count(filter))
            continue;
          if (key == (std::numeric_limits<int>::max)()) break;
          visible.emplace(++key, r);
        }
      }
      w->set_directory_last_key(key);
    }
    bool changed = !presence_only;
    for (auto& [k, r] : visible) {
      ui::RecentConnection row{};
      row.directory_key = k;
      auto id = Str(r[2]);
      row.remote_id = id.c_str();
      row.platform = Str(r[4]).c_str();
      bool other = r[1] != scope;
      auto name = Str(r[3]);
      if (other) name = std::string(Text(369)) + " · " + name;
      if (r[7] == true) name = "! " + name;
      row.display_name = name.c_str();
      int status = source.test || other || r[7] == true || id == registration.id || GetTickCount64() < quarantine ? -1 : online(id);
#ifdef CROSSDESK_DIRECTORY_TEST_HASH
      // The preview namespace is isolated from signaling, including the native
      // cache.
      if (r[1] == "self/" + std::string(64, '0')) {
        status = id == "000000001" ? 1 : id == "000000002" ? 0 : -1;
        row.display_name = ("[TEST] " + Str(r[3])).c_str();
      }
#endif
      row.online = status == 1;
      row.unknown = status < 0;
      if (!changed) {
        auto old = w->get_directory_rows()->row_data(rows.size());
        changed =
            !old || old->online != row.online || old->unknown != row.unknown;
      }
      rows.push_back(std::move(row));
    }
    if (changed)
      w->set_directory_rows(
          std::make_shared<slint::VectorModel<ui::RecentConnection>>(
              std::move(rows)));
    last_presence = GetTickCount64();
  }
  bool Refresh(bool invalidate = false) {
    if (!enabled) return false;
    auto next = session.Read();
    auto reg = invalidate ? Registration{} : local();
    bool route = invalidate || reg != registration;
    bool update = state.version != next.version || next.busy != state.busy;
    if (!route && !update) {
      if (!visible.empty() && GetTickCount64() - last_presence >= 1000)
        Render(true);
      return false;
    }
    bool panel = w->get_directory_panel() != 0;
    bool identity = state.invalidations != next.invalidations ||
                    state.data.empty() || next.data.empty() ||
                    state.data[0] != next.data[0] ||
                    state.data[1] != next.data[1] ||
                    state.data[2] != next.data[2];
    if (route) {
      registration = reg;
      scope = reg.id.empty()
                  ? ""
                  : (reg.self ? "self/" : "public/") + Digest(reg.endpoint);
      quarantine = GetTickCount64() + 60000;
    }
    if (identity) {
      confirmed = false;
      filter.clear();
    }
    Dismiss();
    state = std::move(next);
    if (Ready() && filter != "-" &&
        std::none_of(state.data[7].begin(), state.data[7].end(),
                     [&](auto& g) { return g[0] == filter; }))
      filter.clear();
    w->set_directory_notice(state.notice);
    Render();
    if (enabled &&
        (panel ||
         (identity && std::string_view(w->get_remote_id_input()).empty())) &&
        w->get_directory_free())
      Menu();
    return true;
  }
  void Background(bool close, bool forget = false) {
    source = {};
    task = std::async(std::launch::async, [this, close, forget] {
      if (!close) return Discover();
      if (forget)
        session.Forget();
      else
        session.Close();
      return Installation{};
    });
    timer.start(slint::TimerMode::Repeated, std::chrono::milliseconds(80), [this] {
      if (task.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return;
      timer.stop();
      try {
        source = task.get();
      } catch (...) {
        source = {};
        w->set_directory_notice(374);
      }
      if (w->get_directory_panel() == Manage) Menu();
    });
  }
  void Menu() {
    Dismiss();
    w->set_directory_notice(state.notice);
    std::string details = source.label;
    if (!details.empty()) details += " · v" + std::to_string(source.build);
    if (!enabled && task.valid()) {
      w->set_directory_notice(355);
    } else if (!enabled) {
      if (!source.provider.empty())
        actions = {Pair, ReadOnly, Unpair};
      else {
        w->set_directory_notice(374);
        actions.push_back(Unpair);
      }
    } else {
      if (Ready()) {
        details += "\n" + Str(state.data[3]);
        if (state.notice == Confirm) w->set_directory_notice(0);
        if (!confirmed && !state.busy) actions.push_back(Confirm);
        if (confirmed && !state.busy && !state.unresolved.empty())
          actions.push_back(Query);
        if (confirmed && !state.busy && state.unresolved.empty()) {
          if (Can("enroll") && !scope.empty()) actions.push_back(Enroll);
          if (Can("groups")) {
            actions.push_back(Create);
            if (!filter.empty() && filter != "-") {
              actions.push_back(RenameGroup);
              actions.push_back(DeleteGroup);
            }
          }
        }
        if (state.caps.count("session")) actions.push_back(Logout);
      } else if (!state.data.empty() && state.data[0] == "signed_out" &&
                 !state.busy && state.caps.count("session"))
        actions.push_back(Login);
      else if (!state.notice) {
        int message = 355;
        if (!state.data.empty() &&
            (state.data[0] == "unavailable" || state.data[0] == "too_large"))
          message = 374;
        w->set_directory_notice(message);
      }
      if (!state.login.empty()) actions.push_back(CancelLogin);
      actions.push_back(Disable);
      actions.push_back(Unpair);
    }
    w->set_directory_detail(details.c_str());
    w->set_directory_actions(
        std::make_shared<slint::VectorModel<int>>(actions));
    w->set_directory_panel(Manage);
  }
  void OpenCard(int key) {
    if (!visible.count(key) || state.busy || !state.unresolved.empty() || !w->get_directory_open()) return;
    auto& r = visible.at(key);
    Dismiss();
    selected = Str(r[0]);
    memberships = Set(r[5], true);
    if (Can("rename")) actions.push_back(Rename);
    if (Can("groups")) actions.push_back(Groups);
    if (Can("unbind")) actions.push_back(Unbind);
    w->set_directory_actions(
        std::make_shared<slint::VectorModel<int>>(actions));
    w->set_directory_detail((Str(state.data[3]) + "\n" + Str(r[3]) + "\n" +
                             Str(r[2]))
                                .c_str());
    w->set_directory_input(Str(r[3]).c_str());
    w->set_directory_panel(Card);
  }
  void CommandAt(int cmd, int key) {
    if (cmd == Cancel) {
      Dismiss();
      return;
    }
    if (enabled && Refresh() && cmd != Manage && cmd != CancelLogin) return;
    if (cmd == Manage) {
      if (!enabled && !task.valid()) Background(false);
      Menu();
      return;
    }
    if (task.valid()) return;
    if (cmd == CancelLogin || cmd == Query) {
      if (std::find(actions.begin(), actions.end(), cmd) == actions.end()) return;
      if (session.Submit(state.version, cmd == Query ? "result" : "cancel",
                         Json::array())) {
        Refresh();
        Menu();
      }
      return;
    }
    if (cmd == Card) {
      OpenCard(key);
      return;
    }
    if (cmd != Accept) {
      if (std::find(actions.begin(), actions.end(), cmd) == actions.end())
        return;
      actions.clear();
      w->set_directory_actions(std::make_shared<slint::VectorModel<int>>());
      w->set_directory_panel(cmd);
      w->set_directory_notice(0);
      w->set_directory_edit(cmd == Rename || cmd == Create || cmd == Enroll ||
                            cmd == RenameGroup);
      if (cmd == Groups) Options();
      if (cmd == Unpair) w->set_directory_detail(source.label.c_str());
      if (cmd == Enroll) {
        w->set_directory_detail(
            (Str(state.data[3]) + "\n" + registration.id + "\n" + registration.endpoint)
                .c_str());
        w->set_directory_input("Windows");
      }
      if (cmd == RenameGroup || cmd == DeleteGroup)
        for (auto& g : state.data[7])
          if (g[0] == filter) {
            w->set_directory_input(Str(g[1]).c_str());
            w->set_directory_detail((Str(state.data[3]) + "\n" + Str(g[1]) +
                                     "\n" + std::string(Text(218)))
                                        .c_str());
          }
      return;
    }
    int panel = w->get_directory_panel();
    if (panel == Pair || panel == ReadOnly) {
      writable = panel == Pair;
      try {
        session.Start(source);
      } catch (...) {
        w->set_directory_notice(374);
        return;
      }
      enabled = true;
      timer.start(slint::TimerMode::Repeated, std::chrono::milliseconds(80),
                  [this] { Refresh(); });
      Refresh();
      Menu();
      return;
    }
    if (panel == Disable || panel == Unpair) {
      timer.stop();
      w->set_directory_notice(0);
      enabled = writable = confirmed = false;
      session.Stop();
      state = {};
      filter.clear();
      Render();
      Background(true, panel == Unpair);
      Dismiss();
      return;
    }
    if (panel == Confirm && Ready() && !state.busy) {
      confirmed = true;
      Dismiss();
      w->set_directory_open(true);
      w->set_directory_notice(0);
      Render();
      return;
    }
    std::string name(w->get_directory_input()), verb;
    Json p = Json::array();
    switch (panel) {
      case Login:
        verb = "login";
        break;
      case Logout:
        verb = "logout";
        break;
      case Enroll:
        verb = "enroll";
        p = {scope, registration.id, Name(name, 192)};
        break;
      case Rename:
        verb = "rename";
        p = {selected, Name(name, 192)};
        break;
      case Unbind:
        verb = "unbind";
        p.push_back(selected);
        break;
      case Groups:
        verb = "group.set";
        p = {selected, memberships};
        break;
      case Create:
        verb = "group.create";
        p.push_back(Name(name, 96));
        break;
      case RenameGroup:
        verb = "group.rename";
        p = {filter, Name(name, 96)};
        break;
      case DeleteGroup:
        verb = "group.delete";
        p.push_back(filter);
        break;
      default:
        return;
    }
    if (session.Submit(state.version, verb, p)) {
      Dismiss();
      Refresh();
      if (panel == Login || panel == Logout) Menu();
    } else
      w->set_directory_notice(367);
  }
  void Connect(int key, std::string_view id, bool only) {
    if (Refresh() || !visible.count(key) || !w->get_directory_open() ||
        w->get_gallery_mode() || w->get_directory_panel() || state.busy)
      return;
    auto& row = visible.at(key);
    if (source.test) {
      w->set_directory_notice(370);
      return;
    }
    if (row[1] != scope || Str(row[2]) != id || registration.id == id ||
        row[7] == true)
      return;
    auto target = Str(row[2]);
    if (only)
      w->invoke_recent_view_only(target.c_str());
    else
      w->invoke_connect_requested(target.c_str());
  }

 public:
  Directory(const ui::MainWindow* window, Local l, Presence p,
            const std::string& storage, Subscribe sub)
      : w(window),
        local(std::move(l)),
        online(std::move(p)),
        session(PathFromUtf8(storage) / "directory-v2"), subscribe(std::move(sub)) {}
  static void Bind(const ui::MainWindow* w, Local l, Presence p,
                   const std::string& storage, Subscribe sub) {
    auto d =
        std::make_shared<Directory>(w, std::move(l), std::move(p), storage, std::move(sub));
    w->set_directory_managed(true);
    w->on_directory_invalidate([d] {
      if (d->enabled) d->Refresh(true);
    });
    w->on_directory_command([d](int cmd, int key) {
      try {
        d->CommandAt(cmd, key);
      } catch (...) {
        d->w->set_directory_notice(376);
      }
    });
    w->on_directory_check([d](slint::SharedString name) {
      if (d->Refresh() || d->w->get_directory_panel() != Groups) return;
      for (auto& g : d->state.data[7])
        if (Str(g[1]) == std::string_view(name)) {
          auto id = Str(g[0]);
          if (!d->memberships.erase(id) && d->memberships.size() < 16)
            d->memberships.insert(id);
          d->Options();
        }
    });
    w->on_directory_toggle([d] {
      if (d->Refresh()) return;
      if (!d->confirmed) return d->Menu();
      d->w->set_directory_open(!d->w->get_directory_open());
      d->Render();
    });
    w->on_directory_next_group([d] {
      if (d->Refresh() || !d->confirmed || !d->w->get_directory_open()) return;
      std::vector<std::string> ids{"", "-"};
      for (auto& g : d->state.data[7]) ids.push_back(Str(g[0]));
      auto i = std::find(ids.begin(), ids.end(), d->filter);
      d->filter = ids[(i - ids.begin() + 1) % ids.size()];
      d->Render();
    });
    w->on_directory_connect([d](int key, slint::SharedString id, bool only) {
      d->Connect(key, std::string_view(id), only);
    });
  }
};
}  // namespace

void BindLocal(const ui::MainWindow* window, Local local, Presence presence,
               std::string storage, Subscribe sub) {
  Directory::Bind(window, std::move(local), std::move(presence), storage, std::move(sub));
}
}  // namespace crossdesk::directory
#endif
