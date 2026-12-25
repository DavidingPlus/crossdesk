#pragma once

#include "crossdesk_ui.h"

#include <limits>
#include <memory>
#include <vector>

namespace crossdesk {

// Synchronous fixture snapshots only. No history, storage or presence subscription.
inline void BindMockDirectory(const ui::MainWindow* window) {
  window->set_directory_open(false);
  window->set_directory_rows(std::make_shared<slint::VectorModel<ui::RecentConnection>>());
  window->on_directory_action([window, account_b = false, group = 0, step = 0](
                                  slint::SharedString action) mutable {
    if (!window->get_directory_enabled() || window->get_gallery_mode() ||
        (!window->get_directory_open() && action != "source")) return;
    if (action == "switch") {
      account_b = !account_b;
      group = step = 0;
    } else if (action == "group") {
      group = (group + 1) % 3;
    } else if (action == "step") {
      step = (step + 1) % 4;
    } else if (action != "source") {
      return;
    }
    const char* groups[] = {"全部分组", "办公", "家庭"};
    const char* steps[] = {"更新状态", "添加设备", "删除设备", "重新加载"};
    window->set_directory_account(account_b ? "模拟 B · 切换" : "模拟 A · 切换");
    window->set_directory_group(groups[group]);
    window->set_directory_step(steps[step]);
    std::vector<ui::RecentConnection> rows;
    // Keep keys unique across callback rebindings on the same window.
    int key = window->get_directory_last_key();
    auto add = [&](const char* id, const char* name, int category,
                   const char* platform, int presence) {
      if ((group && category != group) || key == std::numeric_limits<int>::max()) return;
      ui::RecentConnection row{};
      row.directory_key = ++key;
      row.remote_id = id;
      row.display_name = name;
      row.group_names = groups[category];
      row.platform = platform;
      row.online = presence == 1;
      row.unknown = presence < 0;
      rows.push_back(row);
    };
    if (window->get_directory_open()) {
      // Same ID in the same slot on purpose, to exercise stale callbacks.
      add("012345678", account_b ? "B · 笔记本" : "A · 工作站", 1, "windows", step ? 0 : 1);
      if (!account_b) {
        add("234567890", "A · 家庭主机", 2, "linux", 0);
        add("345678901", "A · 设计机", 1, "macos", -1);
      }
      if (step == 2) add("456789012", "临时设备", 2, "windows", 1);
    }
    window->set_directory_last_key(key);
    window->set_directory_rows(
        std::make_shared<slint::VectorModel<ui::RecentConnection>>(rows));
  });
  window->on_directory_connect([window](int key, slint::SharedString id, bool view_only) {
    if (!window->get_directory_enabled() || !window->get_directory_open() ||
        window->get_gallery_mode() || key <= 0) return;
    const auto rows = window->get_directory_rows();
    for (size_t i = 0; i < rows->row_count(); ++i) {
      const auto row = rows->row_data(i);
      if (!row || row->directory_key != key || row->remote_id != id) continue;
      if (view_only) window->invoke_recent_view_only(id);
      else window->invoke_connect_requested(id);
      return;
    }
  });
  window->set_directory_enabled(true);
}

}  // namespace crossdesk
