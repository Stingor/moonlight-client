// L'onglet « Atlas » du journal des quêtes : le filtre d'état, les régions et
// leurs lignes, et le détail d'une quête de l'atlas. Voir l'en-tête.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

#include <imgui.h>

#include "ro/core/i18n.h"
#include "ro/ui/chat_link_offer.h"
#include "ro/ui/skin_palette.h"
#include "ro/ui/skin_tooltip.h"
#include "ro/ui/skin_widgets.h"

#include "quest_window_parts.h"
#include "ui_scale.h"
#include "ui_text.h"

namespace ro::ui::quest_window {
namespace {

// ── LE FILTRE D'ÉTAT ────────────────────────────────────────────────────────

constexpr float kFilterGap = 3.0F;
// « Sur cette carte » se tient à l'écart des quatre états : il s'y ajoute, il
// n'en est pas un.
constexpr float kHereGap = 10.0F;

[[nodiscard]] const char* FilterLabel(QuestAtlasFilter filter) {
  switch (filter) {
    case QuestAtlasFilter::kAll:
      return core::Tr("Toutes");
    case QuestAtlasFilter::kToDo:
      return core::Tr("À faire");
    case QuestAtlasFilter::kInProgress:
      return core::Tr("En cours");
    case QuestAtlasFilter::kDone:
      return core::Tr("Faites");
  }
  return "";
}

// ── UNE RÉGION ET SES LIGNES ────────────────────────────────────────────────

constexpr float kRegionHeight = 24.0F;
constexpr float kRegionArrowLeft = 6.0F;
constexpr float kRegionTextLeft = 20.0F;
constexpr float kRegionTextGap = 6.0F;
constexpr float kRegionMarkSide = 10.0F;
constexpr ImU32 kRegionFill = IM_COL32(0xE4, 0xEA, 0xF5, 0xFF);
constexpr ImU32 kRegionHoverFill = IM_COL32(0xD5, 0xDF, 0xF1, 0xFF);

constexpr float kRowHeight = 40.0F;
constexpr float kRowIconTop = 5.0F;
constexpr float kRowTitleTop = 5.0F;
constexpr float kRowPlaceTop = 22.0F;

// LES PASTILLES D'ÉTAT, choisies pour du papier blanc.
constexpr ImU32 kInProgressFill = IM_COL32(0xD6, 0xE4, 0xFA, 0xFF);
constexpr ImU32 kInProgressInk = IM_COL32(0x22, 0x53, 0x95, 0xFF);
constexpr ImU32 kDoneFill = IM_COL32(0xD8, 0xEF, 0xDC, 0xFF);
constexpr ImU32 kDoneInk = IM_COL32(0x1E, 0x6B, 0x2E, 0xFF);

// ── LE DÉTAIL ───────────────────────────────────────────────────────────────

// Assez pour « En cours : 12 étapes sur 30 achevées » dans toute langue.
constexpr std::size_t kLineBytes = 160;

[[nodiscard]] bool Unfolded(const QuestWindowState& state, std::string_view key) {
  return std::ranges::find(state.unfolded_regions, key) != state.unfolded_regions.end();
}

void ToggleRegion(QuestWindowState& state, std::string_view key) {
  const auto found = std::ranges::find(state.unfolded_regions, key);
  if (found != state.unfolded_regions.end()) {
    state.unfolded_regions.erase(found);
  } else {
    state.unfolded_regions.emplace_back(key);
  }
}

// La pastille d'une quête en cours ou faite ; rien pour une quête à faire.
[[nodiscard]] const char* LookText(const QuestAtlasRowView& row) {
  switch (row.look) {
    case QuestAtlasLook::kToDo:
      return "";
    case QuestAtlasLook::kInProgress:
      return core::Tr("En cours");
    case QuestAtlasLook::kDone:
      return row.marked ? core::Tr("Faite (marquée)") : core::Tr("Faite");
  }
  return "";
}

// Rend la largeur de la pastille, zéro pour une quête à faire.
float PaintLook(const Painter& paint, float right, float top, const QuestAtlasRowView& row) {
  const char* const text = LookText(row);
  if (*text == '\0') {
    return 0.0F;
  }
  const bool done = row.look == QuestAtlasLook::kDone;
  const ImU32 fill = PaperColor(done ? kDoneFill : kInProgressFill);
  const float width = PillWidth(paint, text, kPillTextSize);
  static_cast<void>(PaintPill(paint, right - width, top, text, kPillTextSize, fill,
                              ReadableOn(PaperColor(done ? kDoneInk : kInProgressInk), fill)));
  return width;
}

void DrawRegionHeader(QuestWindowState& state, const QuestAtlasGroupView& group, bool open) {
  const ImVec2 corner = ImGui::GetCursorScreenPos();
  const Painter paint(ImGui::GetWindowDrawList(), corner, Scale());
  const float width = ArtWidth();
  ImGui::PushID(group.key.data(), group.key.data() + group.key.size());
  if (ImGui::InvisibleButton("##region", ImVec2(Px(width), Px(kRegionHeight)))) {
    ToggleRegion(state, group.key);
  }
  const bool hovered = ImGui::IsItemHovered();
  ImGui::PopID();
  paint.Fill(0.0F, 0.0F, width, kRegionHeight,
             PaperColor(hovered ? kRegionHoverFill : kRegionFill));
  paint.Fill(0.0F, kRegionHeight - kRulePixels, width, kRulePixels, PaperColor(kRuleColor));
  const ImU32 title_ink = PaperInk(kRowTitleText);
  const float text_top = std::trunc((kRegionHeight - paint.TextHeight(kRowTitleSize)) * 0.5F);
  quest_paint::PaintFoldMark(paint, kRegionArrowLeft, (kRegionHeight - kRegionMarkSide) * 0.5F,
                             kRegionMarkSide, !open, title_ink, 0);
  std::array<char, kLineBytes> count{};
  std::snprintf(count.data(), count.size(), "(%zu)", group.rows.size());
  const float count_width = paint.TextWidth(count.data(), kRowTitleSize);
  const std::string label = quest_paint::FitToWidth(
      paint, group.label, kRowTitleSize, true,
      width - kRegionTextLeft - kRegionTextGap - count_width - kRowRightPad);
  paint.Text(kRegionTextLeft, text_top, label, kRowTitleSize, title_ink, true);
  paint.Text(kRegionTextLeft + paint.TextWidth(label, kRowTitleSize, true) + kRegionTextGap,
             text_top, count.data(), kRowTitleSize, FaintInk());
}

void DrawAtlasRow(QuestWindowState& state, const QuestAtlasRowView& row, const QuestArt& art,
                  QuestWindowAction& action) {
  const ImVec2 corner = ImGui::GetCursorScreenPos();
  const Painter paint(ImGui::GetWindowDrawList(), corner, Scale());
  const float width = ArtWidth();
  const bool selected = state.selected_atlas == row.entry_id;
  const bool visible = ImGui::IsRectVisible(paint.At(0.0F, 0.0F), paint.At(width, kRowHeight));
  if (visible) {
    PaintRowBack(paint, art, width, kRowHeight, selected,
                 Pointed(paint, 0.0F, 0.0F, width, kRowHeight));
  }
  ImGui::PushID(static_cast<int>(row.entry_id));
  if (ImGui::InvisibleButton("##atlas", ImVec2(Px(width), Px(kRowHeight)))) {
    state.selected_atlas = row.entry_id;
  }
  if (OfferChatLink(true)) {
    action.share = QuestShareAsk{.quest_id = row.entry_id};
  }
  if (state.scroll_to_selected && selected) {
    ImGui::ScrollToItem(ImGuiScrollFlags_KeepVisibleCenterY);
  }
  if (ImGui::IsItemHovered() && !row.icon_label.empty() &&
      Pointed(paint, kRowIconLeft, kRowIconTop, kIconWidth, kIconHeight)) {
    SkinTooltipFormat("%s", Owned(row.icon_label).c_str());
  }
  ImGui::PopID();
  if (!visible) {
    return;
  }
  PaintFitted(paint, row.icon, kRowIconLeft, kRowIconTop, kIconWidth, kIconHeight);
  const float right = width - kRowRightPad;
  const float pill_top =
      kRowTitleTop +
      std::trunc((paint.TextHeight(kRowTitleSize) - PillHeight(paint, kPillTextSize)) * 0.5F);
  const float pill_width = PaintLook(paint, right, pill_top, row);
  const float title_room =
      right - kRowTextLeft - (pill_width > 0.0F ? pill_width + kRowColumnGap : 0.0F);
  paint.Text(kRowTextLeft, kRowTitleTop,
             quest_paint::FitToWidth(paint, row.title, kRowTitleSize, true, title_room),
             kRowTitleSize, PaperInk(kRowTitleText), true);
  paint.Text(kRowTextLeft, kRowPlaceTop,
             quest_paint::FitToWidth(paint, row.place, kRowTextSize, false, right - kRowTextLeft),
             kRowTextSize, FaintInk());
}

// UNE CHASSE DE L'ATLAS : son monstre, avec les gestes de tout lien de monstre,
// puis combien en abattre.
void DrawAtlasHunt(const QuestAtlasHuntView& hunt, std::size_t rank, QuestWindowAction& action,
                   PaneRequests& requests) {
  ImGui::PushID(static_cast<int>(rank));
  const std::string name = Owned(hunt.mob_name);
  ColoredText(ImGui::GetStyleColorVec4(ImGuiCol_TextLink), name.c_str());
  const bool hovered = ImGui::IsItemHovered();
  DecorateLink(hovered);
  if (hovered) {
    action.item.hovered_id = hunt.mob_id;
    action.item.hovered_kind = ChatLinkKind::kMonster;
    action.item.hovered_token = 0;
    action.item.hovering = true;
  }
  if (hovered && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
    if (ImGui::GetIO().KeyShift) {
      action.item.gesture = ChatLinkGesture::kRepost;
      action.item.kind = ChatLinkKind::kMonster;
      action.item.item_id = hunt.mob_id;
      action.item.token = 0;
    } else {
      action.open_monster = hunt.mob_id;
    }
  }
  if (hovered && ImGui::IsMouseReleased(ImGuiMouseButton_Right)) {
    requests.reward_menu = ItemLinkMenu{
        .armed = true, .kind = ChatLinkKind::kMonster, .item_id = hunt.mob_id, .label = name};
  }
  std::array<char, kLineBytes> count{};
  std::snprintf(count.data(), count.size(), "\xC3\x97 %u", static_cast<unsigned>(hunt.count));
  ImGui::SameLine();
  ColoredParagraph(FaintInk(), count.data());
  ImGui::PopID();
}

// L'ÉTAT DE LA QUÊTE pour ce personnage, en une ligne.
[[nodiscard]] std::string StandingText(const QuestAtlasRowView& row) {
  std::array<char, kLineBytes> line{};
  switch (row.look) {
    case QuestAtlasLook::kToDo:
      return core::Tr("À faire");
    case QuestAtlasLook::kInProgress:
      std::snprintf(line.data(), line.size(),
                    core::Tr("En cours : %zu étape(s) sur %zu achevée(s)"), row.steps_done,
                    row.steps);
      return line.data();
    case QuestAtlasLook::kDone:
      return row.marked ? core::Tr("Faite, d'après votre marque") : core::Tr("Faite");
  }
  return {};
}

// « DÉJÀ FAITE » : le serveur ne sait pas toujours qu'une quête est faite. La
// marque reste à ce client, pour ce personnage.
void DrawMarkButton(const QuestAtlasRowView& row, const SkinArt& skin, QuestWindowAction& action) {
  if (!row.markable) {
    return;
  }
  if (SkinSmallButton(row.marked ? core::Tr("Pas encore faite") : core::Tr("Déjà faite"), skin)) {
    action.atlas_mark = QuestAtlasMark{.entry_id = row.entry_id, .marked = !row.marked};
  }
  SkinTooltip(row.marked ? core::Tr("Ôter votre marque : la quête redevient à faire")
                         : core::Tr("Le serveur ne sait pas toujours qu'une quête est faite. "
                                    "Cette marque reste sur cet ordinateur, pour ce personnage."));
}

[[nodiscard]] ImU32 StandingInk(QuestAtlasLook look) {
  switch (look) {
    case QuestAtlasLook::kToDo:
      return FaintInk();
    case QuestAtlasLook::kInProgress:
      return PaperInk(kInProgressInk);
    case QuestAtlasLook::kDone:
      return ToneInk(SkinTone::kGood);
  }
  return FaintInk();
}

[[nodiscard]] bool SamePlace(const std::optional<QuestNpcView>& left,
                             const std::optional<QuestNpcView>& right) {
  return left.has_value() && right.has_value() && left->map_name == right->map_name &&
         left->cell_x == right->cell_x && left->cell_y == right->cell_y;
}

// LES ÉTAPES DE LA QUÊTE, une par bouton radio : le choix montre la sienne
// dessous. L'état de chacune suit son titre.
void DrawAtlasSteps(QuestWindowState& state, const QuestAtlasRowView& row, const SkinArt& skin) {
  SectionHeading(core::Tr("Étapes"));
  std::array<char, kLineBytes> line{};
  for (std::size_t rank = 0; rank < row.step_list.size(); ++rank) {
    const QuestAtlasStepView& step = row.step_list[rank];
    ImGui::PushID(static_cast<int>(step.quest_id));
    std::snprintf(line.data(), line.size(), "%zu. %s", rank + 1, Owned(step.title).c_str());
    if (SkinRadio(line.data(), step.quest_id == row.shown_step, skin)) {
      state.selected_atlas_step = step.quest_id;
    }
    if (step.bypassed) {
      ImGui::SameLine();
      ColoredParagraph(FaintInk(), core::Tr("non empruntée"));
      SkinTooltip(core::Tr("Une autre fin de la quête a été prise : celle-ci ne sera pas posée."));
    } else if (step.look != QuestAtlasLook::kToDo) {
      ImGui::SameLine();
      ColoredParagraph(StandingInk(step.look), step.look == QuestAtlasLook::kDone
                                                   ? core::Tr("faite")
                                                   : core::Tr("en cours"));
    }
    ImGui::PopID();
  }
}

// L'ÉTAPE MONTRÉE : tout ce que l'on en sait, chaque lieu, monstre et item
// cliquable. Une quête d'une seule étape n'en répète ni le titre ni le PNJ.
void DrawAtlasStep(const QuestAtlasRowView& row, bool staff_tools, const SkinArt& skin,
                   QuestWindowAction& action, PaneRequests& requests) {
  if (row.step == nullptr) {
    return;
  }
  const QuestRowView& step = *row.step;
  const bool several = row.step_list.size() > 1;
  ImGui::PushID("##etape");
  if (several) {
    const auto shown =
        std::ranges::find(row.step_list, row.shown_step, &QuestAtlasStepView::quest_id);
    std::array<char, kLineBytes> line{};
    std::snprintf(line.data(), line.size(), core::Tr("Étape %zu sur %zu"),
                  static_cast<std::size_t>(shown - row.step_list.begin()) + 1,
                  row.step_list.size());
    SectionHeading(line.data());
    BoldText(step.title, PaperInk(kDetailTitleText), ImGui::GetContentRegionAvail().x);
  }
  if (!step.summary.empty()) {
    ColoredParagraph(FaintInk(), step.summary);
  }
  if (row.shown_step != row.entry_id) {
    ImGui::PushID("##poseur");
    DrawNpc(row.step_giver, staff_tools, skin, action, core::Tr("Donnée par :"));
    ImGui::PopID();
  }
  // LE PNJ DU CATALOGUE ne se répète pas quand il est celui qui la pose.
  const std::optional<QuestNpcView>& giver =
      row.shown_step != row.entry_id ? row.step_giver : row.npc;
  if (!SamePlace(step.npc, giver)) {
    DrawNpc(step.npc, staff_tools, skin, action);
  }
  DrawNpc(step.place, staff_tools, skin, action);
  if (row.journal_quest_id == row.shown_step && several) {
    if (SkinSmallButton(core::Tr("Voir au journal"), skin)) {
      action.open_quest = row.shown_step;
    }
    SkinTooltip(core::Tr("L'étape en cours, dans l'onglet de vos quêtes"));
  }
  if (step.chain_entry_id != 0) {
    if (SkinSmallButton(core::Tr("Voir dans les recommandées"), skin)) {
      action.open_chain_step = QuestChainStepAsk{.entry_id = step.chain_entry_id,
                                                 .step_key = std::string(step.chain_step_key)};
    }
    SkinTooltip(core::Tr("L'étape du parcours recommandé qui porte cette quête."));
  }
  if (staff_tools) {
    if (SkinSmallButton(core::Tr("Modifier"), skin)) {
      action.edit_quest = step.quest_id;
    }
    SkinTooltip(
        core::Tr("Retoucher le titre, le résumé et la description de cette quête, "
                 "balises comprises."));
  }
  if (!row.hunts.empty()) {
    SectionHeading(core::Tr("À chasser"));
    for (std::size_t rank = 0; rank < row.hunts.size(); ++rank) {
      DrawAtlasHunt(row.hunts[rank], rank, action, requests);
    }
  }
  DrawRewards(step, action, requests);
  if (!step.description.empty()) {
    SectionHeading(core::Tr("Description"));
    DrawMarkedLines("##atlas_description", step.description, action, requests);
  }
  ImGui::PopID();
}

}  // namespace

void DrawWikiButton(std::string_view address, bool whole_episode, const SkinArt& skin,
                    QuestWindowAction& action) {
  if (address.empty()) {
    return;
  }
  // ⚠ PAR L'ADRESSE SUIVIE DU JOURNAL : le guichet qui ouvre les liens d'une
  // description décide seul qu'elle s'ouvre, et en garde les gardes.
  if (SkinSmallButton(core::Tr("iRO Wiki"), skin)) {
    action.followed_address = std::string(address);
  }
  SkinTooltip(whole_episode ? core::Tr("La page de son épisode sur iRO Wiki, en anglais")
                            : core::Tr("Sa page sur iRO Wiki, en anglais"));
}

void DrawAtlasFilterRow(QuestWindowState& state, const SkinArt& skin) {
  for (std::size_t rank = 0; rank < kQuestAtlasFilterCount; ++rank) {
    if (rank > 0) {
      ImGui::SameLine(0.0F, Px(kFilterGap));
    }
    const auto filter = static_cast<QuestAtlasFilter>(rank);
    if (SkinSmallToggleButton(FilterLabel(filter), state.atlas_filter == filter, skin)) {
      state.atlas_filter = filter;
    }
  }
  SkinTooltip(core::Tr("Ce que le serveur sait de vos quêtes achevées"));
  ImGui::SameLine(0.0F, Px(kHereGap));
  if (SkinSmallToggleButton(core::Tr("Sur cette carte"), state.atlas_here, skin)) {
    state.atlas_here = !state.atlas_here;
  }
  SkinTooltip(core::Tr("Seulement les quêtes dont le PNJ à voir est sur la carte où vous êtes."));
}

void DrawAtlasRows(QuestWindowState& state, const QuestWindowView& view, const QuestArt& art,
                   QuestWindowAction& action) {
  if (!view.atlas_problem.empty()) {
    DrawEmptyText(Owned(view.atlas_problem).c_str());
    return;
  }
  if (view.atlas_groups.empty()) {
    DrawEmptyText(core::Tr("Aucune quête de l'atlas ne correspond."));
    return;
  }
  // UNE RECHERCHE DÉPLIE TOUT : on cherche une quête, pas une région. « Sur
  // cette carte » de même : il reste peu de lignes.
  const bool searching = state.search[0] != '\0' || state.atlas_here;
  for (const QuestAtlasGroupView& group : view.atlas_groups) {
    // LA QUÊTE À AMENER EN VUE DÉPLIE SA RÉGION.
    if (state.scroll_to_selected && !Unfolded(state, group.key) &&
        std::ranges::any_of(group.rows, [&](const QuestAtlasRowView& row) {
          return row.entry_id == state.selected_atlas;
        })) {
      ToggleRegion(state, group.key);
    }
    const bool open = searching || Unfolded(state, group.key);
    DrawRegionHeader(state, group, open);
    if (!open) {
      continue;
    }
    for (const QuestAtlasRowView& row : group.rows) {
      DrawAtlasRow(state, row, art, action);
    }
  }
}

void DrawAtlasDetail(QuestWindowState& state, const QuestAtlasRowView& row, bool staff_tools,
                     const SkinArt& skin, QuestWindowAction& action, PaneRequests& requests) {
  ImGui::PushFont(nullptr, kDetailTitleSize);
  BoldText(row.title, PaperInk(kDetailTitleText), ImGui::GetContentRegionAvail().x);
  ImGui::PopFont();
  ImGui::Dummy(ImVec2(0.0F, Px(kBlockGap)));
  ImGui::PushFont(nullptr, kDetailBodySize);
  ImGui::PushStyleColor(ImGuiCol_Text, BodyInk());
  std::array<char, kLineBytes> line{};
  if (row.icon_label.empty()) {
    std::snprintf(line.data(), line.size(), core::Tr("%zu étape(s)"), row.steps);
  } else {
    std::snprintf(line.data(), line.size(), core::Tr("%s · %zu étape(s)"),
                  Owned(row.icon_label).c_str(), row.steps);
  }
  ColoredParagraph(FaintInk(), line.data());
  ColoredParagraph(StandingInk(row.look), StandingText(row));
  DrawMarkButton(row, skin, action);
  if (row.journal_quest_id != 0) {
    if (SkinSmallButton(core::Tr("Voir au journal"), skin)) {
      action.open_quest = row.journal_quest_id;
    }
    SkinTooltip(core::Tr("L'étape en cours, dans l'onglet de vos quêtes"));
  }
  if (!row.wiki_address.empty() && row.journal_quest_id != 0) {
    ImGui::SameLine();
  }
  DrawWikiButton(row.wiki_address, row.wiki_whole_episode, skin, action);
  ImGui::Dummy(ImVec2(0.0F, Px(kBlockGap)));
  DrawNpc(row.npc, staff_tools, skin, action);
  if (row.step_list.size() > 1) {
    DrawAtlasSteps(state, row, skin);
  }
  DrawAtlasStep(row, staff_tools, skin, action, requests);
  ImGui::PopStyleColor();
  ImGui::PopFont();
}

}  // namespace ro::ui::quest_window
