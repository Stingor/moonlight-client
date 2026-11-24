#include "game/staff_trace_stage.h"

#include <string>
#include <string_view>
#include <utility>

#include "ro/core/i18n.h"
#include "ro/net/player_settings.h"
#include "ro/sim/world.h"

#include "game/braces_filled.h"

namespace moonclient {

namespace {

// Les cases de l'établi et le fil portent les mêmes bits.
static_assert(ro::ui::kTraceFamilyQuests == ro::net::kStaffTraceQuests);
static_assert(ro::ui::kTraceFamilyPermanent == ro::net::kStaffTracePermanent);
static_assert(ro::ui::kTraceFamilyTemporary == ro::net::kStaffTraceTemporary);
static_assert(ro::ui::kTraceFamilyNpc == ro::net::kStaffTraceNpc);

using ro::net::StaffTraceKind;
using ro::net::StaffTraceNotice;
using ro::net::StaffTraceScope;
using ro::net::StaffTraceSource;

[[nodiscard]] std::string_view ScopeLabel(StaffTraceScope scope) {
  switch (scope) {
    case StaffTraceScope::kCharacter:
      return ro::core::Tr("perso");
    case StaffTraceScope::kAccount:
      return ro::core::Tr("compte");
    case StaffTraceScope::kGlobal:
      return ro::core::Tr("compte global");
    case StaffTraceScope::kTemporary:
      return ro::core::Tr("temporaire");
    case StaffTraceScope::kNpc:
      return ro::core::Tr("PNJ");
    case StaffTraceScope::kInstance:
      return ro::core::Tr("instance");
    case StaffTraceScope::kNone:
      break;
  }
  return ro::core::Tr("variable");
}

[[nodiscard]] std::string_view QuestStateLabel(std::int64_t state) {
  switch (state) {
    case ro::net::kStaffTraceQuestAbsent:
      return ro::core::Tr("absente");
    case ro::net::kStaffTraceQuestInactive:
      return ro::core::Tr("inactive");
    case ro::net::kStaffTraceQuestActive:
      return ro::core::Tr("active");
    case ro::net::kStaffTraceQuestComplete:
      return ro::core::Tr("achevée");
    default:
      return "?";
  }
}

// D'où vient le changement : le PNJ et sa fonction, la commande, ou le serveur.
[[nodiscard]] std::string OriginOf(const StaffTraceNotice& notice) {
  std::string origin;
  if (notice.source == StaffTraceSource::kCommand) {
    origin = ro::core::Tr("commande");
  } else if (notice.source == StaffTraceSource::kServer) {
    origin = ro::core::Tr("serveur");
  }
  if (!notice.npc_name.empty()) {
    if (!origin.empty()) {
      origin += ", ";
    }
    origin += BracesFilled(ro::core::Tr("PNJ {}"), {notice.npc_name});
  }
  if (!notice.function_name.empty()) {
    origin += " · " + BracesFilled(ro::core::Tr("fonction {}"), {notice.function_name});
  }
  return origin;
}

// Une valeur telle qu'elle se lit : une chaîne entre guillemets, un entier tel quel.
[[nodiscard]] std::string ValueOf(const StaffTraceNotice& notice, bool after) {
  if (notice.is_string) {
    return "\"" + (after ? notice.after_text : notice.before_text) + "\"";
  }
  return std::to_string(after ? notice.after_num : notice.before_num);
}

}  // namespace

std::string StaffTraceLine(const StaffTraceNotice& notice) {
  const std::string origin = OriginOf(notice);
  switch (notice.kind) {
    case StaffTraceKind::kDropped:
      return BracesFilled(ro::core::Tr("[Trace] {} changements tus : plus de 200 par seconde."),
                          {std::to_string(notice.before_num)});
    case StaffTraceKind::kQuest:
      return BracesFilled(ro::core::Tr("[Trace] quête {} : {} -> {} — {}"),
                          {std::to_string(notice.quest_id), QuestStateLabel(notice.before_num),
                           QuestStateLabel(notice.after_num), origin});
    case StaffTraceKind::kVariable:
      break;
  }
  std::string name = notice.variable_name;
  if (notice.array_index != 0) {
    name += "[" + std::to_string(notice.array_index) + "]";
  }
  return BracesFilled(
      ro::core::Tr("[Trace] {} {} : {} -> {} — {}"),
      {ScopeLabel(notice.scope), name, ValueOf(notice, false), ValueOf(notice, true), origin});
}

bool RecordStaffTrace(const StaffTraceNotice& notice, bool staff, ro::sim::World& world,
                      std::uint32_t now_ms) {
  if (!staff) {
    return false;
  }
  world.RecordChat(ro::sim::ChatKind::kServer, ro::sim::ChatType::kStaffTrace, 0,
                   StaffTraceLine(notice), now_ms, kStaffTraceChatColor);
  return true;
}

void AdvanceStaffTrace(ro::ui::StaffToolsState& tools, ro::net::Connection& link,
                       ro::sim::World& world, bool staff) {
  const std::optional<std::uint8_t> asked = std::exchange(tools.trace_asked, std::nullopt);
  if (asked.has_value() && staff && link.is_open()) {
    const auto families = static_cast<std::uint8_t>(*asked & ro::net::kStaffTraceAll);
    ro::net::SendPlayerSetting(link, ro::net::kSettingStaffTrace, families);
    world.session().staff_trace = families;
  }
  tools.trace_families = world.session().staff_trace;
}

}  // namespace moonclient
