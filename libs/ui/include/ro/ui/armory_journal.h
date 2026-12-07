#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace ro::ui {

// LE JOURNAL DE L'ARMURERIE, tel que la fenêtre le montre : chaque ligne déjà
// en mots, composée par `app`.

struct ArmoryLogLineView {
  // Son rang au journal : il l'identifie d'une image à l'autre.
  std::uint64_t cursor = 0;
  // L'action et la cause du serveur : elles rattachent une ligne à son
  // en-tête.
  std::uint8_t action = 0;
  std::uint8_t cause = 0;
  // L'heure locale.
  std::string when;
  // Le geste, en mots.
  std::string words;
  // La pièce, nommée comme dans les listes ; vide sans pièce.
  std::string item;
  // Le set ; vide sans set.
  std::string set;
  // Le personnage, ou le staff.
  std::string who;
};

struct ArmoryJournalView {
  // Les plus récentes d'abord.
  std::vector<ArmoryLogLineView> lines;
  // Une page est demandée, sans réponse encore.
  bool asking = false;
  // Une page au moins a été lue.
  bool read = false;
  // Il reste des lignes plus anciennes.
  bool more = false;
};

// UN GESTE DU JOURNAL : une ligne seule, ou un en-tête et les lignes qu'il a
// portées. L'en-tête est plus ancien qu'elles : il les suit dans la liste.
struct ArmoryLogGroup {
  // La ligne qui se montre : l'en-tête, ou la ligne seule.
  std::size_t head = 0;
  // Ses lignes, `[first, first + count)` ; aucune pour une ligne seule.
  std::size_t first = 0;
  std::size_t count = 0;
};

// LES GESTES DU JOURNAL, dans son ordre. Une suite de lignes de même cause se
// replie sous la ligne qui la suit si celle-ci est son en-tête — l'action
// qu'elles nomment, sans cause elle-même. Sans en-tête — il viendra avec la
// page suivante —, chacune se montre seule.
[[nodiscard]] std::vector<ArmoryLogGroup> ArmoryLogGroupsOf(
    std::span<const ArmoryLogLineView> lines);

}  // namespace ro::ui
