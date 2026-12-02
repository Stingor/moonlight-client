#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "ro/ui/motd_window.h"
#include "ro/ui/skin_art.h"

#include "motd/motd_memory.h"
#include "motd/motd_table.h"

namespace moonclient {

// ── L'ÉTAGE DE L'ENCART D'ACCUEIL ───────────────────────────────────────────
//
// Ce que l'encart montre, et ce que le joueur en a vu.
//
// 🔴 À L'ENTRÉE EN JEU, IL NE PARAÎT QUE S'IL A QUELQUE CHOSE DE NEUF : l'accueil
// s'il n'est pas masqué, ou une nouveauté pas encore vue et pas expirée — les
// plus récentes d'abord, `kMotdFreshNewsShown` au plus. Il s'efface alors en
// fondu. Fermé, de quelque façon que ce soit, ce qu'il montrait est vu.
//
// `/motd` le rouvre en entier — l'accueil, même masqué, et toutes les
// nouveautés, expirées comprises — et il reste jusqu'à ce qu'on le ferme.

// Combien de nouveautés l'encart montre de lui-même, puis à la demande.
inline constexpr std::size_t kMotdFreshNewsShown = 3;
inline constexpr std::size_t kMotdNewsListed = 10;

// LES PIÈCES DE L'ÉTAGE dans les fenêtres de l'interface.
struct MotdWindows {
  ro::ui::MotdWindowState window;
  // Composée à chaque avancée ; ses textes vivent dans l'étage.
  ro::ui::MotdView view;
  // Ce que l'encart a demandé, lu à l'avancée suivante.
  ro::ui::MotdWindowAction answer;
  // `/motd`, lu à l'avancée suivante.
  bool open_asked = false;
  // L'heure de l'image, que l'encart lit pour son fondu.
  std::uint32_t now_ms = 0;
};

// D'où viennent les icônes des nouveautés.
struct MotdLooks {
  std::function<ro::ui::SkinImage(std::uint32_t)> icon_of;
};

class MotdStage {
 public:
  // La table de l'installation, et où la mémoire du joueur se retient. Celle-ci
  // est relue ici.
  void See(std::filesystem::path client_root, MotdTable table);

  // UNE NOUVELLE PARTIE : l'encart s'ouvre de lui-même s'il a du neuf à dire.
  // `today` est le jour courant, « AAAA-MM-JJ ».
  void StartSession(MotdWindows& windows, std::string_view today);

  // À CHAQUE IMAGE : la demande de `/motd`, les réponses de l'encart, sa
  // fermeture, puis la vue et l'heure.
  void Advance(MotdWindows& windows, const MotdLooks& looks, std::uint32_t now_ms);

  // La ligne qu'un bouton de nouveauté a demandé de taper ; consommée.
  [[nodiscard]] std::optional<std::string> TakeCommand();
  // L'adresse qu'un bouton de nouveauté a demandé d'ouvrir ; consommée.
  [[nodiscard]] std::optional<std::string> TakeAddress();

  [[nodiscard]] const MotdMemory& memory() const noexcept { return memory_; }

 private:
  void Open(MotdWindows& windows, bool fades, bool welcome_shown, std::vector<std::size_t> shown);
  void FollowAnswer(MotdWindows& windows);
  void MarkShownSeen();
  void Save();
  void Compose(MotdWindows& windows, const MotdLooks& looks);

  std::filesystem::path client_root_;
  MotdTable table_;
  MotdMemory memory_;
  std::string welcome_wording_;
  // CE QUE L'ENCART OUVERT MONTRE : l'accueil ou non, et les rangs des
  // nouveautés dans la table, dans l'ordre de l'encart.
  bool welcome_shown_ = false;
  std::vector<std::size_t> shown_;
  // Celles qui étaient neuves à l'ouverture : elles gardent leur marque tant
  // que l'encart reste ouvert.
  std::vector<bool> fresh_;
  bool was_open_ = false;
  std::optional<std::string> command_;
  std::optional<std::string> address_;
  // LA COMPOSITION : ce que la vue pointe.
  std::vector<ro::ui::MotdLineView> welcome_view_;
  std::vector<ro::ui::MotdNewsView> news_view_;
};

}  // namespace moonclient
