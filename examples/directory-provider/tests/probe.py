"""Run from worktree root. Generate an offline translation unit from this checkout."""
from pathlib import Path

gui = Path("apps/desktop/src/gui")
app = (gui/"application/gui_application.cpp").read_text(encoding="utf8")
runtime = (gui/"runtime/connection_runtime.cpp").read_text(encoding="utf8")
workspace = (gui/"features/gallery/gallery_workspace.h").read_text(encoding="utf8")
smoke = Path("apps/desktop/tests/slint_ui_smoke_test.cpp").read_text(encoding="utf8")

def cut(src, begin, end):
    start = src.index(begin)
    return src[start:src.index(end, start)]

probe = r'''
#ifdef NDEBUG
#error This probe requires assertions
#endif
#include "crossdesk_ui.h"
#include "ui/ui_localization.h"
#include "fa_solid_900.h"
#include <cassert>
#include <iostream>
#include <fstream>
#include <map>
#include <algorithm>
#include <vector>
#include "features/devices/directory_view.h"
#include "runtime/connection_auth_state.h"
#include "../network/lan/temporary_password.h"
#include <slint-platform.h>
#include <windows.h>
#include <process.h>
using namespace crossdesk;
@SNAPSHOT@
namespace gallery { struct Workspace {
@VALID@
}; }
@COMPACT@
struct Thumbnail {
  static bool IsLanRecordId(const std::string& s) {assert(s.size() == 9 || s.size() == 11); return false;}
  enum class ConnectionOrigin { Foreground, Background };
  std::string stored;
  int reads = 0;
  std::string LoadConnectionPassword(std::string id, ConnectionOrigin origin) {
    assert(origin==ConnectionOrigin::Foreground && id=="012345678");
    ++reads;
    return stored;
  }
};
namespace lan { std::string FormatEndpoint(std::string,int) {std::abort();} }
slint::SharedString UiText(std::string s){return slint::SharedString(s);}
std::string FormatRemotePeerIdInput(std::string_view s){return std::string(s);}
struct Session {
  bool closing_, connection_established_, view_only_, join_attempt_, remember_password_, rejoin_, recovery_from_;
  char remote_password_[32];
  ConnectionAuthState connection_auth_;
};
struct Record {std::string remote_id; struct {std::string address;int port;} lan;};
struct Mode {bool view_only,load_saved_password,recovery_from=false;};
struct GuiApplication {
  const ui::MainWindow* main;
  GuiApplication* ui_ = this;
  std::string gallery_auth_id;
  int localization_language_index_ = 0;
  bool server_switching_ = false;
  GuiApplication* config_center_ = this;
  GuiApplication& ActiveServer() { return *this; }
  bool public_server = true;
  bool Public() { return public_server; }
  struct {void Cancel(std::string,bool){}} power_;
  std::map<int,Record> recent_connections_;
  bool LanAvailable(){std::abort();}
  bool IdConnectionsAllowed(){return true;}
  Session peer{};
  Thumbnail history;
  bool exists=false, connection_password_initialized=true, need_to_rejoin_=false;
  bool re_enter_remote_id_=false, show_connection_status_window_=true;
  int shown=0, disconnected=0;
  std::string connection_dialog_remote_id="012345678";
  Session* FindRemoteSession(std::string id){assert(id==connection_dialog_remote_id);return exists?&peer:nullptr;}
  void SetSessionViewOnly(Session* p,bool v){assert(p==&peer);p->view_only_=v;}
  void ShowStreamWindow(Session* p){assert(p==&peer);++shown;}
  void DisconnectSession(std::string id){assert(id==connection_dialog_remote_id);++disconnected;}
  int count = 0;
  void ConnectTo(std::string id, const char* pw, bool remember, bool bypass, Mode m){
    std::cout << "ConnectTo id=" << id << " empty_password=" << !*pw
      << " remember=" << remember << " bypass=" << bypass << " view=" << m.view_only
      << " load_saved=" << m.load_saved_password << " history=" << recent_connections_.size() << std::endl;
    assert(id=="012345678" && !*pw && !remember && !bypass && m.load_saved_password);
    assert(m.view_only == (count%3==2) && recent_connections_.empty());
    const auto remote_id=id;
    auto mode=m;
    auto* thumbnail_=&history;
    auto* stale=&peer;
    bool background=false, remember_password=remember;
    const char* password=pw;
@LOAD@
    assert(history.stored==password && remember_password==!history.stored.empty());
    assert(mode.load_saved_password==remember_password);
    ++count;
  }
  void ConnectFromUi(const std::string&,bool);
  void bind(bool gallery_window){
    auto* main = this->main;
@BIND@
@CANCEL@
@SUBMIT@
  }
};
@CONNECT@
int wmain(int argc, wchar_t** argv){
  assert(argc == 2);
  HANDLE child;
  {
  auto w = ui::MainWindow::create();
  ui_localization::ApplyMainWindowStrings(w, 0);
  assert(RegisterFontAwesome(w->window()));
  w->set_local_id("123 456 789");
  w->set_signal_connected(true);
  w->window().set_size(slint::LogicalSize(slint::Size<float>{640,472}));
  w->window().dispatch_pointer_move_event(slint::LogicalPosition(slint::Point<float>{5,5}));
  w->show();
  _wputenv_s(L"CROSSDESK_DIRECTORY_PROVIDER", L"");
  GuiApplication host{w.operator->()};
  host.bind(false);
  assert(!w->get_directory_enabled());
  assert(WriteWindowSnapshot(w->window(), "off.ppm"));
  auto click=[&](float x,float y){
    auto p=slint::LogicalPosition(slint::Point<float>{x,y});
    w->window().dispatch_pointer_press_event(p,slint::PointerEventButton::Left);
    w->window().dispatch_pointer_release_event(p,slint::PointerEventButton::Left);
  };
  w->set_remote_id_input("012 345 678");
  click(474,216);
  assert(host.count==1);
  _wputenv_s(L"CROSSDESK_DIRECTORY_PROVIDER", argv[1]);
  auto wall=ui::MainWindow::create();
  GuiApplication wall_host{wall.operator->()};
  wall_host.bind(true);
  assert(!wall->get_directory_enabled());
  host.bind(false);
  w->set_remote_id_input("");
  assert(!w->get_directory_enabled());
  click(5,5);
  w->window().dispatch_pointer_move_event(slint::LogicalPosition(slint::Point<float>{5,5}));
  assert(WriteWindowSnapshot(w->window(), "absent.ppm"));
  auto wait = [&](auto ready) {
    const auto until = GetTickCount64() + 10000;
    while (!ready() && GetTickCount64() < until) {
      Sleep(20);
      slint::platform::update_timers_and_animations();
    }
    assert(ready());
  };
  auto start = [&] {
    const auto pid = std::to_wstring(GetCurrentProcessId());
    auto child = reinterpret_cast<HANDLE>(_wspawnl(_P_NOWAIT,argv[1],L"provider",pid.c_str(),nullptr));
    assert(child != INVALID_HANDLE_VALUE);
    wait([&]{ return w->get_directory_enabled(); });
    return child;
  };
  child = start();
  assert(host.count == 1 && !w->get_directory_open());
  std::cout << "PASS disabled, provider absent, wall excluded, no automatic connection" << std::endl;
  click(62,270);
  click(100,344);
  assert(host.count==2);
  click(153,405);
  assert(host.count==3);
  assert(host.history.reads==3);
  host.history.stored="123456";
  w->invoke_connect_requested("012 345 678");
  click(190,405);
  click(153,405);
  assert(host.count==6 && host.history.reads==6);
  std::cout << "PASS manual/card/view: empty and saved foreground lookup (memory only)" << std::endl;
  host.exists=true;
  host.peer.connection_established_=true;
  auto rows=w->get_directory_rows();
  auto row=rows->row_data(0).value();
  row.connected=true;
  rows->set_row_data(0,row);
  w->invoke_connect_requested("012 345 678");
  click(190,405);
  assert(host.shown==2 && !w->get_disconnect_open() && !host.peer.view_only_);
  click(153,405);
  assert(host.shown==3 && host.peer.view_only_);
  wait([&]{return w->get_directory_account() == "Demo B";});
  w->invoke_directory_connect(row.directory_key,row.remote_id,false);
  assert(host.shown==3 && !host.disconnected && host.history.reads==6);
  click(100,344);
  assert(host.shown==4 && host.peer.view_only_ && host.count==6);
  std::cout << "PASS existing session reuse, view-only retained, switch without disconnect" << std::endl;
  host.peer.connection_established_=false;
  auto& auth=host.peer.connection_auth_;
  for(int i=0;i<2;++i){
    host.exists=false;
    host.history.stored.clear();
    if(i==0) w->invoke_connect_requested("012 345 678"); else click(100,344);
    assert(host.count==7+i);
    host.exists=true;
    assert(!auth.Begin("") && auth.Get().password_required);
    w->set_connection_password_required(true);
    w->set_connection_dialog_open(true);
    w->set_connection_password("123456");
    w->set_connection_remember_password(true);
    click(382,312);
    assert(auth.Get().validating && host.peer.remember_password_ && host.peer.rejoin_);
    auth.Rejected({{"error_code","AUTHENTICATION_FAILED"}});
    assert(auth.Get().incorrect_password && auth.Get().password_required);
    w->invoke_connection_submit_password("654321",false);
    assert(auth.Get().validating && !host.peer.remember_password_);
    auth.Complete();
    assert(!auth.Get().validating);
    click(258,312);
    assert(host.disconnected==i+1 && host.re_enter_remote_id_ && !host.show_connection_status_window_);
    w->set_connection_dialog_open(false);
  }
  std::cout << "PASS synthetic prompt, submit, rejection, retry, Complete and cancel callbacks (no Join)" << std::endl;
  auto old = w->get_directory_rows()->row_data(0).value();
  host.public_server = false;
  w->invoke_directory_connect(old.directory_key, old.remote_id, false);
  assert(!w->get_directory_enabled() && host.count == 8 && host.shown == 4);
  host.public_server = true;
  wait([&]{return w->get_directory_enabled();});
  click(62,270);
  assert(w->get_directory_open());
  old = w->get_directory_rows()->row_data(0).value();
  assert(TerminateProcess(child, 37) && WaitForSingleObject(child, 2000) == WAIT_OBJECT_0);
  CloseHandle(child);
  w->invoke_directory_connect(old.directory_key, old.remote_id, false);
  assert(!w->get_directory_enabled() && !w->get_directory_open());
  child = start();
  click(62,270);
  w->invoke_directory_connect(old.directory_key, old.remote_id, false);
  assert(host.count == 8 && host.shown == 4 && host.disconnected == 2);
  std::cout << "PASS scope change, crash at dispatch and stale key after reconnect" << std::endl;
  w->hide();
  }
  assert(WaitForSingleObject(child, 2000) == WAIT_OBJECT_0);
  std::cout << "PASS window destruction releases pipe and provider exits" << std::endl;
  CloseHandle(child);
}
'''
for name, body in {
    "SNAPSHOT":cut(smoke,"bool WriteWindowSnapshot","struct CaptureOptions"),
    "VALID":cut(workspace,"  static std::string NormalizeId","  std::string RegisterLanEndpoint"),
    "COMPACT":cut(app,"std::string CompactPeerId(","std::string Trim("),
    "BIND":cut(app,"  const auto connect = [this, main]","  main->on_recent_disconnect"),
    "LOAD":cut(runtime,"  std::string saved_password;\n  if (mode.load_saved_password","  // Wall requests"),
    "CANCEL":cut(app,"  main->on_connection_cancel(","  main->on_connection_retry("),
    "SUBMIT":cut(app,"  main->on_connection_submit_password(","  main->on_open_permissions("),
    "CONNECT":cut(app,"void GuiApplication::ConnectFromUi(","void GuiApplication::SetSessionViewOnly("),
}.items():
    probe=probe.replace("@"+name+"@",body)
Path("build/phase2/probe.cpp").write_text(probe,encoding="utf8")
