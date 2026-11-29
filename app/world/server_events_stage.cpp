#include "world/server_events_stage.h"

#include <format>
#include <optional>
#include <string_view>

#include "ro/core/i18n.h"
#include "ro/net/server_events.h"

#include "game/braces_filled.h"

namespace moonclient {
namespace {

using ro::sim::ServerEventKind;

constexpr std::uint32_t kSecondsPerMinute = 60;
constexpr std::uint32_t kSecondsPerHour = 3600;
constexpr std::uint16_t kWholePercent = 100;
constexpr std::uint16_t kTenthPercent = 10;

struct KindLook {
  const char* title = "";
  // Le survol : `{}` reçoit l'ampleur, puis le détail.
  const char* tooltip = "";
  // Sans détail connu.
  const char* plain_tooltip = "";
  ro::ui::SkinTone tone = ro::ui::SkinTone::kInfo;
};

[[nodiscard]] KindLook LookOf(ServerEventKind kind) {
  switch (kind) {
    case ServerEventKind::kWoe:
      return KindLook{
          .title = ro::core::Tr("WoE"),
          .tooltip = ro::core::Tr("Guerre de guilde en cours : le château {} est en jeu."),
          .plain_tooltip = ro::core::Tr("Guerre de guilde en cours."),
          .tone = ro::ui::SkinTone::kBad};
    case ServerEventKind::kExp:
      return KindLook{
          .title = ro::core::Tr("Event exp"),
          .tooltip = ro::core::Tr("L'expérience de base et de job est multipliée ({})."),
          .plain_tooltip = ro::core::Tr("L'expérience de base et de job est multipliée."),
          .tone = ro::ui::SkinTone::kGood};
    case ServerEventKind::kDrop:
      return KindLook{.title = ro::core::Tr("Event drop"),
                      .tooltip = ro::core::Tr("Les chances de drop des cards, des items communs et "
                                              "des équipements sont multipliées ({})."),
                      .plain_tooltip = ro::core::Tr("Les chances de drop des cards, des items "
                                                    "communs et des équipements sont multipliées."),
                      .tone = ro::ui::SkinTone::kWarn};
    case ServerEventKind::kInvasion:
      return KindLook{.title = ro::core::Tr("Invasion"),
                      .tooltip = ro::core::Tr("Morts-vivants et démons envahissent {} : "
                                              "anéantissez la source du mal !"),
                      .plain_tooltip = ro::core::Tr("Morts-vivants et démons envahissent le "
                                                    "monde : anéantissez la source du mal !"),
                      .tone = ro::ui::SkinTone::kBad};
    case ServerEventKind::kBgHappyHour:
      return KindLook{
          .title = ro::core::Tr("Happy Hour BG"),
          .tooltip = ro::core::Tr("Champ de bataille : les badges gagnés sont multipliés ({})."),
          .plain_tooltip = ro::core::Tr("Champ de bataille : les badges gagnés sont multipliés."),
          .tone = ro::ui::SkinTone::kInfo};
  }
  return KindLook{};
}

}  // namespace

std::string ServerEventCountdown(std::uint32_t seconds) {
  if (seconds >= kSecondsPerHour) {
    return std::format("{} h {:02}", seconds / kSecondsPerHour,
                       (seconds % kSecondsPerHour) / kSecondsPerMinute);
  }
  if (seconds >= kSecondsPerMinute) {
    return std::format("{} min", seconds / kSecondsPerMinute);
  }
  return "< 1 min";
}

std::string ServerEventRate(std::uint16_t percent) {
  if (percent == 0) {
    return {};
  }
  const unsigned whole = percent / kWholePercent;
  const unsigned tenths = (percent % kWholePercent) / kTenthPercent;
  return tenths == 0 ? std::format("x{}", whole) : std::format("x{}.{}", whole, tenths);
}

ro::net::FrameOutcome ServerEventsStage::ApplyFrame(const ro::net::Frame& frame,
                                                    std::uint32_t now_ms) {
  return ro::net::ApplyServerEventsFrame(frame, events_, now_ms);
}

void ServerEventsStage::Compose(ServerEventsWindows& windows,
                                const ro::vfs::MapDisplayNames* map_names, std::uint32_t now_ms) {
  const std::vector<ro::sim::ServerEvent>& events = events_.events();
  texts_.resize(events.size());
  badges_.clear();
  for (std::size_t rank = 0; rank < events.size(); ++rank) {
    const ro::sim::ServerEvent& event = events[rank];
    const KindLook look = LookOf(event.kind);
    Texts& texts = texts_[rank];
    const std::string rate = ServerEventRate(event.percent);
    texts.title = rate.empty() ? std::string(look.title) : std::format("{} {}", look.title, rate);
    // LA CARTE ENVAHIE SE DIT PAR SON NOM AFFICHÉ, celui de la minimap ; son nom
    // de fichier à défaut.
    texts.detail = event.detail;
    if (event.kind == ServerEventKind::kInvasion && map_names != nullptr) {
      if (const std::optional<std::string_view> shown = map_names->DisplayNameOf(event.detail);
          shown.has_value() && !shown->empty()) {
        texts.detail = std::string(*shown);
      }
    }
    const std::optional<std::uint32_t> left = ro::sim::ServerEventSecondsLeft(event, now_ms);
    texts.countdown = left.has_value() ? ServerEventCountdown(*left) : std::string();
    // Le gabarit attend le détail pour la WoE et l'invasion, l'ampleur ailleurs.
    const bool by_detail =
        event.kind == ServerEventKind::kWoe || event.kind == ServerEventKind::kInvasion;
    const std::string_view filler = by_detail ? std::string_view(texts.detail) : rate;
    texts.tooltip =
        filler.empty() ? std::string(look.plain_tooltip) : BracesFilled(look.tooltip, {filler});
    badges_.push_back(ro::ui::ServerEventBadgeView{.title = texts.title,
                                                   .detail = texts.detail,
                                                   .countdown = texts.countdown,
                                                   .tooltip = texts.tooltip,
                                                   .tone = look.tone});
  }
  // 🔴 LA VUE SE PREND APRÈS LA COMPOSITION : voir `MotdStage::Compose`.
  windows.badges = badges_;
}

}  // namespace moonclient
