#include "world/entity_inspector.h"

#include <string>
#include <string_view>
#include <utility>

#include <SDL3/SDL.h>

#include "ro/core/log.h"

namespace moonclient {
namespace {

// LA SOURCE D'UN PNJ, telle que le serveur la range dans la fiche : la clé, et
// le seul schéma qu'on accepte d'ouvrir. ⚠ L'ADRESSE VIENT DU SERVEUR et part au
// système : tout ce qui n'est pas une adresse de VSCode est ignoré.
constexpr std::string_view kSourceUrlKey = "Source VSCode";
constexpr std::string_view kSourceUrlScheme = "vscode://";

using ro::ui::EntityInspectorPhase;

[[nodiscard]] EntityInspectorPhase PhaseOf(ro::net::EntityPropsStatus status) {
  switch (status) {
    case ro::net::EntityPropsStatus::kFound:
      return EntityInspectorPhase::kReady;
    case ro::net::EntityPropsStatus::kDenied:
      return EntityInspectorPhase::kDenied;
    case ro::net::EntityPropsStatus::kMissing:
      break;
  }
  return EntityInspectorPhase::kMissing;
}

// L'adresse ouvrable que porte la fiche, ou une chaîne vide.
[[nodiscard]] std::string SourceUrlOf(const ro::net::EntityPropsReply& reply) {
  for (const ro::net::EntityProp& prop : reply.props) {
    if (prop.key == kSourceUrlKey && prop.value.starts_with(kSourceUrlScheme)) {
      return prop.value;
    }
  }
  return {};
}

void OpenSource(const std::string& url) {
  if (!SDL_OpenURL(url.c_str())) {
    ro::core::LogWarning("inspecteur : {} n'a pas pu s'ouvrir ({})", url, SDL_GetError());
  }
}

}  // namespace

void EntityInspector::Open(ro::ui::EntityInspectorWindowState& state, std::uint32_t gid,
                           std::string subject, std::string_view map_name, std::uint32_t now_ms) {
  gid_ = gid;
  map_name_ = map_name;
  view_ = ro::ui::EntityInspectorView{};
  view_.subject = std::move(subject);
  Ask(now_ms);
  state.open = true;
  state.raise = true;
}

ro::net::FrameOutcome EntityInspector::ApplyFrame(const ro::net::Frame& frame) {
  const std::optional<ro::net::EntityPropsReply> reply = ro::net::ReadEntityProps(frame);
  if (!reply.has_value()) {
    return frame.opcode == ro::net::kEntityPropsReplyOpcode ? ro::net::FrameOutcome::kUndecodable
                                                            : ro::net::FrameOutcome::kUnhandled;
  }
  const bool asked_source = source_gid_ != 0 && reply->gid == source_gid_;
  if (asked_source) {
    source_gid_ = 0;
    if (const std::string url = SourceUrlOf(*reply); !url.empty()) {
      OpenSource(url);
    } else {
      // Refus, PNJ disparu, ou serveur qui ne sait pas où est le fichier.
      ro::core::LogWarning("inspecteur : le serveur ne donne aucune source pour le PNJ {}",
                           reply->gid);
    }
  }
  if (gid_ == 0 || reply->gid != gid_) {
    return asked_source ? ro::net::FrameOutcome::kApplied : ro::net::FrameOutcome::kIgnored;
  }
  Note(*reply);
  return ro::net::FrameOutcome::kApplied;
}

void EntityInspector::AskSource(ro::net::Connection& link, std::uint32_t npc_id) {
  if (auto sent = ro::net::RequestEntityProps(link, npc_id); !sent) {
    ro::core::LogWarning("inspecteur : demande de source non émise — {}",
                         ro::core::Describe(sent.error()));
    return;
  }
  source_gid_ = npc_id;
}

void EntityInspector::Note(const ro::net::EntityPropsReply& reply) {
  if (gid_ == 0 || reply.gid != gid_) {
    return;
  }
  view_.phase = PhaseOf(reply.status);
  view_.rows.clear();
  view_.source_url = SourceUrlOf(reply);
  for (const ro::net::EntityProp& prop : reply.props) {
    // L'adresse de la source devient le bouton, pas une ligne du tableau.
    if (prop.key == kSourceUrlKey) {
      continue;
    }
    view_.rows.push_back(ro::ui::EntityInspectorRow{.key = prop.key, .value = prop.value});
  }
}

void EntityInspector::Advance(ro::ui::EntityInspectorWindowState& state,
                              const ro::ui::EntityInspectorAnswer& answer,
                              std::string_view map_name, std::uint32_t now_ms) {
  if (gid_ == 0) {
    state.open = false;
    return;
  }
  if (!state.open || map_name != map_name_) {
    state.open = false;
    Forget();
    return;
  }
  if (answer.refresh && view_.phase != EntityInspectorPhase::kAsking) {
    Ask(now_ms);
  }
  if (answer.open_source && !view_.source_url.empty()) {
    OpenSource(view_.source_url);
  }
  if (view_.phase == EntityInspectorPhase::kAsking &&
      now_ms - asked_ms_ >= kEntityInspectorWaitMs) {
    view_.phase = EntityInspectorPhase::kSilent;
  }
}

std::optional<std::uint32_t> EntityInspector::TakeRequest() {
  return std::exchange(pending_request_, std::nullopt);
}

void EntityInspector::SendRequest(ro::net::Connection& link) {
  const std::optional<std::uint32_t> gid = TakeRequest();
  if (!gid.has_value()) {
    return;
  }
  if (auto sent = ro::net::RequestEntityProps(link, *gid); !sent) {
    ro::core::LogWarning("inspecteur : demande non émise — {}", ro::core::Describe(sent.error()));
  }
}

void EntityInspector::Ask(std::uint32_t now_ms) {
  pending_request_ = gid_;
  asked_ms_ = now_ms;
  view_.phase = EntityInspectorPhase::kAsking;
  view_.rows.clear();
}

void EntityInspector::Forget() {
  gid_ = 0;
  map_name_.clear();
  pending_request_.reset();
  view_ = ro::ui::EntityInspectorView{};
}

}  // namespace moonclient
