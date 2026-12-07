// LES ÉCHANGES ENTRE L'ARMURERIE ET L'ÉQUIPEMENT PORTÉ, côté interface :
// « Équiper » sur une pièce rangée, bouton et menu ; une pièce rangée lâchée
// sur la fiche (onglet Équipement) ou sur la fenêtre d'équipement ; une pièce
// portée tirée de l'une ou de l'autre et lâchée sur l'armurerie.
//
// Les deux fenêtres partagent leur source et leur cible : chacune est essayée,
// dessinée à droite de l'armurerie dans la même image.

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/render/skin_pieces.h"
#include "ro/ui/armory_window.h"
#include "ro/ui/character_window.h"
#include "ro/ui/equip_window.h"
#include "ro/ui/shortcut_bar.h"

#include "armory_probe.h"

using ro::test_support::ArmoryProbe;
using ro::test_support::kDragTravelPixels;
using ro::test_support::kEdgeInsetPixels;
using ro::ui::ArmoryTab;
using ro::ui::ArmoryVerb;
using ro::ui::ArmoryWindowAction;

namespace {

constexpr int kSmallSample = 14;
// Une pièce rangée, et une pièce sur moi, de la petite armurerie.
constexpr std::uint32_t kStoredPiece = 2;
constexpr const char* kStoredName = "Blade 2";
constexpr std::uint32_t kOnMePiece = 11;
constexpr const char* kOnMeName = "Coat 11";
// Sa place dans l'Inventory.
constexpr std::uint16_t kOnMeBagSlot = 77;
// La seconde fenêtre, à cette distance à droite de l'armurerie.
constexpr float kWindowGapPixels = 40.0F;
// Le pas du balayage qui cherche une case de la fiche : moins que son côté.
constexpr float kSheetSweepPixels = 12.0F;
// La pièce portée de la fenêtre d'équipement : à la coiffe basse, place 0,
// dont l'icône est à ce point du jeu.
constexpr std::uint16_t kWornSlot = 31;
constexpr std::uint32_t kWornItem = 2220;
constexpr float kLowerHeadIconX = 10.0F;
constexpr float kLowerHeadIconY = 70.0F;
// La fenêtre d'équipement de Moonlight, élargie par son fond.
constexpr float kEquipBackgroundWidth = 340.0F;
constexpr float kEquipBackgroundHeight = 150.0F;
// Les pièces portées de la fiche : une par case, à partir de cette place.
constexpr std::uint16_t kFirstSheetSlot = 60;
constexpr std::uint32_t kSheetItem = 2301;

[[nodiscard]] ImVec2 Middle(const ImGuiWindow& window) {
  return {window.Pos.x + window.Size.x * 0.5F, window.Pos.y + window.Size.y * 0.5F};
}

// L'ARMURERIE À GAUCHE, L'AUTRE FENÊTRE À SA DROITE : rien ne se recouvre.
void SideBySide(const char* other) {
  ImGui::SetWindowPos("###armory", ImVec2(0.0F, 0.0F));
  if (const ImGuiWindow* armory = ImGui::FindWindowByName("###armory"); armory != nullptr) {
    ImGui::SetWindowPos(other, ImVec2(armory->Size.x + kWindowGapPixels, 0.0F));
  }
}

// L'ARMURERIE OUVERTE SUR SES PIÈCES, et la fenêtre d'équipement du jeu.
struct EquipWindowBench : ArmoryProbe {
  ro::ui::SkinArt equip_art = ro::test_support::PlainArmoryArt();
  ro::ui::EquipWindowState equip_state;
  ro::ui::EquipWindowView equip_view;
  ro::ui::EquipWindowAction equipped;

  EquipWindowBench() : ArmoryProbe(kSmallSample, ArmoryTab::kPieces) {
    equip_art.Set(ro::render::SkinPiece::kEquipBackground,
                  ro::ui::SkinImage{
                      .id = 1, .width = kEquipBackgroundWidth, .height = kEquipBackgroundHeight});
    equip_state.open = true;
    equip_view.general[0].piece =
        ro::ui::EquipSlotView{.client_slot = kWornSlot, .item_id = kWornItem, .armory_takes = true};
    also = [this] {
      equipped = ro::ui::DrawEquipWindow(equip_state, equip_view, equip_art);
      SideBySide("###equip");
    };
    Settle();
  }

  [[nodiscard]] static const ImGuiWindow& Equip() {
    const ImGuiWindow* window = ImGui::FindWindowByName("###equip");
    REQUIRE(window != nullptr);
    return *window;
  }
  // Un point en pixels d'art du jeu : le corps se cale sous la barre réelle.
  [[nodiscard]] static ImVec2 At(float x, float y) {
    const ImGuiWindow& window = Equip();
    const float scale = ImGui::GetStyle().FontScaleMain;
    return {window.Pos.x + x * scale, window.Pos.y + window.TitleBarHeight +
                                          (y - ro::ui::kEquipWindowTitleBarPixels) * scale};
  }
};

// L'ARMURERIE OUVERTE SUR SES PIÈCES, et la fiche sur son onglet Équipement,
// une pièce portée à chaque case.
struct SheetBench : ArmoryProbe {
  ro::ui::SkinArt sheet_art = ro::test_support::PlainArmoryArt();
  ro::ui::CharacterWindowState sheet_state;
  ro::ui::CharacterWindowView sheet_view;
  ro::ui::CharacterHeaderView header;
  std::array<ro::ui::EquipSlotView, ro::ui::kEquipSlotCount> slots{};
  ro::ui::CharacterStatsView stats;
  ro::ui::PresetTabView presets;
  ro::ui::CharacterTitlesView titles;
  ro::ui::GuildView guild;
  ro::ui::CharacterWindowAction asked;

  SheetBench() : ArmoryProbe(kSmallSample, ArmoryTab::kPieces) {
    sheet_state.open = true;
    sheet_state.tab = ro::ui::CharacterTab::kEquipment;
    sheet_view.equipment_shown = true;
    for (std::size_t rank = 0; rank < slots.size(); ++rank) {
      slots[rank].item_id = kSheetItem;
      slots[rank].client_slot = static_cast<std::uint16_t>(kFirstSheetSlot + rank);
      slots[rank].armory_takes = true;
    }
    also = [this] {
      asked = ro::ui::DrawCharacterWindow(sheet_state, sheet_view, header, slots, stats, presets,
                                          titles, guild, {}, ro::ui::SkillPointTally{}, sheet_art);
      SideBySide("###character");
    };
    Settle();
  }

  [[nodiscard]] static const ImGuiWindow& Sheet() {
    const ImGuiWindow* window = ImGui::FindWindowByName("###character");
    REQUIRE(window != nullptr);
    return *window;
  }

  // BALAIE LA FICHE, la pièce rangée en main, jusqu'à une cible qui la prend :
  // une case. La souris y reste.
  std::optional<ImVec2> SweepUntilAccepted() {
    const ImGuiWindow& sheet = Sheet();
    for (float y = sheet.Pos.y + kEdgeInsetPixels; y < sheet.Pos.y + sheet.Size.y;
         y += kSheetSweepPixels) {
      for (float x = sheet.Pos.x + kEdgeInsetPixels; x < sheet.Pos.x + sheet.Size.x;
           x += kSheetSweepPixels) {
        static_cast<void>(MoveTo(ImVec2(x, y)));
        if (GImGui->DragDropAcceptIdCurr != 0) {
          return ImVec2(x, y);
        }
      }
    }
    return std::nullopt;
  }
};

// AGRIPPE LA LIGNE DE LA PIÈCE et l'écarte : le glisser commence.
void GrabRow(ArmoryProbe& probe, std::uint32_t piece_no, const char* name) {
  probe.Search(name);
  const std::optional<ImVec2> row = probe.FindRow(piece_no);
  REQUIRE(row.has_value());
  ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, true);
  static_cast<void>(probe.Frame());
  static_cast<void>(probe.MoveTo(ImVec2(row->x + kDragTravelPixels, row->y)));
  const ImGuiPayload* carried = ImGui::GetDragDropPayload();
  REQUIRE(carried != nullptr);
  REQUIRE(carried->IsDataType(ro::ui::kArmoryPieceDragPayload));
}

// AGRIPPE CE QUI EST SOUS `at` et l'écarte : rend ce que le sac porterait.
[[nodiscard]] ro::ui::ItemDrag GrabWorn(ArmoryProbe& probe, ImVec2 at) {
  static_cast<void>(probe.MoveTo(at));
  ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, true);
  static_cast<void>(probe.Frame());
  static_cast<void>(probe.MoveTo(ImVec2(at.x + kDragTravelPixels, at.y)));
  const ImGuiPayload* carried = ImGui::GetDragDropPayload();
  REQUIRE(carried != nullptr);
  REQUIRE(carried->IsDataType(ro::ui::kItemDragPayload));
  REQUIRE(carried->DataSize == static_cast<int>(sizeof(ro::ui::ItemDrag)));
  return *static_cast<const ro::ui::ItemDrag*>(carried->Data);
}

// LÂCHE SUR `at`, survolé deux images : la cible prend l'objet à la première.
ArmoryWindowAction DropAt(ArmoryProbe& probe, ImVec2 at) {
  static_cast<void>(probe.MoveTo(at));
  static_cast<void>(probe.MoveTo(at));
  ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, false);
  return probe.Frame();
}

}  // namespace

TEST_CASE("Armurerie : « Équiper » retire puis porte une pièce rangée que ce personnage porte",
          "[ui][armory]") {
  ArmoryProbe probe(kSmallSample, ArmoryTab::kPieces);
  probe.sample.Piece(kStoredPiece)->wearable_here = true;
  probe.Search(kStoredName);
  const std::optional<ImVec2> row = probe.FindRow(kStoredPiece);
  REQUIRE(row.has_value());
  // « Équiper » est le bouton de droite ; « Prendre », à sa gauche, reste.
  REQUIRE(probe.FindGesture(kStoredPiece, row->y).has_value());
  const ArmoryWindowAction worn = probe.Click();
  CHECK(worn.verb == ArmoryVerb::kWithdrawWear);
  CHECK(worn.piece_no == kStoredPiece);
  REQUIRE(probe.FindGesture(kStoredPiece, row->y, 1).has_value());
  CHECK(probe.Click().verb == ArmoryVerb::kWithdraw);
}

TEST_CASE(
    "Armurerie : « Équiper » s'éteint pour une pièce que ce personnage ne porte pas, et le dit",
    "[ui][armory]") {
  ArmoryProbe probe(kSmallSample, ArmoryTab::kPieces);
  probe.sample.Piece(kStoredPiece)->wearable_here = false;
  probe.Search(kStoredName);
  const std::optional<ImVec2> row = probe.FindRow(kStoredPiece);
  REQUIRE(row.has_value());
  REQUIRE(probe.FindGesture(kStoredPiece, row->y).has_value());
  // L'infobulle du bouton éteint, lue dans l'image où il est survolé.
  probe.ui.BeginFrame(probe.viewport, ro::test_support::kArmoryFrameSeconds);
  ImGui::LogToBuffer();
  static_cast<void>(ro::ui::DrawArmoryWindow(probe.state, probe.sample.view, probe.art));
  const std::string logged = GImGui->LogBuffer.c_str();
  ImGui::LogFinish();
  probe.ui.EndFrame();
  CHECK(logged.find("Ce personnage ne peut pas porter cette pièce.") != std::string::npos);
  CHECK(probe.Click().verb == ArmoryVerb::kNothing);
}

TEST_CASE("Armurerie : le menu d'une pièce rangée propose « Équiper »", "[ui][armory]") {
  ArmoryProbe probe(kSmallSample, ArmoryTab::kPieces);
  bool wearable = true;
  SECTION("que ce personnage porte : l'entrée équipe") { wearable = true; }
  SECTION("qu'il ne porte pas : l'entrée est éteinte") { wearable = false; }
  probe.sample.Piece(kStoredPiece)->wearable_here = wearable;
  probe.Search(kStoredName);
  const std::optional<ImVec2> row = probe.FindRow(kStoredPiece);
  REQUIRE(row.has_value());
  const auto open_menu = [&probe, &row] {
    if (!GImGui->OpenPopupStack.empty()) {
      return;
    }
    static_cast<void>(probe.MoveTo(*row));
    static_cast<void>(probe.Click(ImGuiMouseButton_Right));
    static_cast<void>(probe.Frame());
  };
  open_menu();
  REQUIRE_FALSE(GImGui->OpenPopupStack.empty());
  const ImGuiWindow* menu = GImGui->OpenPopupStack.back().Window;
  REQUIRE(menu != nullptr);
  const float middle_x = Middle(*menu).x;
  const std::optional<ArmoryWindowAction> chosen = probe.ClickUntil(
      ArmoryVerb::kWithdrawWear, ImVec2(middle_x, menu->Pos.y),
      ImVec2(middle_x + 1.0F, menu->Pos.y + menu->Size.y), kEdgeInsetPixels, open_menu);
  CHECK(chosen.has_value() == wearable);
  if (chosen.has_value()) {
    CHECK(chosen->piece_no == kStoredPiece);
  }
}

TEST_CASE("Armurerie : une pièce rangée lâchée sur la fenêtre d'équipement s'y porte",
          "[ui][armory][equip_window]") {
  EquipWindowBench bench;
  bench.sample.Piece(kStoredPiece)->wearable_here = true;
  GrabRow(bench, kStoredPiece, kStoredName);
  // PENDANT QU'ELLE SURVOLE : ses places, sans le cadre d'ImGui ni départ.
  static_cast<void>(bench.MoveTo(Middle(EquipWindowBench::Equip())));
  static_cast<void>(bench.MoveTo(Middle(EquipWindowBench::Equip())));
  const ro::ui::ArmoryPieceView& stored = *bench.sample.Piece(kStoredPiece);
  CHECK(bench.equipped.dragged_places == (stored.general_places | stored.costume_places));
  CHECK(bench.equipped.dragged_places != 0);
  CHECK((GImGui->DragDropAcceptFlagsCurr & ImGuiDragDropFlags_AcceptNoDrawDefaultRect) != 0);
  CHECK_FALSE(bench.equipped.sheet.armory_wear.has_value());
  static_cast<void>(DropAt(bench, Middle(EquipWindowBench::Equip())));
  CHECK(bench.equipped.sheet.armory_wear == std::optional<std::uint32_t>(kStoredPiece));
}

TEST_CASE("Armurerie : la fenêtre d'équipement ne prend pas ce qui ne se porterait pas",
          "[ui][armory][equip_window]") {
  EquipWindowBench bench;
  SECTION("une pièce que ce personnage ne porte pas") {
    bench.sample.Piece(kStoredPiece)->wearable_here = false;
    GrabRow(bench, kStoredPiece, kStoredName);
  }
  SECTION("une pièce sur moi, déjà portée") {
    bench.sample.Piece(kOnMePiece)->wearable_here = true;
    bench.sample.Piece(kOnMePiece)->worn = true;
    bench.sample.Piece(kOnMePiece)->bag_slot = kOnMeBagSlot;
    GrabRow(bench, kOnMePiece, kOnMeName);
  }
  static_cast<void>(bench.MoveTo(Middle(EquipWindowBench::Equip())));
  static_cast<void>(bench.MoveTo(Middle(EquipWindowBench::Equip())));
  CHECK(GImGui->DragDropAcceptIdCurr == 0);
  static_cast<void>(DropAt(bench, Middle(EquipWindowBench::Equip())));
  CHECK_FALSE(bench.equipped.sheet.armory_wear.has_value());
  CHECK(bench.equipped.sheet.verb == ro::ui::CharacterVerb::kNothing);
}

TEST_CASE("Armurerie : une pièce sur moi lâchée sur la fenêtre d'équipement s'y porte du sac",
          "[ui][armory][equip_window]") {
  EquipWindowBench bench;
  bench.sample.Piece(kOnMePiece)->wearable_here = true;
  bench.sample.Piece(kOnMePiece)->bag_slot = kOnMeBagSlot;
  GrabRow(bench, kOnMePiece, kOnMeName);
  // SES PLACES S'ENTOURENT pendant qu'elle survole.
  static_cast<void>(bench.MoveTo(Middle(EquipWindowBench::Equip())));
  static_cast<void>(bench.MoveTo(Middle(EquipWindowBench::Equip())));
  CHECK(bench.equipped.dragged_slot == kOnMeBagSlot);
  static_cast<void>(DropAt(bench, Middle(EquipWindowBench::Equip())));
  CHECK(bench.equipped.sheet.verb == ro::ui::CharacterVerb::kWear);
  CHECK(bench.equipped.sheet.slot == kOnMeBagSlot);
  CHECK_FALSE(bench.equipped.sheet.armory_wear.has_value());
}

TEST_CASE("Armurerie : une pièce rangée lâchée sur une case de la fiche s'y porte",
          "[ui][armory][character]") {
  SheetBench bench;
  bench.sample.Piece(kStoredPiece)->wearable_here = true;
  GrabRow(bench, kStoredPiece, kStoredName);
  const std::optional<ImVec2> slot = bench.SweepUntilAccepted();
  REQUIRE(slot.has_value());
  static_cast<void>(DropAt(bench, *slot));
  CHECK(bench.asked.armory_wear == std::optional<std::uint32_t>(kStoredPiece));
  // LA CASE VISÉE PART AVEC ELLE, comme pour une pièce du sac.
  CHECK(bench.asked.wear_aimed.has_value());
}

TEST_CASE("Armurerie : aucune case de la fiche ne prend ce qui ne se porterait pas",
          "[ui][armory][character]") {
  SheetBench bench;
  SECTION("une pièce que ce personnage ne porte pas") {
    bench.sample.Piece(kStoredPiece)->wearable_here = false;
    GrabRow(bench, kStoredPiece, kStoredName);
  }
  SECTION("une pièce sur moi, déjà portée") {
    bench.sample.Piece(kOnMePiece)->wearable_here = true;
    bench.sample.Piece(kOnMePiece)->worn = true;
    bench.sample.Piece(kOnMePiece)->bag_slot = kOnMeBagSlot;
    GrabRow(bench, kOnMePiece, kOnMeName);
  }
  CHECK_FALSE(bench.SweepUntilAccepted().has_value());
  static_cast<void>(DropAt(bench, Middle(SheetBench::Sheet())));
  CHECK_FALSE(bench.asked.armory_wear.has_value());
  CHECK(bench.asked.verb == ro::ui::CharacterVerb::kNothing);
}

TEST_CASE("Armurerie : une pièce sur moi lâchée sur une case de la fiche s'y porte du sac",
          "[ui][armory][character]") {
  SheetBench bench;
  bench.sample.Piece(kOnMePiece)->wearable_here = true;
  bench.sample.Piece(kOnMePiece)->bag_slot = kOnMeBagSlot;
  GrabRow(bench, kOnMePiece, kOnMeName);
  const std::optional<ImVec2> slot = bench.SweepUntilAccepted();
  REQUIRE(slot.has_value());
  static_cast<void>(DropAt(bench, *slot));
  CHECK(bench.asked.verb == ro::ui::CharacterVerb::kWear);
  CHECK(bench.asked.slot == kOnMeBagSlot);
  CHECK(bench.asked.wear_aimed.has_value());
  CHECK_FALSE(bench.asked.armory_wear.has_value());
}

TEST_CASE("Armurerie : une pièce portée tirée de la fenêtre d'équipement se range",
          "[ui][armory][equip_window]") {
  EquipWindowBench bench;
  SECTION("ce que l'armurerie prend") {
    const ro::ui::ItemDrag carried =
        GrabWorn(bench, EquipWindowBench::At(kLowerHeadIconX, kLowerHeadIconY));
    CHECK(carried.from == ro::ui::ItemHolder::kEquipment);
    CHECK(carried.worn);
    CHECK(carried.client_slot == kWornSlot);
    const ArmoryWindowAction dropped = DropAt(bench, Middle(ArmoryProbe::Window()));
    CHECK(dropped.verb == ArmoryVerb::kDeposit);
    CHECK(dropped.bag_slot == kWornSlot);
  }
  SECTION("ce qu'elle refuserait ne s'y lâche pas") {
    bench.equip_view.general[0].piece.armory_takes = false;
    static_cast<void>(GrabWorn(bench, EquipWindowBench::At(kLowerHeadIconX, kLowerHeadIconY)));
    CHECK(DropAt(bench, Middle(ArmoryProbe::Window())).verb == ArmoryVerb::kNothing);
  }
}

TEST_CASE("Armurerie : une pièce portée tirée d'une case de la fiche se range",
          "[ui][armory][character]") {
  SheetBench bench;
  // La case se trouve en y promenant une pièce rangée qu'elle prendrait.
  bench.sample.Piece(kStoredPiece)->wearable_here = true;
  GrabRow(bench, kStoredPiece, kStoredName);
  const std::optional<ImVec2> slot = bench.SweepUntilAccepted();
  REQUIRE(slot.has_value());
  ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, false);
  static_cast<void>(bench.Frame());
  static_cast<void>(bench.Frame());

  const ro::ui::ItemDrag carried = GrabWorn(bench, *slot);
  CHECK(carried.from == ro::ui::ItemHolder::kEquipment);
  CHECK(carried.worn);
  CHECK(carried.armory_takes);
  CHECK(carried.client_slot >= kFirstSheetSlot);
  const ArmoryWindowAction dropped = DropAt(bench, Middle(ArmoryProbe::Window()));
  CHECK(dropped.verb == ArmoryVerb::kDeposit);
  CHECK(dropped.bag_slot == carried.client_slot);
}
