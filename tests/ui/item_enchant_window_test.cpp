// LA FENÊTRE D'ENCHANTEMENT : elle se dessine ouverte, se ferme par sa croix ou par
// l'état, et une ouverture neuve remet ses choix à zéro.

#include "ro/ui/item_enchant_window.h"

#include <array>
#include <string_view>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/ui_context.h"

using ro::ui::ItemEnchantPage;
using ro::ui::ItemEnchantPieceView;
using ro::ui::ItemEnchantSlotView;
using ro::ui::ItemEnchantView;
using ro::ui::ItemEnchantWindowAction;
using ro::ui::ItemEnchantWindowState;

namespace {

constexpr ro::ui::Viewport kViewport{.width_px = 1280.0F, .height_px = 720.0F};
constexpr float kFrameSeconds = 1.0F / 60.0F;
constexpr std::uint16_t kArmorSlot = 12;

struct Probe {
  ro::ui::UiContext ui;
  const ro::ui::SkinArt art;
  ItemEnchantWindowState state;
  std::array<ItemEnchantPieceView, 1> candidates{
      ItemEnchantPieceView{.client_slot = kArmorSlot,
                           .item = {.item_id = 450206, .name = "Snowflower Armor"},
                           .chosen = true}};
  std::array<ItemEnchantSlotView, 2> slots{ItemEnchantSlotView{.slot = 0, .card_slot = true},
                                           ItemEnchantSlotView{.slot = 3, .next = true}};
  std::array<std::string_view, 1> blockers{"Pas assez de zenys."};
  ItemEnchantView view;

  Probe() {
    ro::ui::OpenItemEnchantOn(state, 1);
    view.title = "Enchantement";
    view.instruction = "Choisissez une pièce.";
    view.candidates = candidates;
    view.chosen = candidates[0].item;
    view.slots = slots;
    view.enchant_open = true;
    view.random_open = true;
    view.blockers = blockers;
    view.action_label = "Tenter";
    view.confirmation = "Tenter ?";
  }

  ItemEnchantWindowAction Frame() {
    ui.BeginFrame(kViewport, kFrameSeconds);
    ItemEnchantWindowAction action = ro::ui::DrawItemEnchantWindow(state, view, art);
    ui.EndFrame();
    return action;
  }
};

// Le temps qu'un volet connaisse la hauteur de ce qu'il a posé : elle se lit à
// l'image d'après.
constexpr int kSettleFrames = 3;

// LA HAUTEUR DE CE QUE LE VOLET DE DROITE A POSÉ, ou moins un s'il ne paraît pas.
[[nodiscard]] float DetailHeight(Probe& probe) {
  for (int frame = 0; frame < kSettleFrames; ++frame) {
    static_cast<void>(probe.Frame());
  }
  for (const ImGuiWindow* window : GImGui->Windows) {
    if (window->WasActive &&
        std::string_view(window->Name).find("##item_enchant_detail") != std::string_view::npos) {
      return window->ContentSize.y;
    }
  }
  return -1.0F;
}

}  // namespace

TEST_CASE("Fenêtre d'enchantement : une ouverture neuve remet ses choix à zéro",
          "[ui][item_enchant]") {
  ItemEnchantWindowState state;
  state.page = ItemEnchantPage::kReset;
  state.perfect = true;
  state.enchant_item_id = 311092;
  state.upgrade_slot = 3;
  state.asking = true;
  ro::ui::OpenItemEnchantOn(state, 7);
  CHECK(state.open);
  CHECK(state.opening_seen == 7);
  CHECK(state.page == ItemEnchantPage::kEnchant);
  CHECK_FALSE(state.perfect);
  CHECK(state.enchant_item_id == 0);
  CHECK(state.upgrade_slot == ro::ui::kItemEnchantNoSlot);
  CHECK_FALSE(state.asking);
}

TEST_CASE("Fenêtre d'enchantement : ouverte, elle se dessine sans rien demander",
          "[ui][item_enchant]") {
  Probe probe;
  for (int frame = 0; frame < 4; ++frame) {
    const ItemEnchantWindowAction action = probe.Frame();
    CHECK_FALSE(action.close);
    CHECK_FALSE(action.enchant);
  }
  CHECK(probe.state.open);
}

TEST_CASE("Fenêtre d'enchantement : une case sans tirage prend le choix sûr d'office",
          "[ui][item_enchant]") {
  Probe probe;
  probe.view.random_open = false;
  probe.view.perfect_open = true;
  static_cast<void>(probe.Frame());
  CHECK(probe.state.perfect);
  // Et l'inverse : une case sans choix sûr revient au tirage.
  probe.view.random_open = true;
  probe.view.perfect_open = false;
  static_cast<void>(probe.Frame());
  CHECK_FALSE(probe.state.perfect);
}

TEST_CASE("Fenêtre d'enchantement : aperçu, historique, effets et Recommencer se dessinent",
          "[ui][item_enchant]") {
  Probe probe;
  probe.candidates[0].progress = "1/3 enchantée(s)";
  const std::array<ro::ui::ItemEnchantOptionView, 1> options{ro::ui::ItemEnchantOptionView{
      .item = {.item_id = 311092, .name = "Ice Magic Orb (STR)"}, .effect = "STR +3"}};
  const std::array<ro::ui::ItemEnchantPreviewView, 1> preview{
      ro::ui::ItemEnchantPreviewView{.slot = 3, .drawn = true}};
  const std::array<ro::ui::ItemEnchantHistoryView, 1> history{
      ro::ui::ItemEnchantHistoryView{.text = "Enchantement posé.", .good = true}};
  probe.view.options_title = "Ce que le tirage peut poser";
  probe.view.options = options;
  probe.view.preview = preview;
  probe.view.history = history;
  probe.view.retry_open = true;
  for (int frame = 0; frame < 3; ++frame) {
    const ItemEnchantWindowAction action = probe.Frame();
    CHECK_FALSE(action.retry);
    CHECK_FALSE(action.enchant);
  }
}

TEST_CASE("Fenêtre d'enchantement : l'effet d'un choix sans chance se pose sous son nom",
          "[ui][item_enchant]") {
  Probe probe;
  std::array<ro::ui::ItemEnchantOptionView, 1> options{
      ro::ui::ItemEnchantOptionView{.item = {.item_id = 29082, .name = "Acute Lv 2"}}};
  probe.view.options_title = "Devient";
  probe.view.options = options;
  const float bare = DetailHeight(probe);
  REQUIRE(bare > 0.0F);
  options[0].effect = "Critical +6";
  // 🔴 UNE LIGNE DE PLUS, ET NON LA MÊME : resté sur la ligne du nom, l'effet
  // s'écrirait par-dessus lui sans rien ajouter à la hauteur du volet.
  CHECK(DetailHeight(probe) >= bare + ImGui::GetFontSize());
}

TEST_CASE("Fenêtre d'enchantement : le tirage d'un autre grade se décoche sans libellé",
          "[ui][item_enchant]") {
  Probe probe;
  probe.state.other_grade = true;
  probe.view.other_grade_label = "Voir le tirage du grade suivant";
  static_cast<void>(probe.Frame());
  CHECK(probe.state.other_grade);
  probe.view.other_grade_label = {};
  static_cast<void>(probe.Frame());
  CHECK_FALSE(probe.state.other_grade);
  // Une ouverture neuve le remet aussi à zéro.
  probe.state.other_grade = true;
  ro::ui::OpenItemEnchantOn(probe.state, 2);
  CHECK_FALSE(probe.state.other_grade);
}

TEST_CASE("Fenêtre d'enchantement : l'état baissé se dit comme une fermeture",
          "[ui][item_enchant]") {
  Probe probe;
  static_cast<void>(probe.Frame());
  probe.state.open = false;
  // Fermée avant l'image : elle ne dessine rien, et ne demande rien.
  const ItemEnchantWindowAction action = probe.Frame();
  CHECK_FALSE(action.enchant);
}
