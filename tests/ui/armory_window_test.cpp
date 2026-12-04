// L'ARMURERIE, dessinée hors jeu sur des vues d'essai.
//
// Ce qui se vérifie sans écran : la recherche ; les filtres et leurs comptes ;
// le tri ; refermée, la fenêtre rend le verrou UNE fois ; le geste de chaque
// ligne, le double-clic, le glisser d'une pièce et le dépôt depuis l'Inventory ;
// à 3 000 pièces, seules les lignes visibles se posent ; et en trois langues,
// aucun texte ne manque au catalogue.

#include "ro/ui/armory_window.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/core/ascii.h"
#include "ro/core/i18n.h"
#include "ro/render/skin_pieces.h"
#include "ro/ui/shortcut_bar.h"
#include "ro/ui/ui_context.h"

#include "armory_samples.h"

using ro::render::SkinPiece;
using ro::test_support::ArmorySample;
using ro::ui::ArmoryFamily;
using ro::ui::ArmoryPieceView;
using ro::ui::ArmoryPlace;
using ro::ui::ArmorySort;
using ro::ui::ArmoryVerb;
using ro::ui::ArmoryWindowAction;
using ro::ui::ArmoryWindowState;

namespace {

constexpr ro::ui::Viewport kViewport{.width_px = 1600.0F, .height_px = 900.0F};
constexpr float kFrameSeconds = 1.0F / 60.0F;
constexpr float kPlainPiecePixels = 8.0F;
// Le pas d'un balayage de la souris, et la marge qui garde la souris dans la
// colonne de la pièce.
constexpr float kSweepStepPixels = 3.0F;
constexpr float kNameInsetPixels = 40.0F;
constexpr float kEdgeInsetPixels = 10.0F;
// Ce qu'un glisser parcourt avant qu'ImGui le tienne pour un glisser.
constexpr float kDragTravelPixels = 30.0F;
// Une armurerie assez petite pour que chaque pièce soit nommable à la recherche.
constexpr int kSmallSample = 14;
constexpr int kFullSample = 3000;
// Les pièces de la petite armurerie qu'on manie : rangée, sur moi, ailleurs.
constexpr std::uint32_t kStoredPiece = 2;
constexpr const char* kStoredName = "Blade 2";
constexpr std::uint32_t kOnMePiece = 11;
constexpr const char* kOnMeName = "Coat 11";
constexpr std::uint32_t kElsewherePiece = 14;
constexpr const char* kElsewhereName = "Boots 14";
constexpr std::uint16_t kBagSlot = 7;

[[nodiscard]] ro::ui::SkinArt PlainArt() {
  ro::ui::SkinArt art;
  for (std::size_t rank = 0; rank < ro::render::kSkinPieceCount; ++rank) {
    art.Set(static_cast<SkinPiece>(rank),
            ro::ui::SkinImage{.id = 1, .width = kPlainPiecePixels, .height = kPlainPiecePixels});
  }
  return art;
}

// LE FRANÇAIS REVIENT EN FIN D'ESSAI, quoi qu'il arrive : la langue est un état
// du processus, que les essais suivants liraient.
struct FrenchAfter {
  FrenchAfter() = default;
  FrenchAfter(const FrenchAfter&) = delete;
  FrenchAfter& operator=(const FrenchAfter&) = delete;
  ~FrenchAfter() { ro::core::UseFrench(); }
};

[[nodiscard]] ArmoryWindowAction Merged(ArmoryWindowAction first, ArmoryWindowAction second) {
  if (second.verb == ArmoryVerb::kNothing) {
    second.verb = first.verb;
    second.piece_no = first.piece_no;
    second.bag_slot = first.bag_slot;
    second.deposit_worn = first.deposit_worn;
  }
  return second;
}

struct ArmoryProbe {
  ro::ui::UiContext ui;
  ro::ui::SkinArt art = PlainArt();
  ArmoryWindowState state;
  ArmorySample sample;
  // Une autre fenêtre, dessinée dans la même image : la source d'un glisser.
  std::function<void()> also;

  explicit ArmoryProbe(int piece_count) : sample(piece_count) { state.open = true; }

  ArmoryWindowAction Frame() {
    ui.BeginFrame(kViewport, kFrameSeconds);
    if (also) {
      also();
    }
    ArmoryWindowAction action = ro::ui::DrawArmoryWindow(state, sample.view, art);
    ui.EndFrame();
    return action;
  }

  void Settle() {
    for (int frame = 0; frame < 4; ++frame) {
      static_cast<void>(Frame());
    }
  }

  ArmoryWindowAction MoveTo(ImVec2 at) {
    ImGui::GetIO().AddMousePosEvent(at.x, at.y);
    return Frame();
  }

  ArmoryWindowAction Click(ImGuiMouseButton button = ImGuiMouseButton_Left) {
    ImGuiIO& io = ImGui::GetIO();
    io.AddMouseButtonEvent(button, true);
    const ArmoryWindowAction pressed = Frame();
    io.AddMouseButtonEvent(button, false);
    return Merged(pressed, Frame());
  }

  void Search(const char* text) {
    const std::string_view wanted(text);
    const std::size_t length = std::min(wanted.size(), sizeof(state.search) - 1);
    std::copy_n(wanted.data(), length, state.search);
    state.search[length] = '\0';
    Settle();
  }

  [[nodiscard]] static const ImGuiWindow& Window() {
    const ImGuiWindow* window = ImGui::FindWindowByName("###armory");
    REQUIRE(window != nullptr);
    return *window;
  }

  // Balaie la colonne de la pièce jusqu'à survoler la pièce voulue, et rend le
  // milieu de sa ligne : le bouton du geste y est centré. La souris y reste.
  std::optional<ImVec2> FindRow(std::uint32_t piece_no) {
    const ImGuiWindow& window = Window();
    const float x = window.Pos.x + kNameInsetPixels;
    std::optional<float> top;
    float y = window.Pos.y;
    for (; y < window.Pos.y + window.Size.y; y += kSweepStepPixels) {
      const bool over = MoveTo(ImVec2(x, y)).hovered_piece == piece_no;
      if (over && !top.has_value()) {
        top = y;
      } else if (!over && top.has_value()) {
        break;
      }
    }
    if (!top.has_value()) {
      return std::nullopt;
    }
    const ImVec2 middle(x, (*top + y - kSweepStepPixels) * 0.5F);
    static_cast<void>(MoveTo(middle));
    return middle;
  }

  // Balaie la ligne depuis la droite : le premier survol de la pièce SANS objet
  // survolé est son bouton — le nom, lui, donne aussi l'objet.
  std::optional<ImVec2> FindGesture(std::uint32_t piece_no, float row_y) {
    const ImGuiWindow& window = Window();
    for (float x = window.Pos.x + window.Size.x - kEdgeInsetPixels;
         x > window.Pos.x + kNameInsetPixels; x -= kSweepStepPixels) {
      const ArmoryWindowAction action = MoveTo(ImVec2(x, row_y));
      if (action.hovered_piece == piece_no) {
        return action.hovered_id == 0 ? std::optional<ImVec2>(ImVec2(x, row_y)) : std::nullopt;
      }
    }
    return std::nullopt;
  }
};

// Une source de glisser comme celle de l'Inventory : une place du sac.
struct BagSource {
  ImVec2 at{0.0F, 0.0F};
  bool worn = false;

  void Draw() {
    ImGui::SetNextWindowPos(ImVec2(kViewport.width_px - 200.0F, 40.0F));
    ImGui::Begin("sac_d_essai", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::Button("objet");
    at = ImVec2((ImGui::GetItemRectMin().x + ImGui::GetItemRectMax().x) * 0.5F,
                (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) * 0.5F);
    if (ImGui::BeginDragDropSource()) {
      const ro::ui::ItemDrag carried{.item_id = 1201,
                                     .client_slot = kBagSlot,
                                     .from = ro::ui::ItemHolder::kInventory,
                                     .worn = worn};
      ImGui::SetDragDropPayload(ro::ui::kItemDragPayload, &carried, sizeof(carried));
      ImGui::TextUnformatted("objet");
      ImGui::EndDragDropSource();
    }
    ImGui::End();
  }
};

// Tire un objet du sac d'essai et le promène sur la fenêtre jusqu'à une cible
// qui l'accepte ; rend ce que le lâcher a produit.
[[nodiscard]] ArmoryWindowAction DropFromBag(ArmoryProbe& probe, BagSource& bag) {
  probe.also = [&bag] { bag.Draw(); };
  probe.Settle();
  ImGuiIO& io = ImGui::GetIO();
  static_cast<void>(probe.MoveTo(bag.at));
  io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
  static_cast<void>(probe.Frame());
  static_cast<void>(probe.MoveTo(ImVec2(bag.at.x - kDragTravelPixels, bag.at.y)));
  REQUIRE(ImGui::GetDragDropPayload() != nullptr);
  const ImGuiWindow& window = ArmoryProbe::Window();
  const float middle_x = window.Pos.x + window.Size.x * 0.5F;
  bool over_target = false;
  for (float y = window.Pos.y + window.Size.y; y > window.Pos.y && !over_target;
       y -= kSweepStepPixels) {
    static_cast<void>(probe.MoveTo(ImVec2(middle_x, y)));
    over_target = GImGui->DragDropAcceptIdCurr != 0;
  }
  REQUIRE(over_target);
  io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
  ArmoryWindowAction dropped = probe.Frame();
  probe.also = nullptr;
  return dropped;
}

// La recherche telle qu'un lecteur la ferait, sans la fonction essayée.
[[nodiscard]] bool Mentions(const ArmoryPieceView& piece, std::string_view needle) {
  bool found = ro::core::AsciiContainsFolded(piece.name, needle);
  for (const std::string_view card : piece.cards) {
    found = found || ro::core::AsciiContainsFolded(card, needle);
  }
  for (const std::string_view option : piece.options) {
    found = found || ro::core::AsciiContainsFolded(option, needle);
  }
  return found;
}

}  // namespace

TEST_CASE("Armurerie : la recherche lit le nom, les cards, les options et les sets",
          "[ui][armory]") {
  const std::array<std::string_view, 2> cards = {"Poring Card", "Thara Frog Card"};
  const std::array<std::string_view, 1> options = {"MATK +3%"};
  const std::array<std::uint16_t, 1> set_nos = {4};
  const std::array<ro::ui::ArmorySetView, 1> sets = {
      ro::ui::ArmorySetView{.set_no = 4, .name = "Set MVP"}};
  ArmoryPieceView piece;
  piece.name = "+7 Glorious Blade [2]";
  piece.cards = cards;
  piece.options = options;
  piece.set_nos = set_nos;

  CHECK(ro::ui::ArmoryPieceMatches(piece, sets, ""));
  CHECK(ro::ui::ArmoryPieceMatches(piece, sets, "glorious"));
  CHECK(ro::ui::ArmoryPieceMatches(piece, sets, "THARA"));
  CHECK(ro::ui::ArmoryPieceMatches(piece, sets, "matk"));
  CHECK(ro::ui::ArmoryPieceMatches(piece, sets, "mvp"));
  CHECK_FALSE(ro::ui::ArmoryPieceMatches(piece, sets, "Raydric"));
  // Un set que la vue ne connaît pas ne se cherche pas.
  CHECK_FALSE(ro::ui::ArmoryPieceMatches(piece, {}, "mvp"));
}

TEST_CASE("Armurerie : refermée, elle rend le verrou une fois", "[ui][armory]") {
  ArmoryProbe probe(kSmallSample);
  CHECK(probe.Frame().verb == ArmoryVerb::kNothing);
  CHECK(probe.Frame().verb == ArmoryVerb::kNothing);
  probe.state.open = false;
  CHECK(probe.Frame().verb == ArmoryVerb::kClose);
  CHECK(probe.Frame().verb == ArmoryVerb::kNothing);
}

TEST_CASE("Armurerie : les filtres comptent et trient", "[ui][armory]") {
  ArmoryProbe probe(kFullSample);
  probe.Settle();
  const auto& pieces = probe.sample.pieces;
  REQUIRE(probe.state.order.size() == pieces.size());
  for (std::size_t family = 0; family < ro::ui::kArmoryFamilyCount; ++family) {
    const auto expected = std::ranges::count_if(pieces, [&](const ArmoryPieceView& piece) {
      return static_cast<std::size_t>(piece.family) == family;
    });
    CHECK(probe.state.family_counts[family] == expected);
  }

  SECTION("une famille") {
    probe.state.family = ArmoryFamily::kWeapon;
    probe.Settle();
    REQUIRE(probe.state.order.size() == static_cast<std::size_t>(probe.state.family_counts[1]));
    for (const int rank : probe.state.order) {
      CHECK(pieces[static_cast<std::size_t>(rank)].family == ArmoryFamily::kWeapon);
    }
  }
  SECTION("les deux cases") {
    probe.state.wearable_only = true;
    probe.state.outside_sets_only = true;
    probe.Settle();
    const auto expected = std::ranges::count_if(pieces, [](const ArmoryPieceView& piece) {
      return piece.wearable_here && piece.set_nos.empty();
    });
    CHECK(probe.state.order.size() == static_cast<std::size_t>(expected));
    CHECK(probe.state.filtered_total == expected);
  }
  SECTION("la recherche, sur les cards et les options") {
    for (const std::string_view needle :
         {ro::test_support::kSampleRareCard, ro::test_support::kSampleRareOption}) {
      probe.Search(std::string(needle).c_str());
      const auto expected = std::ranges::count_if(
          pieces, [&](const ArmoryPieceView& piece) { return Mentions(piece, needle); });
      REQUIRE(expected > 0);
      CHECK(probe.state.order.size() == static_cast<std::size_t>(expected));
    }
  }
  SECTION("le tri par endroit, puis par nom") {
    probe.state.sort = ArmorySort::kPlace;
    probe.Settle();
    for (std::size_t line = 1; line < probe.state.order.size(); ++line) {
      const ArmoryPieceView& before = pieces[static_cast<std::size_t>(probe.state.order[line - 1])];
      const ArmoryPieceView& after = pieces[static_cast<std::size_t>(probe.state.order[line])];
      REQUIRE(static_cast<int>(before.place) <= static_cast<int>(after.place));
      if (before.place == after.place && before.holder == after.holder) {
        REQUIRE(before.name <= after.name);
      }
    }
  }
  SECTION("une différence refait l'ordre") {
    probe.sample.Remove(0);
    probe.Settle();
    CHECK(probe.state.order.size() == pieces.size());
  }
}

TEST_CASE("Armurerie : à 3 000 pièces, seules les lignes visibles se posent", "[ui][armory]") {
  ArmoryProbe small(30);
  small.Settle();
  const int small_vertices = ImGui::GetDrawData()->TotalVtxCount;
  ArmoryProbe full(kFullSample);
  full.Settle();
  const int full_vertices = ImGui::GetDrawData()->TotalVtxCount;
  REQUIRE(full.state.order.size() == static_cast<std::size_t>(kFullSample));
  // Cent fois plus de pièces, et pas même deux fois plus de dessin.
  CHECK(full_vertices < 2 * small_vertices);
}

TEST_CASE("Armurerie : le geste de chaque ligne", "[ui][armory]") {
  ArmoryProbe probe(kSmallSample);
  probe.Settle();

  SECTION("une pièce rangée se prend") {
    probe.Search(kStoredName);
    const std::optional<ImVec2> row = probe.FindRow(kStoredPiece);
    REQUIRE(row.has_value());
    const std::optional<ImVec2> button = probe.FindGesture(kStoredPiece, row->y);
    REQUIRE(button.has_value());
    const ArmoryWindowAction action = probe.Click();
    CHECK(action.verb == ArmoryVerb::kWithdraw);
    CHECK(action.piece_no == kStoredPiece);
  }
  SECTION("une pièce sur moi se range") {
    probe.Search(kOnMeName);
    const std::optional<ImVec2> row = probe.FindRow(kOnMePiece);
    REQUIRE(row.has_value());
    REQUIRE(probe.FindGesture(kOnMePiece, row->y).has_value());
    const ArmoryWindowAction action = probe.Click();
    CHECK(action.verb == ArmoryVerb::kStore);
    CHECK(action.piece_no == kOnMePiece);
  }
  SECTION("une pièce ailleurs n'a aucun geste") {
    probe.Search(kElsewhereName);
    const std::optional<ImVec2> row = probe.FindRow(kElsewherePiece);
    REQUIRE(row.has_value());
    CHECK_FALSE(probe.FindGesture(kElsewherePiece, row->y).has_value());
  }
  SECTION("une commande en vol grise le geste") {
    probe.sample.pieces[kStoredPiece - 1].pending = true;
    probe.Search(kStoredName);
    const std::optional<ImVec2> row = probe.FindRow(kStoredPiece);
    REQUIRE(row.has_value());
    REQUIRE(probe.FindGesture(kStoredPiece, row->y).has_value());
    CHECK(probe.Click().verb == ArmoryVerb::kNothing);
  }
  SECTION("le double-clic reprend une pièce rangée") {
    probe.Search(kStoredName);
    REQUIRE(probe.FindRow(kStoredPiece).has_value());
    static_cast<void>(probe.Click());
    const ArmoryWindowAction action = probe.Click();
    CHECK(action.verb == ArmoryVerb::kWithdraw);
    CHECK(action.piece_no == kStoredPiece);
  }
}

TEST_CASE("Armurerie : une pièce rangée se glisse avec son numéro", "[ui][armory]") {
  ArmoryProbe probe(kSmallSample);
  probe.Search(kStoredName);
  const std::optional<ImVec2> row = probe.FindRow(kStoredPiece);
  REQUIRE(row.has_value());
  ImGuiIO& io = ImGui::GetIO();
  io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
  static_cast<void>(probe.Frame());
  static_cast<void>(probe.MoveTo(ImVec2(row->x + kDragTravelPixels, row->y)));
  static_cast<void>(probe.Frame());
  const ImGuiPayload* carried = ImGui::GetDragDropPayload();
  REQUIRE(carried != nullptr);
  REQUIRE(carried->IsDataType(ro::ui::kArmoryPieceDragPayload));
  CHECK(static_cast<const ro::ui::ArmoryPieceDrag*>(carried->Data)->piece_no == kStoredPiece);
  io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
  static_cast<void>(probe.Frame());
}

TEST_CASE("Armurerie : un objet de l'Inventory lâché sur la zone se dépose", "[ui][armory]") {
  ArmoryProbe probe(kSmallSample);
  BagSource bag;
  SECTION("un objet du sac") {
    const ArmoryWindowAction action = DropFromBag(probe, bag);
    CHECK(action.verb == ArmoryVerb::kDeposit);
    CHECK(action.bag_slot == kBagSlot);
    CHECK_FALSE(action.deposit_worn);
  }
  SECTION("une pièce portée le dit") {
    bag.worn = true;
    const ArmoryWindowAction action = DropFromBag(probe, bag);
    CHECK(action.verb == ArmoryVerb::kDeposit);
    CHECK(action.deposit_worn);
  }
}

TEST_CASE("Armurerie : ranger l'équipement non porté", "[ui][armory]") {
  ArmoryProbe probe(kSmallSample);
  probe.Settle();
  // Le bouton est à droite, sous la zone de dépôt : on clique en descendant
  // depuis le milieu de la fenêtre jusqu'à ce qu'il réponde. Jamais depuis le
  // bas : un clic sur la bordure saisit la fenêtre pour la redimensionner.
  const auto sweep = [&probe] {
    const ImGuiWindow& window = ArmoryProbe::Window();
    const float x = window.Pos.x + window.Size.x - 3.0F * kEdgeInsetPixels;
    for (float y = window.Pos.y + window.Size.y * 0.5F;
         y < window.Pos.y + window.Size.y - kEdgeInsetPixels; y += kSweepStepPixels) {
      static_cast<void>(probe.MoveTo(ImVec2(x, y)));
      if (probe.Click().verb == ArmoryVerb::kStoreUnworn) {
        return true;
      }
    }
    return false;
  };
  CHECK(sweep());
  // Rien à ranger : le bouton se grise.
  probe.sample.view.unworn_count = 0;
  CHECK_FALSE(sweep());
}

TEST_CASE("Armurerie : en trois langues, aucun texte ne manque", "[ui][armory]") {
  const FrenchAfter french_after;
  // LES CATALOGUES DU DÉPÔT, deux dossiers au-dessus de cette source : CMake
  // compile chaque source par son chemin absolu.
  const std::filesystem::path folder =
      std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() / "lang";
  REQUIRE(std::filesystem::exists(folder / "en.txt"));
  struct Language {
    const char* code;
    const char* title_word;
  };
  for (const Language language :
       {Language{"fr", "Armurerie"}, Language{"en", "Armory"}, Language{"es", "Armería"}}) {
    CAPTURE(language.code);
    if (std::string_view(language.code) == "fr") {
      ro::core::UseFrench();
    } else {
      REQUIRE(ro::core::LoadLanguage(folder / (std::string(language.code) + ".txt"), language.code)
                  .has_value());
    }
    ArmoryProbe probe(kFullSample);
    probe.sample.view.blocked = true;
    probe.sample.view.loading = true;
    probe.sample.view.notice = "verdict";
    probe.sample.view.notice_tone = ro::ui::ArmoryTone::kRefusal;
    probe.Settle();
    CHECK(probe.state.title.starts_with(language.title_word));
    // Le survol montre l'infobulle, le clic droit ouvre le menu.
    probe.state.sort = ArmorySort::kPlace;
    probe.Settle();
    const std::optional<ImVec2> row =
        probe.FindRow(probe.sample.pieces[static_cast<std::size_t>(probe.state.order[0])].piece_no);
    REQUIRE(row.has_value());
    static_cast<void>(probe.Click(ImGuiMouseButton_Right));
    static_cast<void>(probe.Frame());
    // Sans nom de personnage, puis sans pièce, puis sans réponse à la recherche.
    probe.sample.view.character_name = {};
    probe.Search("introuvable");
    ArmoryProbe empty(0);
    empty.Settle();
    const std::vector<std::string> missing = ro::core::MissingTexts();
    for (const std::string& text : missing) {
      UNSCOPED_INFO(text);
    }
    CHECK(missing.empty());
  }
}
