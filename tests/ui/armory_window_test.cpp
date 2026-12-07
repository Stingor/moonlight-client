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
#include "ro/ui/shortcut_bar.h"

#include "armory_probe.h"
#include "armory_samples.h"

using ro::test_support::ArmoryBagSource;
using ro::test_support::ArmoryProbe;
using ro::test_support::ArmorySample;
using ro::test_support::DropHere;
using ro::test_support::FrenchAfter;
using ro::test_support::GrabFromBag;
using ro::test_support::kDragTravelPixels;
using ro::test_support::kEdgeInsetPixels;
using ro::test_support::kSweepStepPixels;
using ro::ui::ArmoryFamily;
using ro::ui::ArmoryPieceView;
using ro::ui::ArmoryPlace;
using ro::ui::ArmorySort;
using ro::ui::ArmoryTab;
using ro::ui::ArmoryVerb;
using ro::ui::ArmoryWindowAction;
using ro::ui::ArmoryWindowState;

namespace {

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

// La sonde ouverte sur l'onglet Pièces, celui que ces essais manient.
struct PiecesProbe : ArmoryProbe {
  explicit PiecesProbe(int piece_count) : ArmoryProbe(piece_count, ArmoryTab::kPieces) {}
};

// Tire un objet du sac d'essai et le promène sur la fenêtre, depuis le bas —
// la zone de dépôt est la première cible qu'il croise —, jusqu'à une cible
// qui l'accepte ; rend ce que le lâcher a produit, rien si aucune cible ne
// s'est posée.
[[nodiscard]] std::optional<ArmoryWindowAction> DropFromBag(PiecesProbe& probe,
                                                            ArmoryBagSource& bag) {
  GrabFromBag(probe, bag);
  const ImGuiWindow& window = ArmoryProbe::Window();
  const float middle_x = window.Pos.x + window.Size.x * 0.5F;
  bool over_target = false;
  for (float y = window.Pos.y + window.Size.y; y > window.Pos.y && !over_target;
       y -= kSweepStepPixels) {
    static_cast<void>(probe.MoveTo(ImVec2(middle_x, y)));
    over_target = GImGui->DragDropAcceptIdCurr != 0;
  }
  const ArmoryWindowAction dropped = DropHere(probe);
  if (!over_target) {
    return std::nullopt;
  }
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
  PiecesProbe probe(kSmallSample);
  CHECK(probe.Frame().verb == ArmoryVerb::kNothing);
  CHECK(probe.Frame().verb == ArmoryVerb::kNothing);
  probe.state.open = false;
  CHECK(probe.Frame().verb == ArmoryVerb::kClose);
  CHECK(probe.Frame().verb == ArmoryVerb::kNothing);
}

TEST_CASE("Armurerie : les filtres comptent et trient", "[ui][armory]") {
  PiecesProbe probe(kFullSample);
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
      probe.Search(needle);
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

namespace {

// LE BAS DE LA BARRE DES ONGLETS de l'armurerie, en y d'écran.
[[nodiscard]] float BelowTabBar() {
  const ImGuiWindow* root = &ArmoryProbe::Window();
  std::optional<float> bottom;
  for (int rank = 0; rank < GImGui->TabBars.GetMapSize() && !bottom.has_value(); ++rank) {
    const ImGuiTabBar* bar = GImGui->TabBars.TryGetMapData(rank);
    if (bar != nullptr && bar->Tabs.Size > 0 && bar->BarRect.Min.x >= root->Pos.x &&
        bar->BarRect.Max.x <= root->Pos.x + root->Size.x && bar->BarRect.Min.y >= root->Pos.y &&
        bar->BarRect.Max.y <= root->Pos.y + root->Size.y) {
      bottom = bar->BarRect.Max.y;
    }
  }
  REQUIRE(bottom.has_value());
  return *bottom;
}

// LA RANGÉE DES FAMILLES, sous les onglets : clique en la balayant jusqu'à ce
// que `reached` dise vrai ; faux si rien n'y mène.
bool ClickFamilyRowUntil(PiecesProbe& probe, const std::function<bool()>& reached) {
  constexpr float kClickStepPixels = 12.0F;
  constexpr float kRowsSwept = 2.0F;
  const ImGuiWindow& window = ArmoryProbe::Window();
  const float row = ImGui::GetFrameHeightWithSpacing();
  const float top = BelowTabBar();
  for (float y = top; y < top + kRowsSwept * row; y += kSweepStepPixels) {
    for (float x = window.Pos.x + kEdgeInsetPixels; x < window.Pos.x + window.Size.x;
         x += kClickStepPixels) {
      static_cast<void>(probe.MoveTo(ImVec2(x, y)));
      static_cast<void>(probe.Click());
      if (reached()) {
        return true;
      }
    }
  }
  return false;
}

[[nodiscard]] bool IsCostume(const ArmoryPieceView& piece) {
  return piece.family == ArmoryFamily::kCostume;
}

}  // namespace

TEST_CASE("Armurerie : « Équipements » montre tout sauf les costumes", "[ui][armory]") {
  constexpr int kSample = 120;
  // Un chiffre que des noms de toutes familles portent, et une pièce sur trois
  // en favori : des costumes passent les deux.
  constexpr std::string_view kNeedle = "1";
  constexpr std::size_t kFavoriteEvery = 3;
  PiecesProbe probe(kSample);
  probe.Settle();
  const auto& pieces = probe.sample.pieces;
  REQUIRE(std::ranges::count_if(pieces, IsCostume) > 0);
  REQUIRE(ClickFamilyRowUntil(probe, [&probe] { return probe.state.equipment_only; }));
  CHECK_FALSE(probe.state.family.has_value());
  probe.Settle();

  SECTION("aucun costume, et rien d'autre de retiré") {
    const auto expected = std::ranges::count_if(
        pieces, [](const ArmoryPieceView& piece) { return !IsCostume(piece); });
    CHECK(probe.state.order.size() == static_cast<std::size_t>(expected));
    for (const int rank : probe.state.order) {
      CHECK_FALSE(IsCostume(pieces[static_cast<std::size_t>(rank)]));
    }
    // SON COMPTE : celui de « Tout », moins les costumes.
    CHECK(ro::ui::ArmoryEquipmentCount(probe.state) == expected);
  }
  SECTION("sous la recherche et les favoris") {
    for (std::size_t rank = 0; rank < probe.sample.pieces.size(); rank += kFavoriteEvery) {
      probe.sample.pieces[rank].favorite = true;
    }
    probe.state.favorites_only = true;
    probe.Search(kNeedle);
    // La recherche lit aussi les sets : la même fonction que la fenêtre.
    const auto kept = [&probe, kNeedle](const ArmoryPieceView& piece) {
      return piece.favorite && ro::ui::ArmoryPieceMatches(piece, probe.sample.view.sets, kNeedle);
    };
    // LE FILTRE A DE QUOI MORDRE : des costumes passent la recherche.
    REQUIRE(std::ranges::count_if(pieces, [&kept](const ArmoryPieceView& piece) {
              return kept(piece) && IsCostume(piece);
            }) > 0);
    const auto expected = std::ranges::count_if(
        pieces, [&kept](const ArmoryPieceView& piece) { return kept(piece) && !IsCostume(piece); });
    REQUIRE(expected > 0);
    CHECK(probe.state.order.size() == static_cast<std::size_t>(expected));
    CHECK(ro::ui::ArmoryEquipmentCount(probe.state) == expected);
  }
  SECTION("une famille le remplace") {
    REQUIRE(ClickFamilyRowUntil(probe, [&probe] { return probe.state.family.has_value(); }));
    CHECK_FALSE(probe.state.equipment_only);
  }
  SECTION("« Tout » le lève") {
    // « Tout » précède les familles : c'est le premier clic qui change l'état.
    REQUIRE(ClickFamilyRowUntil(
        probe, [&probe] { return probe.state.family.has_value() || !probe.state.equipment_only; }));
    CHECK_FALSE(probe.state.family.has_value());
  }
}

TEST_CASE("Armurerie : à 3 000 pièces, seules les lignes visibles se posent", "[ui][armory]") {
  PiecesProbe small(30);
  small.Settle();
  const int small_vertices = ImGui::GetDrawData()->TotalVtxCount;
  PiecesProbe full(kFullSample);
  full.Settle();
  const int full_vertices = ImGui::GetDrawData()->TotalVtxCount;
  REQUIRE(full.state.order.size() == static_cast<std::size_t>(kFullSample));
  // Cent fois plus de pièces, et pas même deux fois plus de dessin.
  CHECK(full_vertices < 2 * small_vertices);
}

TEST_CASE("Armurerie : le geste de chaque ligne", "[ui][armory]") {
  PiecesProbe probe(kSmallSample);
  probe.Settle();

  SECTION("une pièce rangée se prend") {
    probe.Search(kStoredName);
    const std::optional<ImVec2> row = probe.FindRow(kStoredPiece);
    REQUIRE(row.has_value());
    const std::optional<ImVec2> button = probe.FindGesture(kStoredPiece, row->y, 1);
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
    REQUIRE(probe.FindGesture(kStoredPiece, row->y, 1).has_value());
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
  SECTION("Alt + clic droit reprend une pièce rangée, sans menu") {
    probe.Search(kStoredName);
    REQUIRE(probe.FindRow(kStoredPiece).has_value());
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Alt, true);
    const ArmoryWindowAction action = probe.Click(ImGuiMouseButton_Right);
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Alt, false);
    CHECK(action.verb == ArmoryVerb::kWithdraw);
    CHECK(action.piece_no == kStoredPiece);
    CHECK(GImGui->OpenPopupStack.empty());
  }
}

TEST_CASE("Armurerie : une pièce rangée se glisse avec son numéro", "[ui][armory]") {
  PiecesProbe probe(kSmallSample);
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
  PiecesProbe probe(kSmallSample);
  ArmoryBagSource bag{.slot = kBagSlot};
  SECTION("un objet du sac") {
    const std::optional<ArmoryWindowAction> action = DropFromBag(probe, bag);
    REQUIRE(action.has_value());
    CHECK(action->verb == ArmoryVerb::kDeposit);
    CHECK(action->bag_slot == kBagSlot);
  }
  SECTION("une pièce portée se dépose aussi") {
    bag.worn = true;
    const std::optional<ArmoryWindowAction> action = DropFromBag(probe, bag);
    REQUIRE(action.has_value());
    CHECK(action->verb == ArmoryVerb::kDeposit);
  }
  SECTION("ce que l'armurerie refuserait ne trouve pas de cible") {
    bag.armory_takes = false;
    const std::optional<ArmoryWindowAction> action = DropFromBag(probe, bag);
    CHECK_FALSE(action.has_value());
  }
}

TEST_CASE("Armurerie : ranger l'équipement non porté", "[ui][armory]") {
  PiecesProbe probe(kSmallSample);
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
  // Ni quand la session ne tient pas l'armurerie, ni quand sa liste est
  // incomplète : le serveur refuserait, ou la fenêtre mentirait.
  probe.sample.view.unworn_count = 2;
  probe.sample.view.unheld = true;
  CHECK_FALSE(sweep());
  probe.sample.view.unheld = false;
  probe.sample.view.incomplete = true;
  CHECK_FALSE(sweep());
}

TEST_CASE("Armurerie : non tenue, la fenêtre offre de réessayer", "[ui][armory]") {
  PiecesProbe probe(kSmallSample);
  probe.sample.view.unheld = true;
  probe.sample.view.retry_offered = true;
  probe.Settle();
  // LE BOUTON SUIT LA LIGNE D'ÉTAT, sous la recherche : on clique la moitié
  // haute du corps, sous la barre de titre dont la croix fermerait la fenêtre.
  const auto retried = [&probe] {
    constexpr float kAcrossStepPixels = 10.0F;
    const ImGuiWindow& window = ArmoryProbe::Window();
    for (float y = window.Pos.y + window.TitleBarHeight + kSweepStepPixels;
         y < window.Pos.y + window.Size.y * 0.5F; y += kSweepStepPixels) {
      for (float x = window.Pos.x + kEdgeInsetPixels;
           x < window.Pos.x + window.Size.x - kEdgeInsetPixels; x += kAcrossStepPixels) {
        static_cast<void>(probe.MoveTo(ImVec2(x, y)));
        if (probe.Click().verb == ArmoryVerb::kRetry) {
          return true;
        }
      }
    }
    return false;
  };
  CHECK(retried());
  probe.sample.view.retry_offered = false;
  CHECK_FALSE(retried());
}

TEST_CASE("Armurerie : le bilan d'un geste groupé tient dans la fenêtre", "[ui][armory]") {
  PiecesProbe probe(kSmallSample);
  probe.sample.view.notice =
      "19 pièce(s) prise(s) sur 20. Première refusée, « Épée longue du chevalier errant » : "
      "Cette pièce n'a pas d'identifiant et ne peut pas être rangée dans l'armurerie. "
      "Passez-la par le storage et reprenez-la, puis réessayez.";
  for (const ro::ui::ArmoryTone tone : {ro::ui::ArmoryTone::kRefusal, ro::ui::ArmoryTone::kDone}) {
    probe.sample.view.notice_tone = tone;
    probe.Settle();
    const ImGuiWindow& window = ArmoryProbe::Window();
    // Ce que le corps demande tient dans ce que la fenêtre montre.
    CHECK(window.ContentSizeIdeal.x + 2.0F * window.WindowPadding.x <= window.Size.x + 1.0F);
  }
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
    PiecesProbe probe(kFullSample);
    probe.sample.view.blocked = true;
    probe.sample.view.loading = true;
    probe.sample.view.notice = "verdict";
    probe.sample.view.notice_tone = ro::ui::ArmoryTone::kRefusal;
    probe.sample.view.retry_offered = true;
    probe.Settle();
    // Non tenue, puis tenue d'une liste incomplète.
    probe.sample.view.blocked = false;
    probe.sample.view.unheld = true;
    probe.Settle();
    probe.sample.view.unheld = false;
    probe.sample.view.incomplete = true;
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
    PiecesProbe empty(0);
    empty.Settle();
    const std::vector<std::string> missing = ro::core::MissingTexts();
    for (const std::string& text : missing) {
      UNSCOPED_INFO(text);
    }
    CHECK(missing.empty());
  }
}
