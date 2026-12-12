#pragma once

// L'AFFINAGE PAR PNJ, DANS LA BOUCLE DE LA PARTIE : la séance que le serveur
// ouvre et que le client doit fermer, la mise en scène du cadre du jeu, ce que
// ses gestes deviennent sur le fil, et ce qui se dit au chat.
//
// 🔴 UN RÉSULTAT SE DIT AU CHAT À LA FIN DU TRAVAIL quand la fenêtre le met en
// scène, aussitôt sinon — un affinage par script, fenêtre fermée.

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "ro/sim/inventory.h"
#include "ro/sim/npc_refine.h"
#include "ro/ui/npc_refine_window.h"

#include "game/interface_sound.h"
#include "game/npc_refine_scene.h"
#include "game/npc_refine_view.h"
#include "game/npc_shop_stage.h"
#include "game/trade_items.h"

namespace moonclient {

class NpcRefineStage {
 public:
  [[nodiscard]] ro::sim::NpcRefine& refine() noexcept { return refine_; }
  [[nodiscard]] const ro::sim::NpcRefine& refine() const noexcept { return refine_; }

  // Une partie commence : rien de la précédente ne survit.
  void StartSession();

  // LE DOUBLE-CLIC D'UNE PIÈCE DE L'INVENTORY : vrai quand la fenêtre est
  // ouverte et le prend, au lieu de l'équiper.
  bool TakeFromInventory(std::uint16_t client_slot) noexcept;

  // L'IMAGE : la réponse de la fenêtre à l'image précédente, la demande à émettre,
  // la proposition à demander, la fermeture due, l'ouverture qui arrive, le
  // résultat à mettre en scène, puis la vue de la prochaine.
  void Advance(ro::ui::NpcRefineWindowState& state, const ro::ui::NpcRefineWindowAction& answer,
               const TradeContext& context);

  // La vue que la fenêtre dessine, nulle quand elle est fermée.
  [[nodiscard]] const ro::ui::NpcRefineView* view() const noexcept {
    return refine_.open() ? view_ : nullptr;
  }

  [[nodiscard]] TradeItemFocus hovered() const noexcept { return hovered_; }
  [[nodiscard]] std::optional<TradeItemFocus> TakeDescribed() noexcept;
  // Les sons que la mise en scène a déclenchés depuis la dernière fois.
  [[nodiscard]] std::vector<InterfaceSoundFile> TakeSounds();

 private:
  void Reset(std::uint32_t now_ms);
  void Follow(ro::ui::NpcRefineWindowState& state, const ro::ui::NpcRefineWindowAction& answer,
              const TradeContext& context);
  void FollowGestures(const ro::ui::NpcRefineWindowAction& answer, const TradeContext& context);
  void Choose(std::uint16_t client_slot, const TradeContext& context);
  void PickMaterial(int index, const TradeContext& context);
  void ToggleBlessing(const TradeContext& context);
  void Back(const TradeContext& context);
  void Send(std::uint32_t choice_seq, const TradeContext& context);
  void ReadServer(const TradeContext& context);
  void Play(const NpcRefineCues& cues, const TradeContext& context);
  void Watch(const TradeContext& context);
  void Flash(std::string text, std::uint32_t now_ms);
  void SayResult(const ro::sim::NpcRefineOutcome& outcome, const TradeContext& context);
  [[nodiscard]] bool Refineable(std::uint32_t item_id, const TradeContext& context) const;
  [[nodiscard]] ro::sim::NpcRefineCheck AgainCheck(const TradeContext& context) const;
  void Compose(const TradeContext& context);

  ro::sim::NpcRefine refine_;
  NpcRefineScene scene_;
  // Le minerai choisi, suivi par son objet d'une proposition à l'autre, et la
  // bénédiction cochée.
  std::uint32_t material_id_ = 0;
  bool blessing_on_ = false;
  // LA PIÈCE D'AVANT LA TENTATIVE : montrée pendant le travail, et après une casse.
  std::optional<ro::sim::InventoryItem> shown_piece_;
  // Le résultat que le travail met en scène, dit au chat à sa fin.
  std::optional<ro::sim::NpcRefineOutcome> staged_;
  // Les rangs déjà lus du modèle.
  std::uint32_t result_read_ = 0;
  std::uint32_t zeny_refused_read_ = 0;
  // L'AVIS : celui qui dure, puis celui qui passe, jusqu'à son terme.
  std::string lasting_notice_;
  bool lasting_warns_ = false;
  std::string flash_notice_;
  std::uint32_t flash_until_ms_ = 0;
  // L'avis d'un écran de résultat, recomposé à chaque image : la vue y pointe.
  std::string notice_store_;
  // LES DÉLAIS : depuis quand la proposition et la réponse sont attendues.
  std::optional<std::uint32_t> offer_awaited_since_ms_;
  std::optional<std::uint32_t> answer_awaited_since_ms_;
  std::optional<std::uint16_t> from_inventory_;
  std::vector<InterfaceSoundFile> sounds_;
  TradeItemFocus hovered_;
  std::optional<TradeItemFocus> described_;
  NpcRefineViewComposer composer_;
  const ro::ui::NpcRefineView* view_ = nullptr;
};

}  // namespace moonclient
