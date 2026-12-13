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
  std::vector<std::string> enchants;
  std::vector<std::string> options;
  std::vector<std::uint16_t> set_nos;
  std::string holder;
  std::vector<std::string_view> card_views;
  std::vector<std::string_view> enchant_views;
  std::vector<std::string_view> option_views;
};

// Ce qu'un set d'essai possède ; la vue y pointe.
struct ArmorySampleSet {
  std::string name;
  std::string job;
  std::vector<ro::ui::ArmorySetPlaceView> places;
};

// Le nombre de sets d'une armurerie d'essai, sauf demande.
inline constexpr int kSampleSetCount = 12;

// UNE ARMURERIE ENTIÈRE. ⚠ NI COPIABLE NI DÉPLAÇABLE : la vue pointe dans ses
// propres textes.
//
// La pièce de rang `i` a le numéro `i + 1`, la famille `i % 8`, de zéro à
// trois cards, des places libres, deux enchants une fois sur quatre, une
// option une fois sur cinq. Une sur dix
// est sur moi (portée une sur vingt), une sur treize chez « Lyra ». Une arme
// sur deux tient les deux mains. Une sur deux est portable par le personnage
// connecté.
//
// Le set de rang `r` a le numéro `r + 1` et le rang de grille inverse : la
// grille les montre du dernier au premier. Un sur cinq est un set Costume de
// quatre places, les autres déclarent les dix places générales. Chaque place
// prend, dans sa famille, la pièce de rang `r` (plus un par place de même
// famille déjà prise) ; une pièce déjà prise dans ce set laisse la place libre,
// comme la coiffe du milieu d'un set sur trois. Un set sur quatre est fait pour
// un « Paladin » que le personnage connecté ne peut pas être. Les sets
// numérotés d'une pièce disent quels sets la citent.
class ArmorySample {
 public:
  explicit ArmorySample(int piece_count, int set_count = kSampleSetCount);
  ArmorySample(const ArmorySample&) = delete;
  ArmorySample& operator=(const ArmorySample&) = delete;
  ArmorySample(ArmorySample&&) = delete;
  ArmorySample& operator=(ArmorySample&&) = delete;
  ~ArmorySample() = default;

  // Retire la pièce de rang `rank`, comme une différence du serveur : les
  // places qui la citaient se libèrent, et la révision avance.
  void Remove(std::size_t rank);

  // Le personnage connecté enfile toutes les pièces du set, et la révision
  // avance.
  void Wear(std::uint16_t set_no);

  // La pièce de ce numéro, nulle si elle n'existe pas.
  [[nodiscard]] ro::ui::ArmoryPieceView* Piece(std::uint32_t piece_no);

  ro::ui::ArmoryView view;
  std::vector<ArmorySamplePiece> owned;
  std::vector<ro::ui::ArmoryPieceView> pieces;
  std::vector<ArmorySampleSet> owned_sets;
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
inline constexpr std::string_view kSampleJob = "Sniper";
inline constexpr std::string_view kSampleOtherJob = "Paladin";
// Les plafonds du serveur (D8), et l'équipement non porté de l'Inventory.
inline constexpr int kSamplePieceCapacity = 3000;
inline constexpr int kSampleSetCapacity = 60;
inline constexpr int kSampleUnwornCount = 4;

}  // namespace ro::test_support
