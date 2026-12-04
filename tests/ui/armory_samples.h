#pragma once

// DES ARMURERIES D'ESSAI, fabriquées sans serveur : la vue que `app` posera,
// avec des textes qui vivent aussi longtemps qu'elle.

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "ro/ui/armory_window.h"

namespace ro::test_support {

// Ce qu'une pièce d'essai possède ; la vue y pointe.
struct ArmorySamplePiece {
  std::string name;
  std::vector<std::string> cards;
  std::vector<std::string> options;
  std::vector<std::uint16_t> set_nos;
  std::string holder;
  std::vector<std::string_view> card_views;
  std::vector<std::string_view> option_views;
};

// UNE ARMURERIE ENTIÈRE. ⚠ NI COPIABLE NI DÉPLAÇABLE : la vue pointe dans ses
// propres textes.
//
// La pièce de rang `i` a le numéro `i + 1`, la famille `i % 8`, de zéro à
// trois cards, des places libres, une option une fois sur cinq. Une sur dix
// est sur moi (portée une sur vingt), une sur treize chez « Lyra », une sur
// sept dans le premier set, une sur onze dans le second. Une sur deux est
// portable par le personnage connecté.
class ArmorySample {
 public:
  explicit ArmorySample(int piece_count);
  ArmorySample(const ArmorySample&) = delete;
  ArmorySample& operator=(const ArmorySample&) = delete;
  ArmorySample(ArmorySample&&) = delete;
  ArmorySample& operator=(ArmorySample&&) = delete;
  ~ArmorySample() = default;

  // Retire la pièce de rang `rank`, comme une différence du serveur, et fait
  // avancer la révision.
  void Remove(std::size_t rank);

  ro::ui::ArmoryView view;
  std::vector<ArmorySamplePiece> owned;
  std::vector<ro::ui::ArmoryPieceView> pieces;
  std::vector<std::string> set_names;
  std::vector<ro::ui::ArmorySetView> sets;

 private:
  void Rebind();
};

// Les noms que la fabrique emploie, pour que les essais les cherchent.
inline constexpr std::string_view kSampleHolder = "Lyra";
inline constexpr std::string_view kSampleCharacter = "Aldric";
inline constexpr std::string_view kSampleRareCard = "Thara Frog Card";
inline constexpr std::string_view kSampleRareOption = "Fire resistance +7%";
inline constexpr std::string_view kSampleFirstSet = "Set MVP";
// Les plafonds du serveur (D8), et l'équipement non porté de l'Inventory.
inline constexpr int kSamplePieceCapacity = 3000;
inline constexpr int kSampleSetCapacity = 60;
inline constexpr int kSampleUnwornCount = 4;

}  // namespace ro::test_support
