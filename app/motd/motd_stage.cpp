#include "motd/motd_stage.h"

#include <algorithm>
#include <utility>

#include "ro/core/i18n.h"

namespace moonclient {
namespace {

// Les composantes d'une couleur 0xRRGGBB.
constexpr int kRedShift = 16;
constexpr int kGreenShift = 8;
constexpr std::uint32_t kComponentMask = 0xFF;
constexpr int kOpaque = 255;

[[nodiscard]] ImU32 ColorOf(std::uint32_t rgb) {
  return IM_COL32((rgb >> kRedShift) & kComponentMask, (rgb >> kGreenShift) & kComponentMask,
                  rgb & kComponentMask, kOpaque);
}

}  // namespace

void MotdStage::See(std::filesystem::path client_root, MotdTable table) {
  client_root_ = std::move(client_root);
  table_ = std::move(table);
  welcome_wording_ = table_.WelcomeWording();
  memory_ = MotdMemory();
  LoadMotdMemory(client_root_, memory_);
}

void MotdStage::StartSession(MotdWindows& windows, std::string_view today) {
  windows.window = ro::ui::MotdWindowState();
  windows.view = ro::ui::MotdView();
  windows.answer = ro::ui::MotdWindowAction();
  windows.open_asked = false;
  was_open_ = false;
  command_.reset();
  address_.reset();

  const bool welcome = !welcome_wording_.empty() && memory_.welcome_hidden != welcome_wording_;
  std::vector<std::size_t> shown;
  const std::vector<MotdNews>& news = table_.news();
  for (std::size_t rank = 0; rank < news.size() && shown.size() < kMotdFreshNewsShown; ++rank) {
    // Les dates « AAAA-MM-JJ » se rangent comme leur texte.
    const bool expired = !news[rank].expires.empty() && news[rank].expires < today;
    if (!expired && !memory_.Saw(news[rank].id)) {
      shown.push_back(rank);
    }
  }
  if (!welcome && shown.empty()) {
    return;
  }
  Open(windows, /*fades=*/true, welcome, std::move(shown));
}

void MotdStage::Open(MotdWindows& windows, bool fades, bool welcome_shown,
                     std::vector<std::size_t> shown) {
  welcome_shown_ = welcome_shown;
  shown_ = std::move(shown);
  fresh_.clear();
  for (const std::size_t rank : shown_) {
    fresh_.push_back(!memory_.Saw(table_.news()[rank].id));
  }
  windows.window.open = true;
  windows.window.fades = fades;
  windows.window.reading_since_ms.reset();
  was_open_ = true;
}

void MotdStage::Advance(MotdWindows& windows, const MotdLooks& looks, std::uint32_t now_ms) {
  windows.now_ms = now_ms;
  if (std::exchange(windows.open_asked, false)) {
    std::vector<std::size_t> every;
    for (std::size_t rank = 0; rank < table_.news().size() && rank < kMotdNewsListed; ++rank) {
      every.push_back(rank);
    }
    Open(windows, /*fades=*/false, !welcome_wording_.empty(), std::move(every));
  }
  FollowAnswer(windows);
  // ⚠ FERMÉ PAR LA CROIX, PAR ÉCHAP OU PAR LE FONDU : ce qu'il montrait est vu.
  if (was_open_ && !windows.window.open) {
    was_open_ = false;
    MarkShownSeen();
  }
  if (windows.window.open) {
    Compose(windows, looks);
  } else {
    windows.view = ro::ui::MotdView();
  }
}

void MotdStage::FollowAnswer(MotdWindows& windows) {
  const ro::ui::MotdWindowAction answer = std::exchange(windows.answer, ro::ui::MotdWindowAction());
  if (answer.welcome_hidden.has_value()) {
    memory_.welcome_hidden = *answer.welcome_hidden ? welcome_wording_ : std::string();
    Save();
  }
  if (answer.button_of.has_value() && *answer.button_of < shown_.size()) {
    const MotdNews& news = table_.news()[shown_[*answer.button_of]];
    if (!news.command.empty()) {
      command_ = news.command;
    } else if (!news.url.empty()) {
      address_ = news.url;
    }
  }
}

void MotdStage::MarkShownSeen() {
  bool changed = false;
  for (const std::size_t rank : shown_) {
    changed = memory_.See(table_.news()[rank].id) || changed;
  }
  if (changed) {
    Save();
  }
}

void MotdStage::Save() {
  std::vector<std::string> known;
  known.reserve(table_.news().size());
  for (const MotdNews& news : table_.news()) {
    known.push_back(news.id);
  }
  memory_.KeepOnly(known);
  static_cast<void>(SaveMotdMemory(client_root_, memory_));
}

void MotdStage::Compose(MotdWindows& windows, const MotdLooks& looks) {
  const std::string language = ro::core::CurrentLanguage();
  welcome_view_.clear();
  if (welcome_shown_) {
    for (const MotdWelcomeLine& line : table_.welcome()) {
      welcome_view_.push_back(ro::ui::MotdLineView{
          .text = line.text.In(language), .color = line.rgb.has_value() ? ColorOf(*line.rgb) : 0});
    }
  }
  news_view_.clear();
  for (std::size_t place = 0; place < shown_.size(); ++place) {
    const MotdNews& news = table_.news()[shown_[place]];
    ro::ui::MotdNewsView view{.title = news.title.In(language),
                              .text = news.text.In(language),
                              .date = news.date,
                              .fresh = fresh_[place]};
    if (news.icon_item_id != 0 && looks.icon_of) {
      view.icon = looks.icon_of(news.icon_item_id);
    }
    if (!news.button.empty() && (!news.command.empty() || !news.url.empty())) {
      view.button = news.button.In(language);
    } else if (!news.command.empty()) {
      view.button = ro::core::Tr("Essayer");
    } else if (!news.url.empty()) {
      view.button = ro::core::Tr("Lire la suite");
    }
    news_view_.push_back(view);
  }
  // 🔴 LA VUE SE PREND APRÈS LA COMPOSITION : un vecteur qui grandit déplace ce
  // qu'un span pris plus tôt désignerait.
  windows.view = ro::ui::MotdView{
      .welcome = welcome_view_,
      .welcome_hidden = !welcome_wording_.empty() && memory_.welcome_hidden == welcome_wording_,
      .news = news_view_};
}

std::optional<std::string> MotdStage::TakeCommand() {
  return std::exchange(command_, std::nullopt);
}

std::optional<std::string> MotdStage::TakeAddress() {
  return std::exchange(address_, std::nullopt);
}

}  // namespace moonclient
