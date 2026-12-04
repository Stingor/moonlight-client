#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <imgui.h>

#include "ro/ui/skin_art.h"

namespace ro::ui {

// L'ARMURERIE : un conteneur d'équipement et de costumes, commun à tous les
// personnages de tous les comptes de jeu d'un même compte Moonlight, où les
// pièces se rangent en sets.
//
// Une PIÈCE est un exemplaire, avec tout ce qu'il porte. Elle est RANGÉE, SUR
// MOI (portée, ou dans l'Inventory du personnage connecté) ou AILLEURS (sortie
// par un autre personnage). Un SET est un nom et des places, chacune désignant
// une pièce ; une pièce peut servir plusieurs sets.
//
// ⚠ UNE PIÈCE SE DÉSIGNE PAR SON NUMÉRO LOCAL (`piece_no`), donné par le
// serveur et propre au compte Moonlight. La fenêtre n'en connaît pas d'autre :
// ni l'identifiant d'exemplaire du serveur, ni le compte, ni le personnage.
//
// ⚠ `ui` NE POSSÈDE AUCUN ÉTAT DE JEU. Elle reçoit la vue que `app` compose à
// chaque image — la liste reçue à l'ouverture, tenue à jour par les
// différences du serveur — et rend des intentions. Rien ne bouge à l'écran
// avant la réponse du serveur.

// ⚠ L'IDENTITÉ NE SE TRADUIT PAS : elle porte la place et la taille que le
// joueur a données à la fenêtre.
inline constexpr const char* kArmoryWindowId = "armory";

// LA CHARGE D'UNE PIÈCE RANGÉE QU'ON GLISSE HORS DE L'ARMURERIE.
//
// ⚠ UN NOM À ELLE, et non celui des objets du sac : une pièce rangée n'est pas
// une place d'Inventory. Seule une cible qui la demande nommément l'accepte —
// voir `AcceptArmoryPieceDrop`.
inline constexpr const char* kArmoryPieceDragPayload = "ro_armory_piece";
struct ArmoryPieceDrag {
  std::uint32_t piece_no = 0;
  std::uint32_t item_id = 0;
};

// OÙ SE TROUVE UNE PIÈCE.
enum class ArmoryPlace : std::uint8_t {
  kStored,
  // Portée par le personnage connecté, ou dans son Inventory.
  kOnMe,
  // Sortie par un autre personnage du compte Moonlight : `holder` le nomme.
  kElsewhere,
};

// LES QUATRE ÉTATS D'UNE PLACE DE SET, chacun avec sa pastille : les trois
// d'une pièce, et la place qu'aucune pièce ne tient. Le pied de la fenêtre les
// rappelle ; les cartes de set les emploient.
enum class ArmoryMark : std::uint8_t { kStored, kOnMe, kElsewhere, kFreeSlot };
inline constexpr std::size_t kArmoryMarkCount = 4;

[[nodiscard]] ArmoryMark ArmoryMarkOf(ArmoryPlace place) noexcept;
[[nodiscard]] ImU32 ArmoryMarkColor(ArmoryMark mark) noexcept;
// Le libellé de la légende : « Rangée », « Sur moi »…
[[nodiscard]] const char* ArmoryMarkLabel(ArmoryMark mark);

// LA FAMILLE D'EMPLACEMENT D'UNE PIÈCE, un filtre par famille.
//
// ⚠ `ui` NE LIT PAS LES BITS D'EMPLACEMENT DU SERVEUR : `app` range chaque
// pièce dans UNE famille. Un costume est un costume quel que soit l'étage qu'il
// coiffe ; une arme à deux mains est une arme.
enum class ArmoryFamily : std::uint8_t {
  kHead,
  kWeapon,
  kArmor,
  kShield,
  kGarment,
  kShoes,
  kAccessory,
  kCostume,
};
inline constexpr std::size_t kArmoryFamilyCount = 8;

// Le libellé du filtre, au pluriel : « Coiffes », « Armes »…
[[nodiscard]] const char* ArmoryFamilyLabel(ArmoryFamily family);

// UN SET, tel que les pièces le citent.
struct ArmorySetView {
  std::uint16_t set_no = 0;
  std::string_view name;
};

// UNE PIÈCE.
//
// ⚠ DES VUES, qui ne valent que pour l'image : les textes et les listes vivent
// chez `app`, qui les compose depuis l'état de `sim`.
struct ArmoryPieceView {
  // Le numéro local, seule désignation que la fenêtre rend.
  std::uint32_t piece_no = 0;
  // L'objet, pour l'icône, la description et l'aperçu.
  std::uint32_t item_id = 0;
  // Le NOM COMPOSÉ — raffinement, grade, emplacements —, prêt à montrer.
  std::string_view name;
  SkinImage icon;
  ArmoryFamily family = ArmoryFamily::kArmor;
  // LES CARDS SERTIES, par leur nom et dans l'ordre des emplacements.
  std::span<const std::string_view> cards;
  // Les emplacements de card encore libres.
  int free_card_slots = 0;
  // LES OPTIONS, déjà écrites : « MATK +3% ». La recherche les lit.
  std::span<const std::string_view> options;
  // Les sets qui la citent, par leur numéro ; vide : hors set.
  std::span<const std::uint16_t> set_nos;
  ArmoryPlace place = ArmoryPlace::kStored;
  // SUR MOI : portée en ce moment, et non seulement dans l'Inventory.
  bool worn = false;
  // AILLEURS : le personnage qui la tient.
  std::string_view holder;
  // Le personnage connecté peut-il la porter — job, niveau, sexe ?
  bool wearable_here = false;
  // UNE COMMANDE LA CONCERNANT EST PARTIE, sans réponse encore : son geste se
  // grise, pour qu'un second clic ne la redemande pas.
  bool pending = false;
};

// LE TON D'UN VERDICT DU SERVEUR.
enum class ArmoryTone : std::uint8_t { kDone, kRefusal };

// CE QUE LA FENÊTRE SAIT DE L'ARMURERIE, posé par l'appelant à chaque image.
struct ArmoryView {
  std::span<const ArmoryPieceView> pieces;
  std::span<const ArmorySetView> sets;
  // CHANGE À CHAQUE LISTE OU DIFFÉRENCE REÇUE : c'est ce qui refait le filtre et
  // le tri, et rien d'autre. Une pièce qui change d'état sans que la révision
  // bouge resterait à sa place d'avant.
  std::uint32_t revision = 0;
  // Les plafonds du serveur, pour le titre.
  int piece_capacity = 0;
  int set_capacity = 0;
  // LE PERSONNAGE CONNECTÉ, pour la case « Portables par ».
  std::string_view character_name;
  // L'ÉQUIPEMENT DE L'INVENTORY QUE LE PERSONNAGE NE PORTE PAS et que
  // l'armurerie accepterait : le compte du bouton « Ranger l'équipement non
  // porté ».
  int unworn_count = 0;
  // LA LISTE ARRIVE EN MORCEAUX : elle n'est pas encore entière.
  bool loading = false;
  // UN AUTRE COMPTE DE JEU DU MÊME COMPTE MOONLIGHT TIENT L'ARMURERIE : tous les
  // gestes se grisent.
  bool blocked = false;
  // Le dernier verdict, traduit, VIDE quand il n'y a plus rien à dire.
  std::string_view notice;
  ArmoryTone notice_tone = ArmoryTone::kDone;
};

// LES ONGLETS, dans l'ordre où ils se montrent. Ne s'y trouvent que ceux que la
// fenêtre sait dessiner : un onglet sans contenu ne se montre pas.
enum class ArmoryTab : std::uint8_t { kPieces };

// LE TRI DE L'ONGLET PIÈCES. Chacun départage par le nom.
enum class ArmorySort : std::uint8_t {
  kName,
  // Par famille d'emplacement, dans l'ordre des filtres.
  kFamily,
  // Rangées, puis sur moi, puis ailleurs (par personnage).
  kPlace,
};
inline constexpr std::size_t kArmorySortCount = 3;

// Ce que la fenêtre garde d'une image à l'autre.
struct ArmoryWindowState {
  bool open = false;
  // Dessinée à l'image précédente. C'EST CE QUI DIT QU'ELLE VIENT DE SE FERMER,
  // quelle que soit la main qui l'a fermée : le verrou est alors à rendre au
  // serveur. `app` le remet à faux quand la session se termine.
  bool shown = false;
  bool raise = false;
  ArmoryTab tab = ArmoryTab::kPieces;
  // LA RECHERCHE COMMUNE AUX ONGLETS.
  char search[64] = {};

  // ── L'onglet Pièces ────────────────────────────────────────────────────────
  // La famille filtrée ; vide : toutes.
  std::optional<ArmoryFamily> family;
  bool wearable_only = false;
  bool outside_sets_only = false;
  ArmorySort sort = ArmorySort::kName;

  // L'ORDRE DES LIGNES : des rangs dans `pieces`, filtrés et triés, refaits
  // quand l'un de ce qui les a produits change.
  std::vector<int> order;
  // Les comptes des filtres, sous la recherche et les deux cases.
  std::array<int, kArmoryFamilyCount> family_counts{};
  int filtered_total = 0;
  bool order_ready = false;
  std::uint32_t order_revision = 0;
  std::string order_search;
  std::optional<ArmoryFamily> order_family;
  bool order_wearable_only = false;
  bool order_outside_sets_only = false;
  ArmorySort order_sort = ArmorySort::kName;

  // LA PIÈCE QUI SE DESSINE MÊME HORS DE VUE — celle dont le menu est ouvert,
  // ou que la souris tient. Seules les lignes visibles se posent, et ImGui
  // ferme un menu ou lâche un glisser dont l'objet ne se pose plus.
  std::optional<std::uint32_t> held_piece;

  // Le titre, recomposé quand un compte ou la langue change.
  std::string title;
  int title_pieces = -1;
  int title_sets = -1;
  int title_piece_capacity = -1;
  int title_set_capacity = -1;
  std::size_t title_language = static_cast<std::size_t>(-1);
};

// CE QUE LA FENÊTRE DEMANDE AU SERVEUR.
enum class ArmoryVerb : std::uint8_t {
  kNothing,
  // La fenêtre se ferme : rendre le verrou.
  kClose,
  // `piece_no` : la pièce rangée passe dans l'Inventory.
  kWithdraw,
  // `piece_no` : la pièce sur moi revient à l'armurerie.
  kStore,
  // `bag_slot` : la place de l'Inventory dont l'objet entre dans l'armurerie.
  kDeposit,
  // Tout l'équipement de l'Inventory que le personnage ne porte pas.
  kStoreUnworn,
};

struct ArmoryWindowAction {
  ArmoryVerb verb = ArmoryVerb::kNothing;
  std::uint32_t piece_no = 0;
  std::uint16_t bag_slot = 0;
  // LA PIÈCE DÉPOSÉE EST PORTÉE : c'est `app` qui sait s'il faut l'ôter avant,
  // ou refuser en disant pourquoi.
  bool deposit_worn = false;
  // La pièce sous la souris, et son objet pour l'aperçu de description.
  std::optional<std::uint32_t> hovered_piece;
  std::uint32_t hovered_id = 0;
  // L'objet dont il veut la description, zéro si aucun.
  std::uint32_t describe_id = 0;
  // La puce de la barre de titre : le menu de la fenêtre.
  bool settings_asked = false;
};

// La taille d'ouverture, qui est aussi le plancher.
inline constexpr float kArmoryFirstWidthPixels = 560.0F;
inline constexpr float kArmoryFirstHeightPixels = 520.0F;
inline constexpr float kArmoryLeastWidthPixels = 440.0F;
inline constexpr float kArmoryLeastHeightPixels = 400.0F;

[[nodiscard]] ArmoryWindowAction DrawArmoryWindow(ArmoryWindowState& state, const ArmoryView& view,
                                                  const SkinArt& art);

// LA PIÈCE RÉPOND-ELLE À LA RECHERCHE ? Le nom, les cards serties, les options
// et les noms de ses sets, à la casse ASCII près. Une recherche vide ne cache
// rien.
[[nodiscard]] bool ArmoryPieceMatches(const ArmoryPieceView& piece,
                                      std::span<const ArmorySetView> sets, std::string_view needle);

// LA CIBLE D'UNE PIÈCE QU'ON TIRE HORS DE L'ARMURERIE, à poser par la fenêtre
// qui la reçoit, juste après l'élément qui sert de cible. Rend le numéro de la
// pièce lâchée, vide si rien n'a été lâché.
[[nodiscard]] std::optional<std::uint32_t> AcceptArmoryPieceDrop();

}  // namespace ro::ui
