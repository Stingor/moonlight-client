// La boîte de confirmation : quand elle paraît, et ce qu'elle rend.

#include "ro/ui/modal_box.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/render/skin_pieces.h"
#include "ro/ui/skin_palette.h"
#include "ro/ui/ui_context.h"

using ro::ui::AskModal;
using ro::ui::DrawModalBox;
using ro::ui::ModalAnswer;
using ro::ui::SkinArt;

namespace {

constexpr ro::ui::Viewport kViewport{.width_px = 1280.0F, .height_px = 720.0F};
constexpr float kFrameSeconds = 1.0F / 60.0F;

constexpr const char* kBoxId = "##une_question";
constexpr const char* kQuestion = "Tout effacer ?";

// Sans art : la boîte s'ouvre quand même, en fenêtre ordinaire. C'est ce qu'on
// mesure ici — la mécanique, pas la peinture.
const SkinArt kNoArt;

// Une image de jeu : la boîte est dessinée, et l'on rend ce qu'elle répond.
[[nodiscard]] ModalAnswer OneFrame(ro::ui::UiContext& ui) {
  ui.BeginFrame(kViewport, kFrameSeconds);
  const ModalAnswer answer = DrawModalBox(kBoxId, kQuestion, "Oui", "Non", kNoArt);
  ui.EndFrame();
  return answer;
}

constexpr float kPiecePixels = 8.0F;

// Tout l'habillage présent : la boîte peint son cadre et son corps clair.
[[nodiscard]] SkinArt PaintedArt() {
  SkinArt art;
  for (std::size_t rank = 0; rank < ro::render::kSkinPieceCount; ++rank) {
    art.Set(static_cast<ro::render::SkinPiece>(rank),
            ro::ui::SkinImage{.id = 1, .width = kPiecePixels, .height = kPiecePixels});
  }
  return art;
}

// La boîte a-t-elle été dessinée à la dernière image ? ⚠ ON LIT `WasActive` :
// `Active` ne vaut que PENDANT l'image, et se retrouve toujours faux une fois
// la trame close.
[[nodiscard]] bool BoxShown() {
  const ImGuiWindow* box = ImGui::FindWindowByName(kBoxId);
  return box != nullptr && box->WasActive;
}

}  // namespace

TEST_CASE("Boîte modale : elle ne paraît pas tant qu'on ne l'a pas demandée", "[ui][modale]") {
  ro::ui::UiContext ui;
  CHECK(OneFrame(ui) == ModalAnswer::kWaiting);
  // ⚠ ET RIEN N'EST DESSINÉ : une boîte qui existerait en permanence, même
  // invisible, retiendrait le clic et le clavier du jeu.
  CHECK_FALSE(BoxShown());
}

TEST_CASE("Boîte modale : demandée, elle s'ouvre et attend", "[ui][modale]") {
  ro::ui::UiContext ui;
  ui.BeginFrame(kViewport, kFrameSeconds);
  AskModal(kBoxId);
  static_cast<void>(DrawModalBox(kBoxId, kQuestion, "Oui", "Non", kNoArt));
  ui.EndFrame();

  // Elle est là, et elle attend : personne n'a répondu.
  CHECK(OneFrame(ui) == ModalAnswer::kWaiting);
  CHECK(BoxShown());
}

TEST_CASE("Boîte modale : elle s'élargit pour contenir ses deux boutons", "[ui][modale]") {
  // 🔴 LES BOUTONS PRENNENT LA LARGEUR DU PLUS LONG LIBELLÉ : un « oui » long
  // poussait le « non » hors du cadre, coupé par le bord de la boîte.
  constexpr const char* kLongYes = "Tenter l'enchantement sur cette pièce";
  ro::ui::UiContext ui;
  ui.BeginFrame(kViewport, kFrameSeconds);
  AskModal(kBoxId);
  static_cast<void>(DrawModalBox(kBoxId, kQuestion, kLongYes, "Annuler", kNoArt));
  ui.EndFrame();

  ui.BeginFrame(kViewport, kFrameSeconds);
  static_cast<void>(DrawModalBox(kBoxId, kQuestion, kLongYes, "Annuler", kNoArt));
  const ImGuiWindow* box = ImGui::FindWindowByName(kBoxId);
  REQUIRE(box != nullptr);
  const float inner_right = box->Pos.x + box->Size.x - box->WindowPadding.x;
  const float content_right = box->DC.CursorMaxPos.x;
  ui.EndFrame();
  CHECK(content_right <= inner_right);
}

TEST_CASE("Boîte modale : peinte, elle écrit à l'encre de la peau, même hors d'une fenêtre",
          "[ui][modale]") {
  // 🔴 LE CORPS EST CLAIR, DONC L'ENCRE DOIT ÊTRE SOMBRE, et personne d'autre
  // que la boîte ne le garantit : une invitation reçue en pleine carte n'est
  // dans aucune fenêtre habillée, et héritait de l'encre blanche d'ImGui.
  ro::ui::UiContext ui;
  const SkinArt art = PaintedArt();
  ui.BeginFrame(kViewport, kFrameSeconds);
  AskModal(kBoxId);
  static_cast<void>(DrawModalBox(kBoxId, kQuestion, "Oui", "Non", art));
  ui.EndFrame();

  ui.BeginFrame(kViewport, kFrameSeconds);
  static_cast<void>(DrawModalBox(kBoxId, kQuestion, "Oui", "Non", art));
  const ImGuiWindow* box = ImGui::FindWindowByName(kBoxId);
  REQUIRE(box != nullptr);
  bool inked = false;
  for (const ImDrawVert& vertex : box->DrawList->VtxBuffer) {
    inked = inked || vertex.col == ro::ui::kSkinTextColor;
  }
  ui.EndFrame();
  CHECK(inked);
}

TEST_CASE("Boîte modale : Échap vaut non, et la referme", "[ui][modale]") {
  ro::ui::UiContext ui;
  ui.BeginFrame(kViewport, kFrameSeconds);
  AskModal(kBoxId);
  static_cast<void>(DrawModalBox(kBoxId, kQuestion, "Oui", "Non", kNoArt));
  ui.EndFrame();
  REQUIRE(OneFrame(ui) == ModalAnswer::kWaiting);

  // ⚠ UNE BOÎTE MODALE QU'ON NE PEUT PAS CONGÉDIER AU CLAVIER RETIENT LE JEU
  // ENTIER : elle prend le clic et les touches tant qu'elle est là.
  ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, true);
  CHECK(OneFrame(ui) == ModalAnswer::kNo);

  // Et elle est refermée : la question ne se repose pas toute seule.
  ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, false);
  CHECK(OneFrame(ui) == ModalAnswer::kWaiting);
  // ⚠ UNE IMAGE DE PLUS AVANT DE CONSTATER SA DISPARITION. `WasActive` porte
  // l'image PRÉCÉDENTE, et la boîte était encore dessinée sur celle où elle a
  // répondu — c'est dans son corps qu'on a lu la touche. Regarder trop tôt
  // mesurerait la boîte au moment où elle se ferme.
  CHECK(OneFrame(ui) == ModalAnswer::kWaiting);
  CHECK_FALSE(BoxShown());
}

TEST_CASE("Boîte modale : Entrée ne vaut oui que si la question l'accepte", "[ui][modale]") {
  const auto answer_to_enter = [](ro::ui::ModalEnter enter) {
    ro::ui::UiContext ui;
    ui.BeginFrame(kViewport, kFrameSeconds);
    AskModal(kBoxId);
    static_cast<void>(DrawModalBox(kBoxId, kQuestion, "Oui", "Non", kNoArt, enter));
    ui.EndFrame();
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Enter, true);
    ui.BeginFrame(kViewport, kFrameSeconds);
    const ModalAnswer answer = DrawModalBox(kBoxId, kQuestion, "Oui", "Non", kNoArt, enter);
    ui.EndFrame();
    return answer;
  };
  CHECK(answer_to_enter(ro::ui::ModalEnter::kIgnored) == ModalAnswer::kWaiting);
  CHECK(answer_to_enter(ro::ui::ModalEnter::kYes) == ModalAnswer::kYes);
}

TEST_CASE("Boîte modale : sa case n'est pas touchée tant qu'on ne la clique pas", "[ui][modale]") {
  // ⚠ L'APPELANT LIT LA CASE AU « OUI » : une boîte qui la remettrait d'elle-même
  // à zéro, ou la cocherait, déciderait à la place du joueur.
  ro::ui::UiContext ui;
  bool ticked = true;
  const ro::ui::ModalCheck check{.label = "Ne plus demander", .ticked = &ticked};
  ui.BeginFrame(kViewport, kFrameSeconds);
  AskModal(kBoxId);
  static_cast<void>(
      DrawModalBox(kBoxId, kQuestion, "Oui", "Non", kNoArt, ro::ui::ModalEnter::kYes, check));
  ui.EndFrame();
  ImGui::GetIO().AddKeyEvent(ImGuiKey_Enter, true);
  ui.BeginFrame(kViewport, kFrameSeconds);
  CHECK(DrawModalBox(kBoxId, kQuestion, "Oui", "Non", kNoArt, ro::ui::ModalEnter::kYes, check) ==
        ModalAnswer::kYes);
  ui.EndFrame();
  CHECK(ticked);
}
