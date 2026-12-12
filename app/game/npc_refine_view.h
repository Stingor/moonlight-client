#pragma once

// L'AFFINAGE PAR PNJ VU PAR LA FENÊTRE : ce que le modèle et la mise en scène
// deviennent à l'écran, ce que chaque refus et chaque résultat disent.
//
// ⚠ À PART DE L'ÉTAGE, ET SANS FIL NI TEXTURE : les noms, les icônes et l'art
// arrivent par `NpcRefineLooks`, ce qui laisse tout ceci s'essayer sur un banc.

#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "ro/sim/inventory.h"
#include "ro/sim/npc_refine.h"
#include "ro/ui/npc_refine_window.h"

namespace moonclient {

// Ce que le joueur lit quand une pièce ou une demande est refusée ; `item_name`
// nomme l'objet qui manque.
[[nodiscard]] std::string NpcRefineRefusalText(ro::sim::NpcRefineRefusal refusal,
                                               std::string_view item_name = {});

// CE QU'UN ÉCHEC COÛTERAIT, dit au choix d'un minerai ; vide quand on ne sait pas.
[[nodiscard]] std::string RefineRiskText(ro::sim::RefineFailureRisk risk);

// LA LIGNE DE CONVERSATION D'UN RÉSULTAT, nommant la pièce et ses niveaux.
[[nodiscard]] std::string NpcRefineResultLine(const ro::sim::NpcRefineOutcome& outcome,
                                              std::string_view piece_name);

// L'état que le cadre montre après ce résultat.
[[nodiscard]] ro::ui::RefinePhase PhaseOfResult(ro::sim::NpcRefineResult result) noexcept;

// UNE PIÈCE NE SE POSE QU'AVANT LA TENTATIVE, comme au jeu : sur l'écran d'un
// résultat, « Encore » vise la pièce montrée, et une autre pièce attend le retour.
[[nodiscard]] bool NpcRefineMayChoose(ro::ui::RefinePhase phase) noexcept;

// LA PIÈCE QU'UNE DEMANDE VISE : la pièce posée quand elle est prête, la pièce de
// l'écran après un résultat ; aucune ailleurs.
[[nodiscard]] std::optional<std::uint16_t> NpcRefineShownSlot(
    ro::ui::RefinePhase phase, std::optional<std::uint16_t> chosen_slot,
    std::optional<std::uint16_t> result_slot) noexcept;

// Ce qu'on lit en voulant poser une pièce sur l'écran d'un résultat.
[[nodiscard]] std::string NpcRefineGoBackText();

// D'où viennent les noms, les icônes et l'art.
struct NpcRefineLooks {
  std::function<std::string(const ro::sim::InventoryItem&)> name_of_held;
  std::function<std::string(std::uint32_t)> name_of_id;
  std::function<ro::ui::SkinImage(std::uint32_t)> icon_of;
  // Une image sous le dossier d'interface.
  std::function<ro::ui::SkinImage(std::string_view)> art_of;
  std::function<ro::ui::SkinImage(std::uint8_t)> grade_badge_of;
  // Ce que l'item_db du serveur dit d'un objet ; vrai quand on ne le sait pas.
  std::function<bool(std::uint32_t)> refineable;
};

// CE QUE L'ÉTAGE SAIT, pour une image.
struct NpcRefineFacts {
  const ro::sim::NpcRefine& refine;
  const ro::sim::Inventory& inventory;
  const NpcRefineLooks& looks;
  ro::ui::RefinePhase phase = ro::ui::RefinePhase::kWait;
  int frame = 0;
  // Le minerai choisi (0 : aucun), et la bénédiction cochée.
  std::uint32_t material_id = 0;
  bool blessing_on = false;
  // LA PIÈCE MONTRÉE : celle du sac, ou celle d'avant la tentative pendant le
  // travail et après une casse. Nulle en attente.
  const ro::sim::InventoryItem* piece = nullptr;
  // L'avis, déjà écrit, et s'il met en garde.
  std::string_view notice;
  bool notice_warns = false;
  // « Encore » est permis.
  bool again_lit = false;
  // Une demande attend sa réponse.
  bool waiting = false;
};

// Le nombre d'images du travail pendant lesquelles la chance reste écrite.
inline constexpr int kWorkFramesWithRate = 3;

// Compose la vue, et garde ce vers quoi elle pointe jusqu'à la prochaine.
class NpcRefineViewComposer {
 public:
  [[nodiscard]] const ro::ui::NpcRefineView& Compose(const NpcRefineFacts& facts);

 private:
  [[nodiscard]] std::string_view Keep(std::string text);
  void ComposeArt(const NpcRefineFacts& facts);
  void ComposeSlots(const NpcRefineFacts& facts);
  void ComposePieces(const NpcRefineFacts& facts);
  void ComposeTexts(const NpcRefineFacts& facts);

  // LES VUES POINTENT DANS CES TEXTES : une file, dont un ajout ne déplace rien.
  std::deque<std::string> texts_;
  std::vector<ro::ui::RefineMaterialView> materials_;
  std::vector<ro::ui::RefinePieceView> pieces_;
  ro::ui::NpcRefineView view_;
};

}  // namespace moonclient
