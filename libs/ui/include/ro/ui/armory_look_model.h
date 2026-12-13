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

#include "ro/ui/doll_overlay.h"
#include "ro/ui/skin_art.h"

namespace ro::ui {

// LA COLLECTION DE LOOKS : le quatrième onglet de l'armurerie, un catalogue des
// costumes à la façon de l'album de cards.
//
// UN LOOK EST UNE APPARENCE, PAS UN OBJET : deux costumes qui portent le même
// sprite font un seul look, que ranger l'un ou l'autre ouvre. Un costume sans
// sprite — une aura, un costume invisible — est un look à lui seul. Un look
// ACQUIS l'est au compte Moonlight, et le reste. Le serveur dit lesquels ;
// avec la garde-robe, un costume rangé débloque le sien, et la pièce se lie au
// compte.
//
// LA GARDE-ROBE, quand le serveur la sert : un look acquis se porte sans
// l'item, à une place de coiffe ou à la cape, et se retire. Le menu d'une
// vignette en porte les gestes ; une bande au-dessus de la grille montre ce que
// tient chaque place — un look, ou la vue que le styliste y a posée.
//
// SA VIGNETTE est le personnage connecté coiffé du look ; celle d'un look sans
// sprite est l'icône de son objet. En couleur s'il est acquis, en silhouette
// s'il manque. Des PALIERS suivent la collection, comme ceux de l'album.
//
// ⚠ `ui` NE POSSÈDE AUCUN ÉTAT DE JEU : `app` compose la vue à chaque image, et
// l'onglet n'émet que des intentions — consulter, porter, retirer, débloquer.
// Rien n'y change avant la réponse du serveur.

// L'EMPLACEMENT D'UN LOOK, un filtre chacun : une coiffe de costume tient les
// trois étages à la fois, il n'y a donc que coiffe ou cape.
enum class ArmoryLookSlot : std::uint8_t { kHead, kGarment };
inline constexpr std::size_t kArmoryLookSlotCount = 2;

// Le libellé d'un look de cet emplacement : « Coiffe », « Cape ».
[[nodiscard]] const char* ArmoryLookSlotLabel(ArmoryLookSlot slot);
// Le libellé du filtre, au pluriel : « Coiffes », « Capes ».
[[nodiscard]] const char* ArmoryLookSlotFilterLabel(ArmoryLookSlot slot);

// UN LOOK DU CATALOGUE.
// OÙ EST LA PIÈCE DE L'ARMURERIE QUI PORTE UN LOOK, avec les mots de la
// légende : rangée, sur moi, sur un autre perso.
enum class ArmoryLookPieceWhere : std::uint8_t { kNone, kStored, kOnMe, kElsewhere };

// LES PLACES DE LA GARDE-ROBE, dans l'ordre où l'onglet les montre.
enum class ArmoryWardrobePlace : std::uint8_t { kTop, kMid, kLow, kGarment };
inline constexpr std::size_t kArmoryWardrobePlaceCount = 4;
inline constexpr std::array<ArmoryWardrobePlace, kArmoryWardrobePlaceCount> kArmoryWardrobePlaces =
    {ArmoryWardrobePlace::kTop, ArmoryWardrobePlace::kMid, ArmoryWardrobePlace::kLow,
     ArmoryWardrobePlace::kGarment};
// « Haut de tête », « Milieu de tête », « Bas de tête », « Cape ».
[[nodiscard]] const char* ArmoryWardrobePlaceLabel(ArmoryWardrobePlace place);

// POURQUOI UN LOOK ACQUIS NE SE PORTE PAS : il n'a pas de sprite, ou le job du
// personnage connecté n'en permet aucun costume.
enum class ArmoryLookWearBar : std::uint8_t { kNone, kNoSprite, kJob };

// CE QUE TIENT UNE PLACE DE LA GARDE-ROBE. ⚠ UN LOOK OU LA VUE DU STYLISTE,
// jamais les deux.
struct ArmoryWornView {
  // Le représentant du look porté ; zéro : aucun.
  std::uint32_t look_item_id = 0;
  std::string_view look_name;
  // La vue que le styliste y pose, par son nom ; vide : aucune.
  std::string_view transmog_name;
  // Le look est retenu, mais le job du personnage ne le permet plus : il ne
  // se montre pas.
  bool hidden_job = false;
};

struct ArmoryLookView {
  // L'OBJET QUI LE REPRÉSENTE, pour son nom, sa description et son icône. Il
  // désigne le look dans les intentions et dans le relevé des vignettes.
  std::uint32_t item_id = 0;
  // Son nom, prêt à montrer.
  std::string_view name;
  ArmoryLookSlot slot = ArmoryLookSlot::kHead;
  bool acquired = false;
  // LE LOOK A-T-IL UN SPRITE ? Sans sprite, le pantin ne montrerait rien :
  // l'icône le remplace.
  bool has_sprite = true;
  // LE PANTIN, TOUJOURS EN COULEUR, à la boîte `kArmoryMannequin*Pixels` :
  // c'est l'onglet qui l'assombrit en silhouette quand le look manque. Vide :
  // une forme d'attente le remplace.
  SkinImage vignette;
  // L'ICÔNE DE L'OBJET, montrée à la place du pantin d'un look sans sprite,
  // assombrie de même quand il manque.
  SkinImage icon;
  // LE LOOK PORTE-T-IL UN EFFET DE CHAPEAU ? Son pantin le montre alors, même
  // sans sprite : le corps seul, que l'effet habille, à la place de l'icône.
  bool has_effect = false;
  // L'EFFET, que `app` peint autour du pantin à cette image, derrière et
  // devant lui, teint de la silhouette quand le look manque. Vide tant qu'il
  // n'a pas de peintre : le pantin se montre seul. Voir `DollOverlay`.
  DollOverlay effect;
  // LA PIÈCE DE L'ARMURERIE QUI PORTE CE LOOK, composée par `app` : la mieux
  // placée — rangée, puis sur moi, puis sur un autre perso. Son nom est ce que
  // « Voir la pièce » cherche dans l'onglet Pièces ; `piece_holder` nomme le
  // personnage qui la porte ailleurs.
  ArmoryLookPieceWhere piece_where = ArmoryLookPieceWhere::kNone;
  std::string_view piece_name;
  std::string_view piece_holder;

  // ── LA GARDE-ROBE, composée par `app` quand le serveur la sert ────────────
  // Les places où il se porte, au rang de `ArmoryWardrobePlace`, et celles où
  // il est porté.
  std::array<bool, kArmoryWardrobePlaceCount> fits{};
  std::array<bool, kArmoryWardrobePlaceCount> worn_at{};
  ArmoryLookWearBar wear_bar = ArmoryLookWearBar::kNone;
  // PAS ENCORE ACQUIS : un de ses costumes rangé, non lié, qui le
  // débloquerait ; zéro : aucun.
  std::uint32_t unlock_piece_no = 0;
  std::string_view unlock_piece_name;
};

// UN PALIER DE LA COLLECTION : atteint quand le compte a acquis au moins
// `threshold` looks. Les seuils viennent du serveur, jamais d'ici.
struct ArmoryLookTierView {
  int threshold = 0;
  // Son nom, prêt à montrer.
  std::string_view name;
  // Ce qu'il rapporte, déjà écrit ; vide : rien à dire.
  std::string_view reward;
};

// LE SEUIL D'UN PALIER, première colonne de l'infobulle : « 25 costumes », au
// singulier pour un seul costume.
[[nodiscard]] std::string ArmoryLookTierCountLabel(const ArmoryLookTierView& tier);

// LES TROIS COLONNES DE L'INFOBULLE DES PALIERS, en pixels d'écran : le seuil,
// le nom du succès, ce qu'il rapporte.
struct ArmoryTierColumns {
  float count = 0.0F;
  float name = 0.0F;
  float reward = 0.0F;
};

// LES COLONNES DANS `widest`, l'écart `gap` entre deux d'entre elles. Le seuil
// garde sa largeur. Si le nom et la récompense tiennent dans le reste, ils
// gardent la leur ; sinon ils se le partagent, chacun en gardant au moins
// `kArmoryTierColumnShare` s'il en a besoin, et passent à la ligne dans leur
// colonne. La somme des colonnes et des écarts ne dépasse jamais `widest`.
inline constexpr float kArmoryTierColumnShare = 0.5F;
[[nodiscard]] ArmoryTierColumns ArmoryTierColumnsWithin(const ArmoryTierColumns& natural, float gap,
                                                        float widest);
// LE PROCHAIN PALIER, et ce qui manque encore pour l'atteindre.
[[nodiscard]] std::string ArmoryLookNextTierLabel(const ArmoryLookTierView& next, int acquired);
// LE RANG D'UN LOOK RÉVÉLÉ dans la collection : « Collection 37 / 2820 ».
[[nodiscard]] std::string ArmoryLookRankLabel(int rank, int total);
// LES LOOKS QUE LE PANNEAU DE RÉVÉLATION NE MONTRE PAS : « +3 costumes ».
[[nodiscard]] std::string ArmoryLookMoreLabel(int more);

// CE QUE L'ONGLET SAIT DE LA COLLECTION, posé par l'appelant à chaque image.
struct ArmoryLooksView {
  std::span<const ArmoryLookView> looks;
  // Dans n'importe quel ordre : l'onglet les range par seuil.
  std::span<const ArmoryLookTierView> tiers;
  // CHANGE QUAND LE CATALOGUE OU UN LOOK CHANGE : c'est ce qui refait l'ordre
  // et les comptes, et rien d'autre. Une vignette qui arrive ne la fait pas
  // bouger.
  std::uint32_t revision = 0;
  // Le catalogue arrive encore, l'armurerie tenue.
  bool loading = false;
  // LA SESSION NE TIENT PAS L'ARMURERIE : rien ne se demande, et la fenêtre
  // dit pourquoi au-dessus des onglets.
  bool unheld = false;
  // LE CATALOGUE N'EST PAS VENU, et plus rien ne le redemandera avant une
  // nouvelle prise de l'armurerie.
  bool failed = false;

  // LE SERVEUR SERT LA GARDE-ROBE. Sans elle, rien de ce qui suit ne vaut.
  bool wardrobe = false;
  // L'état porté est arrivé ; et ce que tient chaque place, au rang de
  // `ArmoryWardrobePlace`.
  bool worn_known = false;
  std::array<ArmoryWornView, kArmoryWardrobePlaceCount> worn{};
  // Un geste de la garde-robe attend son verdict : les autres se ferment.
  bool wardrobe_pending = false;
  // LE DÉBLOCAGE GROUPÉ EN COURS : les costumes qui attendent encore leur tour.
  std::size_t unlocks_waiting = 0;
};

// LE DÉBLOCAGE DEMANDÉ, qu'une boîte fait confirmer : la pièce qu'il lie, et
// les noms qu'il montre.
struct ArmoryUnlockAsk {
  std::uint32_t piece_no = 0;
  std::string piece_name;
  std::string look_name;
};

// LE FILTRE D'ACQUISITION.
enum class ArmoryLookOwnership : std::uint8_t { kAll, kAcquired, kMissing };
inline constexpr std::size_t kArmoryLookOwnershipCount = 3;

// LE TRI. Chacun départage par le nom, puis par l'objet.
enum class ArmoryLookSort : std::uint8_t {
  kName,
  // Les coiffes, puis les capes.
  kSlot,
  // Les acquis, puis les manquants.
  kAcquiredFirst,
};
inline constexpr std::size_t kArmoryLookSortCount = 3;

// LE TEINT D'UNE SILHOUETTE, multiplié à l'image en couleur : la forme reste,
// assombrie, sans couleur.
inline constexpr ImU32 kArmoryLookSilhouetteTint = IM_COL32(0, 0, 0, 150);

// LE TEINT D'UNE VIGNETTE QUI SE RÉVÈLE : `colour` va de 0 — la silhouette — à
// 1 — la couleur pleine ; chaque composante glisse de l'une à l'autre.
[[nodiscard]] ImU32 ArmoryLookFadeTint(float colour) noexcept;

// LE PANTIN D'UN LOOK À EFFET DE CHAPEAU, plus petit et plus haut dans sa
// boîte : réduit de `kArmoryLookEffectDollScale`, ses pieds levés de
// `kArmoryLookEffectDollLift` boîte. L'effet se peint autour de lui jusqu'au bord
// de la boîte, et s'y coupe.
//
// 🔴 C'EST CE QUI FAIT TENIR L'EFFET DANS SA VIGNETTE. Mesuré au banc
// (`roc-cli armory looks-banc --etendue`), à un pour cent près de ce qui
// s'allume, les effets montrables s'étendent jusqu'à 0,60 boîte de part et
// d'autre des pieds, 1,02 au-dessus et 0,30 au-dessous : à 0,75, levé de
// 0,225, tout tient.
inline constexpr float kArmoryLookEffectDollScale = 0.75F;
inline constexpr float kArmoryLookEffectDollLift = 0.225F;
// LA MARGE DE LA TOILE DE L'EFFET, en boîtes du pantin réduit : assez pour
// atteindre chaque bord de la vignette, dont le plus loin est le bas.
inline constexpr float kArmoryLookEffectMarginBoxes =
    kArmoryLookEffectDollLift / kArmoryLookEffectDollScale;

// LA VIGNETTE D'UN LOOK dans sa boîte, teinte de `tint` : le pantin, ses pieds
// au bas, entre les deux passes de son effet de chapeau ; ou l'icône d'un look
// qui n'a ni sprite ni effet. La forme d'attente tient la place d'un pantin pas
// encore peint. Publique pour que le banc la peigne comme l'onglet.
void DrawArmoryLookVignette(ImDrawList* into, const ArmoryLookView& look, ImVec2 top_left,
                            ImVec2 size, ImU32 tint);

// UN LOOK QUE LE PANNEAU DE RÉVÉLATION MONTRE.
struct ArmoryLookRevealView {
  // Sa vignette, son nom et son emplacement, comme la grille les tient.
  ArmoryLookView look;
  // Son rang d'acquisition : « Collection 37 / 2 820 ».
  int rank = 0;
  // La part du fondu écoulée : voir `ArmoryLookFadeTint`.
  float colour = 0.0F;
};

// LE PANNEAU DE RÉVÉLATION, composé par `app` ; vide, il ne se montre pas.
struct ArmoryRevealView {
  std::span<const ArmoryLookRevealView> looks;
  // Les looks qu'il ne montre pas : « +N looks ».
  int more = 0;
  // Le catalogue entier, pour le rang.
  int total = 0;
  // La phrase des looks ouverts, sous les vignettes.
  std::string_view notice;
};

// LE BILAN DE LA COLLECTION ENTIÈRE, sans recherche ni filtre.
struct ArmoryLookTally {
  int total = 0;
  int acquired = 0;
  std::array<int, kArmoryLookSlotCount> slot_total{};
  std::array<int, kArmoryLookSlotCount> slot_acquired{};
};
[[nodiscard]] ArmoryLookTally TallyArmoryLooks(std::span<const ArmoryLookView> looks);

// OÙ EN SONT LES PALIERS pour `acquired` looks acquis : combien sont atteints,
// et le prochain — nul quand tous le sont.
struct ArmoryLookTierProgress {
  int reached = 0;
  const ArmoryLookTierView* next = nullptr;
};
[[nodiscard]] ArmoryLookTierProgress ArmoryLookTierProgressOf(
    std::span<const ArmoryLookTierView> tiers, int acquired);

// LE LOOK RÉPOND-IL À LA RECHERCHE ? Son nom, à la casse ASCII près. Une
// recherche vide ne cache rien.
[[nodiscard]] bool ArmoryLookMatches(const ArmoryLookView& look, std::string_view needle);

// Ce que l'onglet garde d'une image à l'autre, dans l'état de la fenêtre.
struct ArmoryLooksState {
  ArmoryLookOwnership ownership = ArmoryLookOwnership::kAll;
  // L'emplacement filtré ; vide : tous.
  std::optional<ArmoryLookSlot> slot;
  ArmoryLookSort sort = ArmoryLookSort::kName;

  // L'ORDRE DES VIGNETTES : des rangs dans `looks`, filtrés et triés, refaits
  // quand l'un de ce qui les a produits change.
  std::vector<int> order;
  // Les comptes des filtres d'acquisition, sous la recherche et l'emplacement.
  std::array<int, kArmoryLookOwnershipCount> ownership_counts{};
  // Les acquis et le total de chaque emplacement, sous la recherche seule.
  std::array<int, kArmoryLookSlotCount> slot_acquired{};
  std::array<int, kArmoryLookSlotCount> slot_total{};
  // Le bilan de la collection entière.
  ArmoryLookTally tally;
  bool order_ready = false;
  std::uint32_t order_revision = 0;
  std::string order_search;
  ArmoryLookOwnership order_ownership = ArmoryLookOwnership::kAll;
  std::optional<ArmoryLookSlot> order_slot;
  ArmoryLookSort order_sort = ArmoryLookSort::kName;

  // LE LOOK QUI SE DESSINE MÊME HORS DE VUE : celui dont le menu est ouvert.
  // ImGui ferme un menu dont l'objet ne se pose plus.
  std::optional<std::uint32_t> held_look;

  // LE DÉBLOCAGE QUI ATTEND SA CONFIRMATION, et la boîte à ouvrir à l'image
  // suivante.
  std::optional<ArmoryUnlockAsk> unlock_asked;
  bool unlock_box_due = false;

  // ⚠ DEUX RELEVÉS, PAS DES RÉGLAGES, lus par `app` après l'image :
  // l'onglet s'est-il dessiné — sinon ses pantins se libèrent —, et les looks
  // À PANTIN — un sprite ou un effet de chapeau — dont le pantin s'est posé, par
  // leur objet, dans l'ordre du dessin. Seuls ceux-là se peignent.
  bool tab_drawn = false;
  std::vector<std::uint32_t> vignettes_drawn;

  // « DÉBLOQUER LES LOOKS RANGÉS » QUI ATTEND SA CONFIRMATION : les costumes
  // qu'il lierait, et la boîte à ouvrir à l'image suivante.
  std::vector<std::uint32_t> unlock_all_asked;
  bool unlock_all_box_due = false;
};

// LES COSTUMES QUE « DÉBLOQUER LES LOOKS RANGÉS » LIERAIT : pour chaque look
// manquant, celui qui le débloquerait, dans l'ordre de la liste.
[[nodiscard]] std::vector<std::uint32_t> ArmoryUnlockablePieces(const ArmoryLooksView& view);

// Refait l'ordre et les comptes si la révision, la recherche, un filtre ou le
// tri a changé depuis la dernière fois.
void RefreshArmoryLookOrder(ArmoryLooksState& state, const ArmoryLooksView& view,
                            std::string_view search);

}  // namespace ro::ui
