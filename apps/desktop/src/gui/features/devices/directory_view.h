#pragma once

#include "crossdesk_ui.h"
#include "directory.h"

#include <algorithm>
#include <chrono>
#include <limits>
#include <utility>

namespace crossdesk::directory {

struct Registration {
  std::string endpoint, id;
  uint64_t generation = 0;
  bool self = false;
  bool operator==(const Registration&) const = default;
};
using Local = std::function<Registration()>;
using Presence = std::function<int(const std::string&)>;
using Subscribe = std::function<void(std::vector<std::string>)>;
void BindLocal(const ui::MainWindow* window, Local local, Presence presence, std::string storage = {}, Subscribe subscribe = {});

class View {
 public:
  static void Bind(const ui::MainWindow* window, Poll poll) {
    auto view = std::shared_ptr<View>(new View(window, std::move(poll)));
    window->set_directory_open(false);
    window->set_directory_enabled(false);
    window->on_directory_toggle([view] {
      view->Refresh();
      if (!view->current_ || view->window_->get_gallery_mode()) return;
      view->window_->set_directory_open(!view->window_->get_directory_open());
      view->Render();
    });
    window->on_directory_next_group([view] {
      if (view->Refresh() || !view->Open()) return;
      view->group_ = (view->group_ + 1) % view->groups_.size();
      view->Render();
    });
    window->on_directory_connect([view](int key, slint::SharedString id, bool only) {
      view->Connect(key, id, only);
    });
    view->Render();
    view->Refresh();
    view->timer_.start(slint::TimerMode::Repeated, std::chrono::milliseconds(50),
                       [self = view.get()] { self->Refresh(); });
  }

 private:
  View(const ui::MainWindow* window, Poll poll) : window_(window), poll_(std::move(poll)) {}

  bool Open() const {
    return current_ && window_->get_directory_enabled() &&
           window_->get_directory_open() && !window_->get_gallery_mode();
  }

  bool Refresh() {
    auto next = poll_();
    if (next == current_) return false;
    const bool same_account = current_ && next && current_->epoch == next->epoch &&
                              current_->account == next->account;
    const auto selected = same_account ? groups_[group_] : std::string{};
    current_ = std::move(next);
    groups_ = {""};
    group_ = 0;
    if (current_) {
      for (const auto& device : current_->devices) {
        if (std::find(groups_.begin(), groups_.end(), device.group) != groups_.end()) continue;
        if (device.group == selected) group_ = groups_.size();
        groups_.push_back(device.group);
      }
    } else {
      window_->set_directory_open(false);
    }
    window_->set_directory_enabled(bool(current_));
    Render();
    return true;
  }

  void Render() {
    window_->set_directory_account(current_ ? current_->account.c_str() : "");
    if (group_) window_->set_directory_group(groups_[group_].c_str());
    else window_->set_directory_group(window_->global<ui::GalleryStrings>().get_texts()->row_data(57).value_or(""));
    std::vector<ui::RecentConnection> rows;
    // Never recycle keys across a source switch or callback rebind on this window.
    int key = window_->get_directory_last_key();
    first_key_ = key;
    visible_.clear();
    if (Open()) {
      for (const auto& device : current_->devices) {
        if (group_ && device.group != groups_[group_]) continue;
        if (key == (std::numeric_limits<int>::max)()) break;
        visible_.push_back(&device);
        ui::RecentConnection row{};
        row.directory_key = ++key;
        row.remote_id = device.id.c_str();
        row.display_name = device.name.c_str();
        row.group_names = device.group.c_str();
        row.platform = device.platform.c_str();
        row.online = device.presence == 1;
        row.unknown = device.presence < 0;
        rows.push_back(std::move(row));
      }
    }
    window_->set_directory_last_key(key);
    window_->set_directory_rows(
        std::make_shared<slint::VectorModel<ui::RecentConnection>>(std::move(rows)));
  }

  void Connect(int key, const slint::SharedString& id, bool only) {
    if (Refresh() || !Open() || key <= first_key_) return;
    const auto index = static_cast<size_t>(key - first_key_ - 1);
    if (index >= visible_.size()) return;
    const auto& target = visible_[index]->id;
    std::string local(window_->get_local_id());
    local.erase(std::remove(local.begin(), local.end(), ' '), local.end());
    if (!ValidDeviceId(target) || !ValidDeviceId(local) || target == local || target != std::string_view(id))
      return;
    if (only) window_->invoke_recent_view_only(target.c_str());
    else window_->invoke_connect_requested(target.c_str());
  }

  const ui::MainWindow* window_;
  Poll poll_;
  Current current_;
  std::vector<std::string> groups_;
  size_t group_ = 0;
  int first_key_ = 0;
  std::vector<const Device*> visible_;
  slint::Timer timer_;
};

}  // namespace crossdesk::directory
