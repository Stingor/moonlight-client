#include "game/armory_bug_report.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>
#include <format>
#include <optional>
#include <string>
#include <string_view>

#include "ro/core/i18n.h"
#include "ro/core/text.h"

namespace moonclient {
namespace {

using ro::ui::ArmorySetView;
using ro::ui::ArmoryTab;
using ro::ui::ArmoryView;
using ro::ui::ArmoryWindowState;

// La recherche, un nom de set et le verdict, en octets avant échappement. ⚠ LE
// CONTEXTE TIENT EN UN KILO-OCTET CÔTÉ SERVEUR : aucun texte n'y entre entier.
constexpr std::size_t kSearchBytes = 24;
constexpr std::size_t kSetNameBytes = 24;
constexpr std::size_t kNoticeBytes = 80;
// Une énumération facultative absente, dans le JSON.
constexpr int kNoChoice = -1;

[[nodiscard]] const char* TabWord(ArmoryTab tab) {
  switch (tab) {
    case ArmoryTab::kSets:
      return "sets";
    case ArmoryTab::kPieces:
      return "pieces";
    case ArmoryTab::kOnMe:
      return "on_me";
    case ArmoryTab::kLooks:
      return "looks";
    case ArmoryTab::kJournal:
      return "journal";
  }
  return "?";
}

// Le titre de l'onglet, tel que sa barre l'écrit.
[[nodiscard]] const char* TabTitle(ArmoryTab tab) {
  switch (tab) {
    case ArmoryTab::kSets:
      return ro::core::Tr("Sets");
    case ArmoryTab::kPieces:
      return ro::core::Tr("Pièces");
    case ArmoryTab::kOnMe:
      return ro::core::Tr("Sur moi");
    case ArmoryTab::kLooks:
      return ro::core::Tr("Costumes");
    case ArmoryTab::kJournal:
      return ro::core::Tr("Journal");
  }
  return "";
}

template <typename Choice>
[[nodiscard]] int ChoiceOrNone(const std::optional<Choice>& choice) {
  return choice.has_value() ? static_cast<int>(*choice) : kNoChoice;
}

// La fiche ouverte, si son set est encore dans la vue.
[[nodiscard]] const ArmorySetView* OpenSet(const ArmoryWindowState& window,
                                           const ArmoryView& view) {
  if (!window.open_set.has_value()) {
    return nullptr;
  }
  const auto found =
      std::find_if(view.sets.begin(), view.sets.end(),
                   [&window](const ArmorySetView& set) { return set.set_no == *window.open_set; });
  return found != view.sets.end() ? &*found : nullptr;
}

// L'onglet Sets : la grille et ses comptes, ou la fiche ouverte.
[[nodiscard]] std::string SetsFields(const ArmoryWindowState& window, const ArmoryView& view) {
  std::string fields = std::format(R"("sets_tab":{{"wearable_only":{},"shown":{},"hidden":{},)",
                                   JsonFlag(window.sets_wearable_only), window.set_order.size(),
                                   window.set_order_hidden);
  const ArmorySetView* set = OpenSet(window, view);
  if (set == nullptr) {
    fields += R"("open_set":null})";
    return fields;
  }
  fields += std::format(R"("open_set":{{"set_no":{},"name":"{}","kind":{},"layer":{},"locked":{},)"
                        R"("job_here":{},"wearable_here":{},"pending":{},"places":{}}})",
                        set->set_no, JsonClipped(set->name, kSetNameBytes),
                        static_cast<int>(set->kind), static_cast<int>(window.sheet_layer),
                        JsonFlag(set->locked), JsonFlag(set->job_here),
                        JsonFlag(set->wearable_here), JsonFlag(set->pending), set->places.size());
  if (window.picker.place.has_value()) {
    fields +=
        std::format(R"(,"picker":{{"set_no":{},"layer":{},"place":{}}})", window.picker.set_no,
                    static_cast<int>(window.picker.layer), *window.picker.place);
  }
  fields += '}';
  return fields;
}

// L'onglet Pièces : les filtres, le tri et ce qu'il en reste.
[[nodiscard]] std::string PiecesFields(const ArmoryWindowState& window) {
  return std::format(R"("pieces_tab":{{"family":{},"equipment_only":{},"wearable_only":{},)"
                     R"("outside_sets_only":{},"favorites_only":{},"sort":{},"descending":{},)"
                     R"("grouped":{},"grid":{},"rows":{},"filtered_total":{}}})",
                     ChoiceOrNone(window.family), JsonFlag(window.equipment_only),
                     JsonFlag(window.wearable_only), JsonFlag(window.outside_sets_only),
                     JsonFlag(window.favorites_only), static_cast<int>(window.sort),
                     JsonFlag(window.sort_descending), JsonFlag(window.group_alike),
                     JsonFlag(window.pieces_grid), window.order.size(), window.filtered_total);
}

// L'onglet Sur moi : ses comptes, et le tri de ses en-têtes.
[[nodiscard]] std::string OnMeFields(const ArmoryWindowState& window) {
  return std::format(
      R"("on_me_tab":{{"total":{},"worn":{},"rows":{},"grouped":{},"sort":{},"descending":{}}})",
      window.on_me_total, window.on_me_worn, window.on_me_order.size(),
      JsonFlag(window.group_alike), ChoiceOrNone(window.on_me_header.key),
      JsonFlag(window.on_me_header.descending));
}

// L'onglet des costumes : les filtres et le bilan de la collection.
[[nodiscard]] std::string LooksFields(const ArmoryWindowState& window, const ArmoryView& view) {
  const ro::ui::ArmoryLooksState& looks = window.looks;
  return std::format(R"("looks_tab":{{"served":{},"ownership":{},"slot":{},"sort":{},"rows":{},)"
                     R"("acquired":{},"total":{}}})",
                     JsonFlag(view.looks != nullptr), static_cast<int>(looks.ownership),
                     ChoiceOrNone(looks.slot), static_cast<int>(looks.sort), looks.order.size(),
                     looks.tally.acquired, looks.tally.total);
}

[[nodiscard]] std::string TabFields(const ArmoryWindowState& window, const ArmoryView& view) {
  switch (window.tab) {
    case ArmoryTab::kSets:
      return SetsFields(window, view);
    case ArmoryTab::kPieces:
      return PiecesFields(window);
    case ArmoryTab::kOnMe:
      return OnMeFields(window);
    case ArmoryTab::kLooks:
      return LooksFields(window, view);
    case ArmoryTab::kJournal:
      return std::format(R"("journal_tab":{{"served":{}}})", JsonFlag(view.journal != nullptr));
  }
  return R"("tab_fields":null)";
}

}  // namespace

BugReportContext ArmoryBugReport(const ArmoryWindowState& window, const ArmoryView& view) {
  const std::string_view search(window.search);
  std::string fields = std::format(
      R"("armory":{{"tab":"{}","search":"{}","loading":{},"blocked":{},"unheld":{},)"
      R"("incomplete":{},"retry_offered":{},"organize":{},"pieces":{},"bag_items":{},)"
      R"("sets":{},"capacity":{{"pieces":{},"costumes":{},"sets":{},"known":{}}},)"
      R"("unworn":{},)",
      TabWord(window.tab), JsonClipped(search, kSearchBytes), JsonFlag(view.loading),
      JsonFlag(view.blocked), JsonFlag(view.unheld), JsonFlag(view.incomplete),
      JsonFlag(view.retry_offered), JsonFlag(view.organize), view.pieces.size(),
      view.bag_items.size(), view.sets.size(), view.piece_capacity, view.costume_capacity,
      view.set_capacity, JsonFlag(view.shelves_known), view.unworn_count);
  fields += TabFields(window, view);
  // La question « combien » d'un geste groupé, quand elle est posée.
  if (!window.group_entries.empty()) {
    fields +=
        std::format(R"(,"group":{{"take":{},"entries":{},"amount":{}}})",
                    JsonFlag(window.group_take), window.group_entries.size(), window.group_amount);
  }
  if (!view.notice.empty()) {
    fields += std::format(R"(,"notice":{{"text":"{}","refusal":{}}})",
                          JsonClipped(view.notice, kNoticeBytes),
                          JsonFlag(view.notice_tone == ro::ui::ArmoryTone::kRefusal));
  }
  fields += '}';

  // Le libellé : la fiche ouverte, sinon la recherche, sinon l'onglet.
  std::array<char, kBugReportLabelBytes> label{};
  const ArmorySetView* set = window.tab == ArmoryTab::kSets ? OpenSet(window, view) : nullptr;
  if (set != nullptr) {
    std::snprintf(label.data(), label.size(), ro::core::Tr("Armurerie : set « %s »"),
                  std::string(ro::core::Utf8Prefix(set->name, kSetNameBytes)).c_str());
  } else if (!search.empty()) {
    std::snprintf(label.data(), label.size(), ro::core::Tr("Armurerie : recherche « %s »"),
                  std::string(ro::core::Utf8Prefix(search, kSearchBytes)).c_str());
  } else {
    std::snprintf(label.data(), label.size(), ro::core::Tr("Armurerie : onglet %s"),
                  TabTitle(window.tab));
  }
  return FieldsBugReport(label.data(), fields);
}

}  // namespace moonclient
