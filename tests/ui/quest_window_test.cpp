// LE JOURNAL DES QUÊTES, dessiné hors écran : une vue vide, un catalogue
// manquant, une quête complète au détail ; le clic sur une ligne, sur le
// cadenas, sur la case de suivi, sur « Y aller », sur « S'y téléporter » du
// staff, l'onglet imposé par `app`,
// et « Tout oublier » confirmé par sa boîte.

#include "ro/ui/quest_window.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/render/skin_pieces.h"
#include "ro/ui/ui_context.h"

using ro::ui::QuestArt;
using ro::ui::QuestGroupView;
using ro::ui::QuestHistoryView;
using ro::ui::QuestHuntView;
using ro::ui::QuestRewardView;
using ro::ui::QuestRowView;
using ro::ui::QuestTab;
using ro::ui::QuestWindowAction;
using ro::ui::QuestWindowState;
using ro::ui::QuestWindowView;

namespace {

constexpr ro::ui::Viewport kViewport{.width_px = 1280.0F, .height_px = 720.0F};
constexpr float kFrameSeconds = 1.0F / 60.0F;
constexpr float kPlainPiecePixels = 8.0F;
constexpr int kSettleFrames = 4;
constexpr float kScanStep = 3.0F;
constexpr const char* kWindow = "quest_log";
constexpr std::uint32_t kPoringQuest = 1001;
constexpr std::uint32_t kLetterQuest = 1002;
constexpr std::uint32_t kPoring = 1002;
constexpr std::uint32_t kJellopy = 909;
constexpr std::uint32_t kPoster = 99;

// Une ligne de la liste, en pixels d'art : sa hauteur, puis le cadenas et la
// case « suivie » comptés depuis son bord droit, à mi-hauteur de la seconde
// ligne.
constexpr float kRowHeight = 46.0F;
constexpr float kLockFromRight = 18.0F;
constexpr float kTrackFromRight = 41.0F;
constexpr float kControlsMiddle = 30.0F;
constexpr float kIntoTitle = 60.0F;

[[nodiscard]] ro::ui::SkinArt PlainArt() {
  ro::ui::SkinArt art;
  for (std::size_t rank = 0; rank < ro::render::kSkinPieceCount; ++rank) {
    art.Set(static_cast<ro::render::SkinPiece>(rank),
            ro::ui::SkinImage{.id = 1, .width = kPlainPiecePixels, .height = kPlainPiecePixels});
  }
  return art;
}

struct QuestProbe {
  ro::ui::UiContext ui;
  ro::ui::SkinArt skin = PlainArt();
  QuestArt art;
  QuestWindowState state;
  std::array<QuestHuntView, 2> hunts = {
      QuestHuntView{.label = "Poring Lv.1~Lv.10", .killed = 7, .total = 10, .mob_id = kPoring},
      QuestHuntView{.label = "Monstres de la plaine", .killed = 4, .total = 4, .done = true}};
  std::vector<std::string> description = {
      "^FF0000Attention^000000 : les Porings mangent tout.",
      "Parlez à <NAVI>Rubalkabara<INFO>prt_fild03,365,255,0,000,0</INFO></NAVI>."};
  std::array<QuestRewardView, 1> rewards = {
      QuestRewardView{.item_id = kJellopy, .name = "Jellopy", .count = 20}};
  std::array<QuestRowView, 2> rows;
  std::array<QuestGroupView, 1> groups;
  std::array<QuestHistoryView, 1> history = {
      QuestHistoryView{.quest_id = 900, .title = "Ancienne quête", .left_at = "2026/10/06 16:40"}};
  std::array<ro::ui::QuestCategoryView, 2> categories = {
      ro::ui::QuestCategoryView{.key = "all", .label = "Toutes"},
      ro::ui::QuestCategoryView{.key = "normal", .label = "Épisodes"}};
  QuestWindowView view;

  QuestProbe() {
    state.open = true;
    rows[0] =
        QuestRowView{.quest_id = kPoringQuest,
                     .title = "Chasse aux Porings",
                     .summary = "Débarrassez la plaine",
                     .fresh = true,
                     .time_left = "2 h 13 min",
                     .urgent = true,
                     .progress = 0.8F,
                     .hunts = hunts,
                     .description = description,
                     .deadline = "2026/10/07 18:00",
                     .npc = ro::ui::QuestNpcView{.label = "Rubalkabara, prt_fild03 (365, 255)",
                                                 .map_name = "prt_fild03",
                                                 .cell_x = 365,
                                                 .cell_y = 255},
                     .reward_base_exp = "1 500",
                     .reward_job_exp = "900",
                     .reward_items = rewards};
    rows[1] = QuestRowView{.quest_id = kLetterQuest, .title = "La lettre", .active = false};
    groups[0] = QuestGroupView{.key = "all", .rows = rows};
    recommended[0] =
        ro::ui::QuestRecommendedView{.entry_id = kPoster,
                                     .title = "Épisode 15 : Phantasmagorica",
                                     .summary = "Une science qui dépasse Juperos",
                                     .fresh = true,
                                     .npc = ro::ui::QuestNpcView{.label = "moc_para01 (38, 175)",
                                                                 .map_name = "moc_para01",
                                                                 .cell_x = 38,
                                                                 .cell_y = 175},
                                     .blocks = blocks};
    view.tab_counts = {1, 1, 1, 1, 0};
  }

  // Une vue peuplée : un groupe sans en-tête, deux lignes.
  void Fill() {
    view.groups = groups;
    view.history = history;
    view.recommended = recommended;
    view.categories = categories;
  }

  std::vector<std::string> blocks = {"Rejoignez le groupe Eden.\nVenez vite !",
                                     "^3275f0Conditions^000000\nNiveau de base 140 ou plus"};
  std::array<ro::ui::QuestRecommendedView, 1> recommended;

  QuestWindowAction Frame() {
    ui.BeginFrame(kViewport, kFrameSeconds);
    QuestWindowAction action = ro::ui::DrawQuestWindow(state, view, art, skin);
    ui.EndFrame();
    return action;
  }

  void Settle() {
    for (int frame = 0; frame < kSettleFrames; ++frame) {
      static_cast<void>(Frame());
    }
  }
};

[[nodiscard]] ImGuiWindow* Window() { return ImGui::FindWindowByName(kWindow); }

// L'enfant de la fenêtre dont le nom porte `id`.
[[nodiscard]] ImGuiWindow* Child(std::string_view id) {
  for (ImGuiWindow* window : GImGui->Windows) {
    if (window->ParentWindow == Window() &&
        std::string_view(window->Name).find(id) != std::string_view::npos) {
      return window;
    }
  }
  return nullptr;
}

[[nodiscard]] bool Empty(const QuestWindowAction& action) {
  return !action.selected && !action.read_recommended && !action.toggle_active &&
         !action.toggle_tracked && !action.guide_to && !action.warp_to && !action.place_gesture &&
         !action.edit_quest && action.open_monster == 0 &&
         action.item.gesture == ro::ui::ChatLinkGesture::kNothing &&
         action.followed_address.empty() && !action.forget && !action.forget_all &&
         !action.show_tracker && !action.open_settings && !action.report_bug;
}

struct Click {
  QuestWindowAction pressed;
  QuestWindowAction released;
};

Click ClickAt(QuestProbe& probe, ImVec2 at) {
  ImGuiIO& io = ImGui::GetIO();
  io.AddMousePosEvent(at.x, at.y);
  static_cast<void>(probe.Frame());
  Click click;
  io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
  click.pressed = probe.Frame();
  io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
  click.released = probe.Frame();
  static_cast<void>(probe.Frame());
  return click;
}

// Balaie une fenêtre jusqu'à survoler l'élément `id`.
[[nodiscard]] std::optional<ImVec2> FindHovered(QuestProbe& probe, const ImGuiWindow& window,
                                                ImGuiID id) {
  ImGuiIO& io = ImGui::GetIO();
  for (float y = window.Pos.y + 1.0F; y < window.Pos.y + window.Size.y; y += kScanStep) {
    for (float x = window.Pos.x + 1.0F; x < window.Pos.x + window.Size.x; x += kScanStep * 2.0F) {
      io.AddMousePosEvent(x, y);
      static_cast<void>(probe.Frame());
      if (GImGui->HoveredId == id) {
        return ImVec2(x, y);
      }
    }
  }
  return std::nullopt;
}

// Un point d'une ligne de la liste : `rank` rangs plus bas, `from_right`
// pixels d'art depuis le bord droit (zéro : depuis la gauche, `x`).
[[nodiscard]] ImVec2 RowPoint(std::size_t rank, float x, float y, bool from_right) {
  const ImGuiWindow* list = Child("##quetes_liste");
  REQUIRE(list != nullptr);
  const float scale = ImGui::GetStyle().FontScaleMain;
  const float top = list->InnerRect.Min.y + (kRowHeight * static_cast<float>(rank) + y) * scale;
  const float left =
      from_right ? list->InnerRect.Max.x - x * scale : list->InnerRect.Min.x + x * scale;
  return {left, top};
}

}  // namespace

TEST_CASE("Quêtes : une vue vide se dessine sans rien demander", "[ui][quetes]") {
  QuestProbe probe;
  for (int frame = 0; frame < kSettleFrames; ++frame) {
    CHECK(Empty(probe.Frame()));
  }
  REQUIRE(Window() != nullptr);
  CHECK(Child("##quetes_liste") != nullptr);
  CHECK(Child("##quetes_detail") != nullptr);

  // Fermée, rien n'est soumis.
  QuestProbe closed;
  closed.state.open = false;
  closed.Settle();
  const ImGuiWindow* window = Window();
  CHECK_FALSE((window != nullptr && window->Active));
}

TEST_CASE("Quêtes : un catalogue manquant se dit, sur chaque onglet", "[ui][quetes]") {
  QuestProbe probe;
  probe.view.catalog_problem = "Le catalogue des quêtes manque (data\\yaml_files\\quests.yml).";
  probe.Fill();
  for (const QuestTab tab : ro::ui::kQuestTabOrder) {
    probe.state.tab = tab;
    probe.view.tab = tab;
    for (int frame = 0; frame < kSettleFrames; ++frame) {
      CHECK(Empty(probe.Frame()));
    }
    CHECK(probe.state.tab == tab);
  }
}

TEST_CASE("Quêtes : une quête complète se détaille, et « Y aller » guide vers son PNJ",
          "[ui][quetes]") {
  QuestProbe probe;
  probe.Fill();
  probe.state.selected = kPoringQuest;
  probe.view.selected = &probe.rows[0];
  for (int frame = 0; frame < kSettleFrames; ++frame) {
    CHECK(Empty(probe.Frame()));
  }
  ImGuiWindow* detail = Child("##quetes_detail");
  REQUIRE(detail != nullptr);
  const std::optional<ImVec2> go = FindHovered(probe, *detail, detail->GetID("Y aller"));
  REQUIRE(go.has_value());
  const Click click = ClickAt(probe, *go);
  const std::optional<ro::ui::RichPlace>& guide =
      click.released.guide_to.has_value() ? click.released.guide_to : click.pressed.guide_to;
  REQUIRE(guide.has_value());
  CHECK(guide->map == "prt_fild03");
  CHECK(guide->x == 365);
  CHECK(guide->y == 255);

  // L'HISTORIQUE GARDE LE PNJ : on y retourne pour refaire la quête.
  probe.state.tab = QuestTab::kHistory;
  probe.view.tab = QuestTab::kHistory;
  probe.Settle();
  ImGuiWindow* history_detail = Child("##quetes_detail");
  REQUIRE(history_detail != nullptr);
  const std::optional<ImVec2> history_go =
      FindHovered(probe, *history_detail, history_detail->GetID("Y aller"));
  REQUIRE(history_go.has_value());
  const Click history_click = ClickAt(probe, *history_go);
  const std::optional<ro::ui::RichPlace>& history_guide =
      history_click.released.guide_to.has_value() ? history_click.released.guide_to
                                                  : history_click.pressed.guide_to;
  REQUIRE(history_guide.has_value());
  CHECK(history_guide->map == "prt_fild03");
}

TEST_CASE("Quêtes : le lieu d'une quête se montre sous son PNJ, et « Y aller » vise la case",
          "[ui][quetes]") {
  QuestProbe probe;
  probe.Fill();
  probe.rows[0].place = ro::ui::QuestNpcView{.label = "ecl_tdun01 (60, 56)",
                                             .map_name = "ecl_tdun01",
                                             .cell_x = 60,
                                             .cell_y = 56,
                                             .cell = true};
  probe.state.selected = kPoringQuest;
  probe.view.selected = &probe.rows[0];
  probe.Settle();
  ImGuiWindow* detail = Child("##quetes_detail");
  REQUIRE(detail != nullptr);
  const ImGuiID place_go =
      ImGui::GetIDWithSeed("Y aller", nullptr, detail->GetID(ro::ui::kQuestPlaceRowId));
  const std::optional<ImVec2> go = FindHovered(probe, *detail, place_go);
  REQUIRE(go.has_value());
  const Click click = ClickAt(probe, *go);
  const std::optional<ro::ui::RichPlace>& guide =
      click.released.guide_to.has_value() ? click.released.guide_to : click.pressed.guide_to;
  REQUIRE(guide.has_value());
  CHECK(guide->map == "ecl_tdun01");
  CHECK(guide->x == 60);
  CHECK(guide->y == 56);
  CHECK(guide->target == ro::ui::RichPlaceTarget::kCell);
  CHECK_FALSE(guide->open_window);
  // Le PNJ garde son bouton, et le guidage vers lui.
  REQUIRE(FindHovered(probe, *detail, detail->GetID("Y aller")).has_value());
}

TEST_CASE("Quêtes : « S'y téléporter » ne se montre qu'au staff, et vise le PNJ", "[ui][quetes]") {
  QuestProbe probe;
  probe.Fill();
  probe.state.selected = kPoringQuest;
  probe.view.selected = &probe.rows[0];
  probe.Settle();
  ImGuiWindow* detail = Child("##quetes_detail");
  REQUIRE(detail != nullptr);
  CHECK_FALSE(FindHovered(probe, *detail, detail->GetID("S'y téléporter")).has_value());

  probe.view.staff_tools = true;
  probe.Settle();
  const std::optional<ImVec2> warp = FindHovered(probe, *detail, detail->GetID("S'y téléporter"));
  REQUIRE(warp.has_value());
  const Click click = ClickAt(probe, *warp);
  const std::optional<ro::ui::RichPlace>& place =
      click.released.warp_to.has_value() ? click.released.warp_to : click.pressed.warp_to;
  REQUIRE(place.has_value());
  CHECK(place->map == "prt_fild03");
  CHECK(place->x == 365);
  CHECK(place->y == 255);
  CHECK_FALSE(click.released.guide_to.has_value());
}

TEST_CASE("Quêtes : « Modifier » ne se montre qu'au staff, et vise la quête choisie",
          "[ui][quetes]") {
  QuestProbe probe;
  probe.Fill();
  probe.state.selected = kPoringQuest;
  probe.view.selected = &probe.rows[0];
  probe.Settle();
  ImGuiWindow* detail = Child("##quetes_detail");
  REQUIRE(detail != nullptr);
  CHECK_FALSE(FindHovered(probe, *detail, detail->GetID("Modifier")).has_value());

  probe.view.staff_tools = true;
  probe.Settle();
  const std::optional<ImVec2> edit = FindHovered(probe, *detail, detail->GetID("Modifier"));
  REQUIRE(edit.has_value());
  const Click click = ClickAt(probe, *edit);
  const std::optional<std::uint32_t>& asked =
      click.released.edit_quest.has_value() ? click.released.edit_quest : click.pressed.edit_quest;
  CHECK(asked == std::optional<std::uint32_t>(kPoringQuest));
}

TEST_CASE("Quêtes : « Voir dans l'atlas » ne se montre qu'à une étape de l'atlas, et y mène",
          "[ui][quetes]") {
  constexpr std::uint32_t kAtlasFirstStep = 7012;
  QuestProbe probe;
  probe.Fill();
  probe.state.selected = kPoringQuest;
  probe.view.selected = &probe.rows[0];
  probe.Settle();
  ImGuiWindow* detail = Child("##quetes_detail");
  REQUIRE(detail != nullptr);
  CHECK_FALSE(FindHovered(probe, *detail, detail->GetID("Voir dans l'atlas")).has_value());

  probe.rows[0].atlas_entry_id = kAtlasFirstStep;
  probe.Settle();
  const std::optional<ImVec2> atlas =
      FindHovered(probe, *detail, detail->GetID("Voir dans l'atlas"));
  REQUIRE(atlas.has_value());
  const Click click = ClickAt(probe, *atlas);
  const std::uint32_t asked =
      click.released.open_atlas != 0 ? click.released.open_atlas : click.pressed.open_atlas;
  CHECK(asked == kAtlasFirstStep);
}

TEST_CASE("Quêtes : le menu d'un lieu de la description est celui de tout lieu", "[ui][quetes]") {
  QuestProbe probe;
  probe.Fill();
  probe.state.selected = kPoringQuest;
  probe.view.selected = &probe.rows[0];
  probe.view.staff_tools = true;
  probe.Settle();
  // Le clic droit du lien arme le menu ; la fenêtre l'ouvre.
  probe.state.place_menu =
      ro::ui::QuestPlaceMenu{.armed = true,
                             .place = ro::ui::RichPlace{.map = "prt_fild03", .x = 365, .y = 255},
                             .label = "Rubalkabara"};
  probe.Settle();
  ImGuiWindow* menu = nullptr;
  for (ImGuiWindow* window : GImGui->Windows) {
    if (window->Active && (window->Flags & ImGuiWindowFlags_Popup) != 0) {
      menu = window;
    }
  }
  REQUIRE(menu != nullptr);
  // Le `@warp` du staff y est, sous son droit.
  CHECK(FindHovered(probe, *menu, menu->GetID("Téléporter à cet endroit")).has_value());
  const std::optional<ImVec2> open = FindHovered(probe, *menu, menu->GetID("Ouvrir la navigation"));
  REQUIRE(open.has_value());
  const Click click = ClickAt(probe, *open);
  const std::optional<ro::ui::QuestPlaceGesture>& asked = click.released.place_gesture.has_value()
                                                              ? click.released.place_gesture
                                                              : click.pressed.place_gesture;
  REQUIRE(asked.has_value());
  CHECK(asked->gesture == ro::ui::ChatLinkGesture::kOpenInNavigation);
  CHECK(asked->place.map == "prt_fild03");
  CHECK(asked->place.x == 365);
  CHECK(asked->place.y == 255);
}

TEST_CASE("Quêtes : un clic sur une ligne la choisit", "[ui][quetes]") {
  QuestProbe probe;
  probe.Fill();
  probe.Settle();
  const Click click = ClickAt(probe, RowPoint(1, kIntoTitle, kRowHeight * 0.5F, false));
  CHECK(click.released.selected == std::optional<std::uint32_t>(kLetterQuest));
  CHECK(probe.state.selected == kLetterQuest);
  CHECK_FALSE(click.released.toggle_active.has_value());
}

TEST_CASE("Quêtes : le cadenas suspend, la case suit, sans choisir la ligne", "[ui][quetes]") {
  QuestProbe probe;
  probe.Fill();
  probe.Settle();
  const Click lock = ClickAt(probe, RowPoint(0, kLockFromRight, kControlsMiddle, true));
  CHECK(lock.released.toggle_active == std::optional<std::uint32_t>(kPoringQuest));
  CHECK_FALSE(lock.released.selected.has_value());
  CHECK(probe.state.selected == 0);

  // La case dessinée de l'art.
  probe.art.track_on = ro::ui::SkinImage{.id = 2, .width = 14.0F, .height = 14.0F};
  probe.art.track_off = ro::ui::SkinImage{.id = 3, .width = 14.0F, .height = 14.0F};
  probe.Settle();
  const Click track = ClickAt(probe, RowPoint(1, kTrackFromRight, kControlsMiddle, true));
  CHECK(track.released.toggle_tracked == std::optional<std::uint32_t>(kLetterQuest));
  CHECK_FALSE(track.released.selected.has_value());
}

TEST_CASE("Quêtes : un onglet posé par app s'impose et tient", "[ui][quetes]") {
  QuestProbe probe;
  probe.Fill();
  probe.Settle();
  probe.state.tab = QuestTab::kSuspended;
  probe.Settle();
  CHECK(probe.state.tab == QuestTab::kSuspended);
  const ImGuiTabBar* bar = nullptr;
  for (int rank = 0; rank < GImGui->TabBars.GetMapSize(); ++rank) {
    if (const ImGuiTabBar* found = GImGui->TabBars.TryGetMapData(rank); found != nullptr) {
      bar = found;
    }
  }
  REQUIRE(bar != nullptr);
  CHECK(bar->SelectedTabId == ImHashStr("###quetes_suspendues", 0, bar->ID));
}

TEST_CASE("Quêtes : une affiche recommandée s'ouvre, et son PNJ se rejoint", "[ui][quetes]") {
  QuestProbe probe;
  probe.Fill();
  probe.state.tab = QuestTab::kRecommended;
  probe.view.tab = QuestTab::kRecommended;
  probe.Settle();
  CHECK(probe.state.tab == QuestTab::kRecommended);
  const Click click = ClickAt(probe, RowPoint(0, kIntoTitle, kRowHeight * 0.5F, false));
  CHECK(click.released.read_recommended == std::optional<std::uint32_t>(kPoster));
  CHECK(probe.state.selected_recommended == kPoster);
  // Ce n'est pas une quête : la sélection des quêtes ne bouge pas.
  CHECK_FALSE(click.released.selected.has_value());
  CHECK(probe.state.selected == 0);

  probe.view.selected_recommended = &probe.recommended[0];
  probe.Settle();
  ImGuiWindow* detail = Child("##quetes_detail");
  REQUIRE(detail != nullptr);
  const std::optional<ImVec2> go = FindHovered(probe, *detail, detail->GetID("Y aller"));
  REQUIRE(go.has_value());
  const Click went = ClickAt(probe, *go);
  const std::optional<ro::ui::RichPlace>& guide =
      went.released.guide_to.has_value() ? went.released.guide_to : went.pressed.guide_to;
  REQUIRE(guide.has_value());
  CHECK(guide->map == "moc_para01");
  CHECK(guide->y == 175);
}

TEST_CASE("Quêtes : une attente prête se détaille sans rien demander", "[ui][quetes]") {
  QuestProbe probe;
  probe.rows[0].waiting = true;
  probe.rows[0].expired = true;
  probe.rows[0].urgent = false;
  probe.rows[0].time_left = "prête";
  probe.rows[0].hunts = {};
  probe.Fill();
  probe.state.tab = QuestTab::kWaiting;
  probe.view.tab = QuestTab::kWaiting;
  probe.state.selected = kPoringQuest;
  probe.view.selected = &probe.rows[0];
  for (int frame = 0; frame < kSettleFrames; ++frame) {
    CHECK(Empty(probe.Frame()));
  }
  CHECK(probe.state.tab == QuestTab::kWaiting);
}

TEST_CASE("Quêtes : « Tout oublier » ouvre sa boîte, et « oui » l'envoie", "[ui][quetes]") {
  QuestProbe probe;
  probe.Fill();
  probe.state.tab = QuestTab::kHistory;
  probe.view.tab = QuestTab::kHistory;
  probe.Settle();
  ImGuiWindow* window = Window();
  REQUIRE(window != nullptr);
  const std::optional<ImVec2> forget_all =
      FindHovered(probe, *window, window->GetID("Tout oublier"));
  REQUIRE(forget_all.has_value());
  const Click asked = ClickAt(probe, *forget_all);
  CHECK_FALSE(asked.released.forget_all);
  ImGuiWindow* box = ImGui::FindWindowByName("##quetes_tout_oublier");
  REQUIRE(box != nullptr);
  REQUIRE(box->Active);
  const std::optional<ImVec2> yes = FindHovered(probe, *box, box->GetID("Tout oublier"));
  REQUIRE(yes.has_value());
  const Click answered = ClickAt(probe, *yes);
  CHECK((answered.pressed.forget_all || answered.released.forget_all));
}

TEST_CASE("Quêtes : un objet de la description se survole, se décrit et se repose",
          "[ui][quetes]") {
  constexpr std::uint32_t kRedPotion = 501;
  QuestProbe probe;
  probe.description.emplace_back("Apportez une <ITEM>Potion rouge<INFO>501</INFO></ITEM>.");
  probe.rows[0].description = probe.description;
  probe.Fill();
  probe.state.selected = kPoringQuest;
  probe.view.selected = &probe.rows[0];
  probe.Settle();
  const ImGuiWindow* detail = Child("##quetes_detail");
  REQUIRE(detail != nullptr);

  // Le SURVOL demande l'aperçu de l'objet, sans geste.
  ImGuiIO& io = ImGui::GetIO();
  std::optional<ImVec2> over;
  for (float y = detail->Pos.y + 1.0F; y < detail->Pos.y + detail->Size.y && !over;
       y += kScanStep) {
    for (float x = detail->Pos.x + 1.0F; x < detail->Pos.x + detail->Size.x; x += kScanStep) {
      io.AddMousePosEvent(x, y);
      const QuestWindowAction seen = probe.Frame();
      if (seen.item.hovered_id == kRedPotion) {
        CHECK(seen.item.hovering);
        CHECK(seen.item.gesture == ro::ui::ChatLinkGesture::kNothing);
        over = ImVec2(x, y);
        break;
      }
    }
  }
  REQUIRE(over.has_value());

  // Le CLIC le décrit.
  const Click described = ClickAt(probe, *over);
  CHECK(described.released.item.gesture == ro::ui::ChatLinkGesture::kDescribe);
  CHECK(described.released.item.kind == ro::ui::ChatLinkKind::kItem);
  CHECK(described.released.item.item_id == kRedPotion);
  CHECK(described.released.followed_address.empty());

  // MAJ + CLIC le repose dans la saisie.
  io.AddKeyEvent(ImGuiMod_Shift, true);
  const Click reposted = ClickAt(probe, *over);
  io.AddKeyEvent(ImGuiMod_Shift, false);
  CHECK(reposted.released.item.gesture == ro::ui::ChatLinkGesture::kRepost);
  CHECK(reposted.released.item.item_id == kRedPotion);
}

TEST_CASE("Quêtes : le monstre d'un objectif a les gestes de tout lien de monstre",
          "[ui][quetes]") {
  QuestProbe probe;
  probe.Fill();
  probe.state.selected = kPoringQuest;
  probe.view.selected = &probe.rows[0];
  probe.Settle();
  const ImGuiWindow* detail = Child("##quetes_detail");
  REQUIRE(detail != nullptr);

  // Le SURVOL demande l'aperçu du monstre.
  ImGuiIO& io = ImGui::GetIO();
  std::optional<ImVec2> over;
  for (float y = detail->Pos.y + 1.0F; y < detail->Pos.y + detail->Size.y && !over;
       y += kScanStep) {
    for (float x = detail->Pos.x + 1.0F; x < detail->Pos.x + detail->Size.x; x += kScanStep) {
      io.AddMousePosEvent(x, y);
      const QuestWindowAction seen = probe.Frame();
      if (seen.item.hovered_id == kPoring &&
          seen.item.hovered_kind == ro::ui::ChatLinkKind::kMonster) {
        over = ImVec2(x, y);
        break;
      }
    }
  }
  REQUIRE(over.has_value());

  // Le CLIC ouvre sa fiche ; MAJ + CLIC le pose dans la saisie.
  CHECK(ClickAt(probe, *over).released.open_monster == kPoring);
  io.AddKeyEvent(ImGuiMod_Shift, true);
  const Click reposted = ClickAt(probe, *over);
  io.AddKeyEvent(ImGuiMod_Shift, false);
  CHECK(reposted.released.item.gesture == ro::ui::ChatLinkGesture::kRepost);
  CHECK(reposted.released.item.kind == ro::ui::ChatLinkKind::kMonster);
  CHECK(reposted.released.item.item_id == kPoring);
  CHECK(reposted.released.open_monster == 0);

  // LE CLIC DROIT ouvre son menu.
  io.AddMouseButtonEvent(ImGuiMouseButton_Right, true);
  static_cast<void>(probe.Frame());
  io.AddMouseButtonEvent(ImGuiMouseButton_Right, false);
  static_cast<void>(probe.Frame());
  static_cast<void>(probe.Frame());
  CHECK(probe.state.reward_menu.item_id == kPoring);
  CHECK(probe.state.reward_menu.kind == ro::ui::ChatLinkKind::kMonster);
  CHECK_FALSE(GImGui->OpenPopupStack.empty());
}

TEST_CASE("Quêtes : l'atlas déplie une région au clic, choisit une quête et guide vers son PNJ",
          "[ui][quetes]") {
  constexpr std::uint32_t kAtlasQuest = 7012;
  constexpr std::uint32_t kJournalStep = 7013;
  // La région, puis sa première ligne, en pixels d'art depuis le haut de la liste.
  constexpr float kRegionMiddle = 12.0F;
  constexpr float kFirstAtlasRowMiddle = 44.0F;
  QuestProbe probe;
  std::array<ro::ui::QuestAtlasHuntView, 1> hunts = {
      ro::ui::QuestAtlasHuntView{.mob_id = kPoring, .mob_name = "Poring", .count = 20}};
  std::array<ro::ui::QuestAtlasRowView, 1> rows = {ro::ui::QuestAtlasRowView{
      .entry_id = kAtlasQuest,
      .title = "Pursuing Rayan Moore",
      .place = "Rayan Moore · mid_campin",
      .look = ro::ui::QuestAtlasLook::kInProgress,
      .steps = 3,
      .steps_done = 1,
      .npc = ro::ui::QuestNpcView{.label = "Rayan Moore · mid_campin (68, 185)",
                                  .map_name = "mid_campin",
                                  .cell_x = 68,
                                  .cell_y = 185},
      .hunts = hunts,
      .journal_quest_id = kJournalStep}};
  std::array<ro::ui::QuestAtlasGroupView, 1> groups = {
      ro::ui::QuestAtlasGroupView{.key = "mid_camp", .label = "Expedition Camp", .rows = rows}};
  probe.Fill();
  probe.view.atlas_groups = groups;
  probe.state.tab = QuestTab::kAtlas;
  probe.view.tab = QuestTab::kAtlas;
  probe.Settle();
  CHECK(probe.state.tab == QuestTab::kAtlas);

  // REPLIÉE PAR DÉFAUT : un clic sur la région la déplie.
  CHECK(probe.state.unfolded_regions.empty());
  static_cast<void>(ClickAt(probe, RowPoint(0, kIntoTitle, kRegionMiddle, false)));
  REQUIRE(probe.state.unfolded_regions.size() == 1);
  CHECK(probe.state.unfolded_regions.front() == "mid_camp");

  // UN CLIC SUR LA LIGNE la choisit.
  static_cast<void>(ClickAt(probe, RowPoint(0, kIntoTitle, kFirstAtlasRowMiddle, false)));
  CHECK(probe.state.selected_atlas == kAtlasQuest);

  // LE DÉTAIL GUIDE VERS LE PNJ, et mène à l'étape au journal.
  probe.view.selected_atlas = &rows[0];
  probe.Settle();
  ImGuiWindow* detail = Child("##quetes_detail");
  REQUIRE(detail != nullptr);
  const std::optional<ImVec2> go = FindHovered(probe, *detail, detail->GetID("Y aller"));
  REQUIRE(go.has_value());
  const Click click = ClickAt(probe, *go);
  const std::optional<ro::ui::RichPlace>& guide =
      click.released.guide_to.has_value() ? click.released.guide_to : click.pressed.guide_to;
  REQUIRE(guide.has_value());
  CHECK(guide->map == "mid_campin");
  CHECK(guide->x == 68);
  const std::optional<ImVec2> journal =
      FindHovered(probe, *detail, detail->GetID("Voir au journal"));
  REQUIRE(journal.has_value());
  const Click opened = ClickAt(probe, *journal);
  const std::optional<std::uint32_t>& step = opened.released.open_quest.has_value()
                                                 ? opened.released.open_quest
                                                 : opened.pressed.open_quest;
  REQUIRE(step.has_value());
  CHECK(*step == kJournalStep);

  // LE FILTRE D'ÉTAT se choisit sous la recherche.
  ImGuiWindow* window = Window();
  REQUIRE(window != nullptr);
  const std::optional<ImVec2> done = FindHovered(probe, *window, window->GetID("Faites"));
  REQUIRE(done.has_value());
  static_cast<void>(ClickAt(probe, *done));
  CHECK(probe.state.atlas_filter == ro::ui::QuestAtlasFilter::kDone);

  // « SUR CETTE CARTE » se bascule à côté, sans toucher à l'état choisi.
  const std::optional<ImVec2> here = FindHovered(probe, *window, window->GetID("Sur cette carte"));
  REQUIRE(here.has_value());
  static_cast<void>(ClickAt(probe, *here));
  CHECK(probe.state.atlas_here);
  CHECK(probe.state.atlas_filter == ro::ui::QuestAtlasFilter::kDone);
  static_cast<void>(ClickAt(probe, *here));
  CHECK_FALSE(probe.state.atlas_here);
}

TEST_CASE(
    "Quêtes : le détail de l'atlas liste ses étapes, et guide vers le PNJ qui pose la choisie",
    "[ui][quetes]") {
  constexpr std::uint32_t kFirstStep = 7434;
  constexpr std::uint32_t kMiddleStep = 7436;
  QuestProbe probe;
  std::array<ro::ui::QuestAtlasStepView, 3> steps = {
      ro::ui::QuestAtlasStepView{.quest_id = kFirstStep,
                                 .title = "Kardui's big brother",
                                 .look = ro::ui::QuestAtlasLook::kDone},
      ro::ui::QuestAtlasStepView{.quest_id = 7435, .title = "Time for reading the letter"},
      ro::ui::QuestAtlasStepView{.quest_id = kMiddleStep, .title = "Avant the Scholar of Magics"}};
  const ro::ui::QuestRowView shown{.quest_id = kMiddleStep, .title = "Avant the Scholar of Magics"};
  ro::ui::QuestAtlasRowView row{
      .entry_id = kFirstStep,
      .title = "Kardui's big brother",
      .steps = steps.size(),
      .npc = ro::ui::QuestNpcView{.label = "Mayor Jun Kardui · ecl_in03 (41, 90)",
                                  .map_name = "ecl_in03",
                                  .cell_x = 41,
                                  .cell_y = 90},
      .step_list = steps,
      .shown_step = kMiddleStep,
      .step = &shown,
      .step_giver = ro::ui::QuestNpcView{.label = "Hisie · ecl_tdun04 (32, 35)",
                                         .map_name = "ecl_tdun04",
                                         .cell_x = 32,
                                         .cell_y = 35}};
  probe.Fill();
  probe.state.tab = QuestTab::kAtlas;
  probe.view.tab = QuestTab::kAtlas;
  probe.state.selected_atlas = kFirstStep;
  probe.view.selected_atlas = &row;
  probe.Settle();
  ImGuiWindow* detail = Child("##quetes_detail");
  REQUIRE(detail != nullptr);

  // UN CLIC SUR UNE ÉTAPE la choisit.
  const ImGuiID first_radio =
      ImGui::GetIDWithSeed("1. Kardui's big brother", nullptr,
                           ImGui::GetIDWithSeed(static_cast<int>(kFirstStep), detail->ID));
  const std::optional<ImVec2> first = FindHovered(probe, *detail, first_radio);
  REQUIRE(first.has_value());
  static_cast<void>(ClickAt(probe, *first));
  CHECK(probe.state.selected_atlas_step == kFirstStep);

  // « Y ALLER » sous « Donnée par » mène au PNJ qui pose l'étape montrée, pas à
  // celui de la quête.
  const ImGuiID giver_go = ImGui::GetIDWithSeed(
      "Y aller", nullptr,
      ImGui::GetIDWithSeed("##poseur", nullptr,
                           ImGui::GetIDWithSeed("##etape", nullptr, detail->ID)));
  const std::optional<ImVec2> go = FindHovered(probe, *detail, giver_go);
  REQUIRE(go.has_value());
  const Click click = ClickAt(probe, *go);
  const std::optional<ro::ui::RichPlace>& guide =
      click.released.guide_to.has_value() ? click.released.guide_to : click.pressed.guide_to;
  REQUIRE(guide.has_value());
  CHECK(guide->map == "ecl_tdun04");
  CHECK(guide->x == 32);
  CHECK(guide->y == 35);
}
