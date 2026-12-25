#define DIRECTORY_UNIT_TEST
#include "../mock_v2.cpp"
#include <cassert>

int main() {
  Mock m;
  auto op = Random();
  assert(m.Act({op, m.epoch, "", 0u, "login", Json::array()})[0]=="accepted");
  assert(m.Read()[0]=="authorizing");
  assert(m.Call("cancel", {op})[0]=="ok");
  assert(m.Call("result", {op})[0]=="unknown" && m.Read()[0]=="signed_out");
  m.Key('a');
  auto initial = m.Read();
  auto request = [&] {
    auto s = m.Read();
    return Json::array({Random(),s[1],s[2],s[4],"rename",Json::array({s[8][0][0],"Renamed"})});
  };
  auto x = request();
  auto committed = m.Act(x);
  assert(committed[0]=="ok" && m.Act(x)==committed);
  x[5][1]="Changed";
  assert(m.Act(x)[0]=="invalid");
  assert(m.Read()[8][0][3]=="Renamed");
  m.Key('c');
  assert(m.Act(request())[0]=="conflict");
  auto old = request();
  m.Key('b');
  assert(m.Act(old)[0]=="unauthorized");
  assert(m.Read()[2]!=initial[2] && m.Read()[8][0][3]!="Renamed");
  m.Key('a');
  assert(m.Act(old)[0]=="unauthorized");
  assert(m.Read()[8][0][3]=="Renamed");
  m.Key('p');
  assert(m.Act(request())[0]=="forbidden");
  m.Key('s');
  assert(m.Read()[0]=="syncing" && m.Read()[8].empty());
  m.Key('r');
  assert(m.Read()[0]=="revoked" && m.Read()[8].empty());
  assert(m.Call("result",Json::array({x[0]}))[0]=="unknown");
  std::cout << "PASS replay, conflict, A-B-A, rights, sync, revoke\n";
}
