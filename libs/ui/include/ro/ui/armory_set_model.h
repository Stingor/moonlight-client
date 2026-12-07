#pragma once

// CE QU'UN SET DIT DE LUI-MÊME, sans rien dessiner : ses places, son bilan,
// le geste qu'il propose, son résumé. La fenêtre de l'armurerie s'en sert ;
// `app` peut s'en servir pour dire la même chose ailleurs.
//
// ⚠ UN SET CITE SES PIÈCES PAR NUMÉRO : ce qui suit les retrouve par l'index
// que tient l'état de la fenêtre, refait à chaque révision de la vue.

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ro/ui/armory_window.h"

namespace ro::ui {

// L'INDEX DES PIÈCES PAR NUMÉRO, refait si la révision a changé.
void RefreshArmoryPieceIndex(ArmoryWindowState& state, const ArmoryView& view);

// La pièce de ce numéro, nulle si elle n'est pas dans la vue. ⚠ L'index doit
// être à jour : `RefreshArmoryPieceIndex` d'abord.
[[nodiscard]] const ArmoryPieceView* FindArmoryPiece(const ArmoryWindowState& state,
                                                     const ArmoryView& view,
                                                     std::uint32_t piece_no) noexcept;

// ── LES SETS ────────────────────────────────────────────────────────────────

// La pièce d'une place du set, nulle pour une place libre ou une pièce que la
// vue ne connaît pas.
[[nodiscard]] const ArmoryPieceView* ArmoryPlacePiece(const ArmoryWindowState& state,
                                                      const ArmoryView& view,
                                                      const ArmorySetPlaceView& place) noexcept;

// La place déclarée de cet étage et de ce rang, nulle si le set ne la déclare
// pas.
// CE QUI SÉPARE DEUX PIÈCES POUR UN TRI : négatif, nul ou positif. `sort` dit
// la clé, `descending` en inverse le sens. Le nom départage toujours dans
// l'ordre montant, comparé tel quel, dans l'ordre des octets, puis le numéro.
// `sets` nomme les sets d'une pièce pour `ArmorySort::kSets`.
[[nodiscard]] int CompareArmoryPieces(const ArmoryPieceView& left, const ArmoryPieceView& right,
                                      ArmorySort sort, bool descending,
                                      std::span<const ArmorySetView> sets);

[[nodiscard]] const ArmorySetPlaceView* FindArmorySetPlace(const ArmorySetView& set,
                                                           ArmoryLayer layer,
                                                           std::uint8_t place) noexcept;

// LA PLACE DU BOUCLIER EST-ELLE TENUE PAR UNE ARME À DEUX MAINS ? Vrai quand
// l'arme générale du set en est une et qu'aucune pièce ne tient le bouclier.
[[nodiscard]] bool ArmoryShieldHeld(const ArmoryWindowState& state, const ArmoryView& view,
                                    const ArmorySetView& set) noexcept;

// L'état d'une place : celui de sa pièce, ou place libre.
[[nodiscard]] ArmoryMark ArmoryPlaceMark(const ArmoryPieceView* piece) noexcept;

// L'ÉTAGE A-T-IL CETTE PLACE ? Le Général a ses dix ; le Costume n'a que les
// trois coiffes et la cape, comme l'équipement de costume du personnage.
[[nodiscard]] bool ArmoryLayerHasPlace(ArmoryLayer layer, std::uint8_t place) noexcept;

// LES ÉTAGES QU'UN SET OFFRE : un set Costume n'a que le sien, un set Général
// a les deux.
[[nodiscard]] bool ArmorySetOffersLayer(ArmoryLayer kind, ArmoryLayer layer) noexcept;

// LA PIÈCE PEUT-ELLE TENIR CETTE PLACE ? Sa famille contre la place : un
// costume va à l'une des places de l'étage Costume, et l'étage Général prend
// chaque famille à sa place. La place du bouclier prend aussi une arme d'une
// main, que tient la main gauche d'un métier à deux armes. Le serveur juge le
// reste — une coiffe basse posée en haut, une arme à gauche pour un métier
// qui n'en tient qu'une.
[[nodiscard]] bool ArmoryPieceFits(const ArmoryPieceView& piece, ArmoryLayer layer,
                                   std::uint8_t place) noexcept;

// Le nom d'une place : « Coiffe haute », « Arme »…
[[nodiscard]] const char* ArmoryPlaceLabel(std::uint8_t place);

// ── CHOISIR LA PIÈCE D'UNE PLACE ────────────────────────────────────────────

// CE QUI EMPÊCHE UNE PIÈCE QUI VA À LA PLACE D'Y ÊTRE POSÉE. Le glisser et le
// sélecteur d'une place lisent la même règle : aucun geste ne part qui
// reviendrait refusé, ou ferait un set qu'on ne peut pas porter entier.
enum class ArmoryPlaceBar : std::uint8_t {
  kNone,
  // Elle tient déjà cette place : le serveur n'aurait rien à faire.
  kAlreadyHere,
  // Une commande sur elle attend sa réponse.
  kPending,
  // La place du bouclier, quand l'arme à deux mains du set la tient.
  kTwoHandsHeld,
  // Une arme à deux mains, quand le set tient déjà la main gauche.
  kLeftHandTaken,

  // ── Un objet du sac, que le dépôt refuserait ───────────────────────────────
  kRental,
  kEquipSwitch,
  kNotStorable,
  // Il n'a pas de ligne, et l'étagère où il entrerait est pleine : celle
  // des pièces, ou celle des costumes.
  kArmoryFull,
  kCostumesFull,
};

// CE QUI EMPÊCHE UN OBJET DU SAC (`bag_item`) D'ENTRER DANS L'ARMURERIE, comme
// le dépôt le jugerait : location, jeu de rechange, storage interdit, étagère
// pleine. `kNone` pour une pièce.
[[nodiscard]] ArmoryPlaceBar ArmoryBagItemBar(const ArmoryPieceView& piece) noexcept;

// Vaut pour une pièce comme pour un objet du sac (`bag_item`), qui se juge
// d'abord comme le dépôt le jugerait.
//
// ⚠ L'index doit être à jour : `RefreshArmoryPieceIndex` d'abord.
[[nodiscard]] ArmoryPlaceBar ArmoryPlaceBarOf(const ArmoryWindowState& state,
                                              const ArmoryView& view, const ArmorySetView& set,
                                              const ArmoryPieceView& piece, ArmoryLayer layer,
                                              std::uint8_t place) noexcept;

// CE QU'UN OBJET TIRÉ DE L'INVENTORY DÉSIGNE, par sa place : la pièce sur moi
// qu'il est, sinon l'objet du sac ; nul pour une place nulle, ou qui n'est ni
// l'une ni l'autre.
[[nodiscard]] const ArmoryPieceView* ArmoryPieceAtBagSlot(const ArmoryView& view,
                                                          std::uint16_t bag_slot) noexcept;

// Ce que l'infobulle dit d'un empêchement ; vide pour `kNone`.
[[nodiscard]] const char* ArmoryPlaceBarReason(ArmoryPlaceBar bar);

// UNE PIÈCE QUE LE SÉLECTEUR D'UNE PLACE PROPOSE.
struct ArmoryPlaceChoice {
  // Son rang dans `ArmoryView::pieces`, ou dans `ArmoryView::bag_items` pour
  // un objet du sac.
  int rank = 0;
  ArmoryPlaceBar bar = ArmoryPlaceBar::kNone;
  // L'AUTRE PLACE DE CE SET QU'ELLE TIENT : une pièce ne tient qu'une place
  // par set, et la posée ici quittera celle-là.
  std::optional<std::uint8_t> leaves_place;
};

struct ArmoryPlaceChoices {
  // Les rangées d'abord, puis sur moi, puis ailleurs ; dans chaque groupe,
  // l'ordre de l'onglet Pièces.
  std::vector<ArmoryPlaceChoice> choices;
  // LES OBJETS DU SAC QUI N'Y SONT PAS ENCORE, à part, dans l'ordre de
  // l'onglet Pièces.
  std::vector<ArmoryPlaceChoice> bag_choices;
  // CE QUI VA À LA PLACE, pièces et objets du sac, recherche ignorée : zéro,
  // et le sélecteur dit que rien n'y va plutôt qu'une recherche sans réponse.
  int fitting = 0;
};

// LES PIÈCES DE L'ARMURERIE, PUIS LES OBJETS DU SAC, QUI VONT À CETTE PLACE DU
// SET (`ArmoryPieceFits`), sous la recherche du sélecteur, la même que celle
// de la fenêtre. Les empêchés restent, grisés, avec leur raison. ⚠ L'index
// doit être à jour.
[[nodiscard]] ArmoryPlaceChoices ArmoryPlaceChoicesOf(const ArmoryWindowState& state,
                                                      const ArmoryView& view,
                                                      const ArmorySetView& set, ArmoryLayer layer,
                                                      std::uint8_t place, std::string_view needle);

// LE SET A-T-IL UNE PLACE LIBRE, à l'un des étages qu'il offre ? La place du
// bouclier que tient l'arme à deux mains ne l'est pas.
[[nodiscard]] bool ArmorySetHasFreePlace(const ArmoryWindowState& state, const ArmoryView& view,
                                         const ArmorySetView& set) noexcept;

// LE BILAN D'UN SET : ce que ses places déclarées tiennent, par état. La place
// du bouclier tenue par une arme à deux mains n'y compte pas.
struct ArmorySetTally {
  int stored = 0;
  // Sur moi, dont portées.
  int on_me = 0;
  int worn = 0;
  // SUR MOI POUR LE SERVEUR, mais l'Inventory ne l'a plus : ni portée, ni à
  // ranger, ni à porter.
  int lost = 0;
  int elsewhere = 0;
  int free_places = 0;
  // PRÊTES À PORTER : rangées ou sur moi, et portables ici, ou déjà portées.
  // C'est ce que « Prendre et porter » mettra sur le personnage, si le serveur
  // ne refuse rien ; le reste est ailleurs, perdu, ou `unwearable`.
  int ready = 0;
  // Rangées ou sur moi, mais que ce personnage ne peut pas porter.
  int unwearable = 0;
  // Les pièces de chaque étage, pour les onglets de la fiche.
  std::array<int, kArmoryLayerCount> layer_pieces{};
  // Les personnages qui tiennent ses pièces sorties, dans l'ordre où elles
  // paraissent, et combien chacun en tient.
  std::vector<std::pair<std::string_view, int>> holders;

  [[nodiscard]] int Pieces() const noexcept { return stored + on_me + lost + elsewhere; }
  // PORTÉ EN CE MOMENT : chaque pièce du set est sur le personnage.
  [[nodiscard]] bool WornWhole() const noexcept { return Pieces() > 0 && worn == Pieces(); }
  // TOUT EST PRÊT : le set se portera entier.
  [[nodiscard]] bool AllReady() const noexcept { return ready == Pieces(); }
};

[[nodiscard]] ArmorySetTally TallyArmorySet(const ArmoryWindowState& state, const ArmoryView& view,
                                            const ArmorySetView& set);

// LE GESTE QU'UN SET PROPOSE À CET INSTANT : ranger un set porté, prendre un
// set que le personnage ne peut pas porter, sinon le prendre et le porter.
enum class ArmorySetGesture : std::uint8_t { kWear, kTake, kStore };

[[nodiscard]] ArmorySetGesture ArmorySetGestureOf(const ArmorySetView& set,
                                                  const ArmorySetTally& tally) noexcept;

// Le geste a-t-il de quoi agir ? Prendre veut une pièce rangée, porter une
// pièce rangée ou sur moi, ranger une pièce sur moi.
[[nodiscard]] bool ArmorySetGestureUseful(ArmorySetGesture gesture,
                                          const ArmorySetTally& tally) noexcept;

// Le libellé d'un geste : « Prendre et porter »…
[[nodiscard]] const char* ArmorySetGestureLabel(ArmorySetGesture gesture);

// Remplit l'intention d'un geste de set.
void PerformArmorySetGesture(ArmorySetGesture gesture, const ArmorySetView& set,
                             const ArmoryWindowState& state, ArmoryWindowAction& action);

// LE RÉSUMÉ D'UNE CARTE : « Tout est rangé », « 1 sur moi · 1 sur Lyra »,
// « Porté en ce moment », « Paladin · pas pour Aldric », « Costume · 1 place
// libre ».
[[nodiscard]] std::string ArmorySetSummary(const ArmorySetView& set, const ArmorySetTally& tally,
                                           const ArmoryView& view);

// LES COMPTES DE LA FICHE : « 7 rangées · 1 sur moi · 1 sur Lyra ».
[[nodiscard]] std::string ArmorySetCounts(const ArmorySetTally& tally);

// LES PIÈCES PORTÉES À L'EMPLACEMENT DE `piece`, pour l'y comparer : de la
// même famille, et pour une coiffe ou un costume, sur une place commune. Deux
// au plus — les deux accessoires —, prises parmi les pièces puis les objets
// du sac. Rien quand `piece` est elle-même portée.
[[nodiscard]] std::array<const ArmoryPieceView*, 2> ArmoryWornAlongside(
    const ArmoryView& view, const ArmoryPieceView& piece);

// ── CE QUI MANQUE À UN SET AVANT DE LE PORTER ─────────────────────────────
//
// 🔴 UNE ANNONCE, PAS UN VERDICT : elle se tire de ce que la fenêtre sait déjà,
// et le serveur juge au moment du geste.

// « 5 sur 8 prêtes · 2 sur Stingor · 1 plus dans l'Inventory · 1 pas
// portable · 1 place libre ». Le résumé d'une carte la reprend quand tout
// n'est pas prêt, et la fiche la montre.
[[nodiscard]] std::string ArmorySetReadiness(const ArmorySetTally& tally);

// LE LIBELLÉ DE « PRENDRE ET PORTER » : `whole` quand tout est prêt, sinon ce
// qu'il fera — « Porter 5 sur 8 ».
[[nodiscard]] std::string ArmorySetWearLabel(const ArmorySetTally& tally, const char* whole);

// L'INFOBULLE DE CE BOUTON : ce qui restera, une cause par ligne. Vide quand
// tout est prêt.
[[nodiscard]] std::string ArmorySetReadinessDetail(const ArmorySetTally& tally);

// LA PALETTE DES MARQUES DE SET, au rang que le serveur garde sans le lire :
// dix teintes nommées, et le rang zéro qui n'en est aucune. Un rang inconnu,
// qu'un autre client aurait posé, se montre comme aucun.
enum class ArmorySetHue : std::uint8_t {
  kNone,
  kRed,
  kOrange,
  kYellow,
  kGreen,
  kTeal,
  kBlue,
  kPurple,
  kPink,
  kBrown,
  kGray,
};
inline constexpr std::uint8_t kArmorySetHueCount = 11;

// Le nom de la teinte, traduit ; « Aucune » pour zéro ou un rang inconnu.
[[nodiscard]] const char* ArmorySetHueLabel(std::uint8_t color);
// Sa couleur ; rien pour aucune.
[[nodiscard]] std::optional<ImU32> ArmorySetHueColor(std::uint8_t color) noexcept;

// LE SET RÉPOND-IL À LA RECHERCHE ? Son nom, ou l'une de ses pièces.
[[nodiscard]] bool ArmorySetMatches(const ArmoryWindowState& state, const ArmoryView& view,
                                    const ArmorySetView& set, std::string_view needle);

}  // namespace ro::ui
