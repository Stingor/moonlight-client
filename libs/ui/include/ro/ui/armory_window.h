#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <imgui.h>

#include "ro/ui/armory_view.h"
#include "ro/ui/skin_art.h"

namespace ro::ui {

// LA FENÊTRE DE L'ARMURERIE : ce qu'elle garde d'une image à l'autre, les
// gestes qu'elle rend, et ses outils. La vue que `app` compose pour elle
// est dans `armory_view.h`.

// ⚠ L'IDENTITÉ NE SE TRADUIT PAS : elle porte la place et la taille que le
// joueur a données à la fenêtre.
inline constexpr const char* kArmoryWindowId = "armory";

// Ce que la fenêtre garde d'une image à l'autre.
struct ArmoryWindowState {
  bool open = false;
  // Dessinée à l'image précédente. C'EST CE QUI DIT QU'ELLE VIENT DE SE FERMER,
  // quelle que soit la main qui l'a fermée : le verrou est alors à rendre au
  // serveur. `app` le remet à faux quand la session se termine.
  bool shown = false;
  // LA HAUTEUR SOUS LAQUELLE L'ONGLET MONTRÉ NE TIENT PLUS, en pixels d'écran,
  // mesurée à l'image précédente : la fenêtre ne descend pas en dessous.
  // Zéro pour un onglet qui se contente de la taille minimale.
  float least_height = 0.0F;
  // LA LARGEUR SOUS LAQUELLE UNE LIGNE DE L'ONGLET MONTRÉ SORTIRAIT PAR LA
  // DROITE, de même : une table et ses colonnes fixes, une rangée de boutons
  // qui ne passe pas à la ligne. Elle suit l'échelle de l'interface et la
  // langue, que nulle largeur fixe ne suit.
  float least_width = 0.0F;
  bool raise = false;
  // L'onglet montré, tel que la barre l'a dit à la dernière image.
  ArmoryTab tab = ArmoryTab::kSets;
  // L'ONGLET À MONTRER, posé par `app` : la barre le choisit à l'image
  // suivante, puis la demande s'efface.
  std::optional<ArmoryTab> tab_request;
  // LA RECHERCHE COMMUNE AUX ONGLETS.
  char search[64] = {};
  // LA LÉGENDE DU PIED — rangée, sur moi, autre perso, place libre —, qu'un
  // petit bouton replie. Montrée d'usine.
  bool legend_shown = true;
  // LES PIÈCES IDENTIQUES EN UNE LIGNE, aux onglets Pièces et Sur moi : le
  // bouton « Grouper » du pied le renverse. Voir `FoldArmoryAlike`.
  bool group_alike = false;
  // L'ONGLET PIÈCES EN GRILLE D'ICÔNES, et non en table : le bouton
  // « Grille » de son pied le renverse. Mêmes lignes, même ordre, mêmes
  // gestes. Voir `DrawArmoryPieceGrid`.
  bool pieces_grid = false;
  // LES LIGNES DES TABLES DE PIÈCES EN TROIS ÉTAGES — le nom, les cards, puis
  // les enchants et les options —, et non en deux. Le bouton « Compact » du
  // pied des onglets Pièces et Sur moi le renverse. Détaillées d'usine.
  bool pieces_detailed = true;
  // L'INFOBULLE D'UNE PIÈCE MONTRE À CÔTÉ CELLE QUE LE PERSONNAGE PORTE au
  // même emplacement. C'est le réglage « Comparer avec l'item porté » des
  // descriptions, que `app` recopie à chaque image. Voir `ArmoryWornAlongside`.
  bool compare_worn = true;
  // Le bouton « Signaler un bug » de la barre de titre, selon le réglage.
  bool bug_report = false;

  // ── L'onglet Sets ──────────────────────────────────────────────────────────
  // LA FICHE OUVERTE ; vide : la grille. Un set qui disparaît de la vue ramène
  // à la grille.
  std::optional<std::uint16_t> open_set;
  // L'étage montré par la fiche, remis au genre du set à chaque ouverture.
  ArmoryLayer sheet_layer = ArmoryLayer::kGeneral;
  // D9 : LES PIÈCES QU'UN SET REMPLACE REPARTENT À L'ARMURERIE, et non dans
  // l'Inventory. Cochée d'usine.
  bool store_replaced = true;
  // Le renommage ou la copie en cours, et la saisie de leur nom.
  bool renaming = false;
  bool copying = false;
  char rename[kArmorySetNameBytes + 1] = {};
  // LE SÉLECTEUR D'UNE PLACE, qu'un clic sur elle ouvre.
  struct PlacePicker {
    // Le set et la place visés ; vide : fermé.
    std::uint16_t set_no = 0;
    ArmoryLayer layer = ArmoryLayer::kGeneral;
    std::optional<std::uint8_t> place;
    // Le clic vient d'avoir lieu : la fiche ouvre le sélecteur à cette image.
    bool asked = false;
    char search[64] = {};
  };
  PlacePicker picker;
  // LA SUPPRESSION DEMANDÉE DANS LA FICHE : la boîte qui la confirme s'ouvre
  // au niveau de la fenêtre, pas sous l'onglet.
  bool delete_asked = false;

  // LES SEULS SETS DU JOB DU PERSONNAGE, et ceux d'aucun job : la case
  // « Portables par… » de la grille. Cochée d'usine. Voir `ArmorySetView::job_here`.
  bool sets_wearable_only = true;

  // L'ORDRE DES CARTES : des rangs dans `sets`, filtrés par la recherche et la
  // case, et triés, refaits quand l'une des deux révisions, la recherche ou la
  // case change. `set_order_hidden` compte les sets que la case seule écarte.
  std::vector<int> set_order;
  int set_order_hidden = 0;
  bool set_order_ready = false;
  bool set_order_wearable_only = false;
  std::uint32_t set_order_revision = 0;
  std::uint32_t set_order_sets_revision = 0;
  std::string set_order_search;

  // L'INDEX DES PIÈCES PAR NUMÉRO : des couples (numéro, rang dans `pieces`)
  // triés, refaits à chaque révision. Un set cite ses pièces par numéro, et
  // soixante sets en citent jusqu'à mille deux cents.
  std::vector<std::pair<std::uint32_t, int>> piece_index;
  bool piece_index_ready = false;
  std::uint32_t piece_index_revision = 0;

  // ⚠ UN RELEVÉ, PAS UN RÉGLAGE : les sets dont le mannequin s'est dessiné à
  // cette image, lu par `app` pour ne composer que ceux-là.
  std::vector<std::uint16_t> mannequins_drawn;
  // ⚠ UN RELEVÉ AUSSI : les pièces dont l'icône s'est dessinée à cette image,
  // lu par `app` pour ne charger que leurs icônes.
  std::vector<std::uint32_t> pieces_drawn;

  // ── L'onglet Pièces ────────────────────────────────────────────────────────
  // La famille filtrée ; vide : toutes.
  std::optional<ArmoryFamily> family;
  // « ÉQUIPEMENTS » : toutes les familles sauf les costumes. Exclusif d'une
  // famille choisie : l'un des deux, au plus, est posé.
  bool equipment_only = false;
  bool wearable_only = false;
  bool outside_sets_only = false;
  bool favorites_only = false;
  ArmorySort sort = ArmorySort::kName;
  // LE SENS DU TRI, qu'un second clic sur l'en-tête inverse. Le nom départage
  // toujours dans l'ordre montant.
  bool sort_descending = false;
  // Les en-têtes de la table, tenus d'accord avec `sort` : « Par famille »
  // n'a pas de colonne, et ne pose aucune flèche.
  ArmoryHeaderSort pieces_header;

  // L'ORDRE DES LIGNES : des rangs dans `pieces`, filtrés et triés, refaits
  // quand l'un de ce qui les a produits change. Groupées, chaque ligne garde
  // la première de son groupe, et `order_counts` son nombre de pièces, au
  // même rang ; vide sans groupement.
  std::vector<int> order;
  std::vector<int> order_counts;
  // Groupées : les rangs des pièces de chaque ligne, sa première en tête.
  std::vector<std::vector<int>> order_members;
  // Les comptes des filtres, sous la recherche et les deux cases.
  std::array<int, kArmoryFamilyCount> family_counts{};
  int filtered_total = 0;
  bool order_ready = false;
  std::uint32_t order_revision = 0;
  std::string order_search;
  std::optional<ArmoryFamily> order_family;
  bool order_equipment_only = false;
  bool order_wearable_only = false;
  bool order_outside_sets_only = false;
  bool order_favorites_only = false;
  bool order_group_alike = false;
  ArmorySort order_sort = ArmorySort::kName;
  bool order_sort_descending = false;

  // ── L'onglet Sur moi ───────────────────────────────────────────────────────
  // SES LIGNES : des rangs dans `pieces`, puis, au-delà de leur nombre, dans
  // `bag_items` (`ArmoryRowPiece`) ; portées d'abord, sous la recherche,
  // refaites quand la révision ou la recherche change. Ses comptes — les
  // lignes, et les portées parmi elles — ne regardent pas la recherche.
  std::vector<int> on_me_order;
  // Groupées : le nombre de pièces de chaque ligne, comme `order_counts`.
  std::vector<int> on_me_counts;
  std::vector<std::vector<int>> on_me_members;
  bool on_me_group_alike = false;
  int on_me_total = 0;
  int on_me_worn = 0;
  bool on_me_ready = false;
  std::uint32_t on_me_revision = 0;
  std::string on_me_search;
  // SON TRI PAR LES EN-TÊTES ; sans flèche, l'ordre de l'onglet.
  ArmoryHeaderSort on_me_header;
  std::optional<ArmorySort> on_me_order_key;
  bool on_me_order_descending = false;

  // ── Le geste groupé ────────────────────────────────────────────────────────
  // LA QUESTION « COMBIEN » d'un geste sur une ligne groupée : prendre
  // (`group_take`) ou ranger, et ses entrées dans l'ordre de la ligne — des
  // `piece_no`, ou des places du sac. Vide : aucune question.
  std::vector<std::uint32_t> group_entries;
  bool group_take = false;
  int group_amount = 0;
  // LA LIGNE GROUPÉE QU'ON TIRE : ses pièces rangées, que l'Inventory qui la
  // reçoit prend par la même question. Vide hors d'un glisser.
  std::vector<std::uint32_t> group_drag;

  // LA LIGNE QUI SE DESSINE MÊME HORS DE VUE — celle dont le menu est ouvert,
  // ou que la souris tient —, par sa clé (`ArmoryRowKey`). Seules les lignes
  // visibles se posent, et ImGui ferme un menu ou lâche un glisser dont
  // l'objet ne se pose plus.
  std::optional<std::uint32_t> held_piece;

  // ── L'onglet Looks ─────────────────────────────────────────────────────────
  ArmoryLooksState looks;

  // LE TITRE, court, et les jauges de la ligne de la recherche, recomposés
  // quand un compte, un plafond ou la langue change.
  std::string title;
  std::array<ArmoryGaugeView, kArmoryGaugeCount> gauges;
  int title_pieces = -1;
  int title_sets = -1;
  int title_piece_capacity = -1;
  int title_costumes = -1;
  int title_costume_capacity = -1;
  bool title_shelves_known = false;
  int title_set_capacity = -1;
  std::size_t title_language = static_cast<std::size_t>(-1);
};

// CE QUE LA FENÊTRE DEMANDE AU SERVEUR.
enum class ArmoryVerb : std::uint8_t {
  kNothing,
  // La fenêtre se ferme : rendre le verrou.
  kClose,
  // « Réessayer » : redemander l'armurerie au serveur.
  kRetry,
  // `piece_no` : la pièce rangée passe dans l'Inventory.
  kWithdraw,
  // `piece_no` : la pièce rangée passe dans l'Inventory, puis le personnage la
  // porte.
  kWithdrawWear,
  // `piece_no` : la pièce sur moi revient à l'armurerie.
  kStore,
  // `bag_slot` : la place de l'Inventory dont l'objet entre dans l'armurerie.
  kDeposit,
  // Tout l'équipement de l'Inventory que le personnage ne porte pas.
  kStoreUnworn,
  // `piece_no`, `favorite` : l'étoile des favoris de la pièce, posée ou ôtée.
  kFavorite,
  // `bag_slot`, `favorite` : l'étoile d'un objet du sac qui n'est pas une
  // pièce, par le geste de l'Inventory.
  kBagFavorite,
  // `entries` : les pièces rangées d'une ligne groupée passent dans
  // l'Inventory, par un geste groupé.
  kWithdrawMany,
  // `entries` : les places du sac d'une ligne groupée entrent dans
  // l'armurerie, par un geste groupé.
  kDepositMany,

  // ── Les sets : `set_no` désigne le set ─────────────────────────────────────
  // Un set neuf : vide, ou depuis ce que le personnage porte (`from_worn`),
  // sans rien déplacer.
  kCreateSet,
  // `set_name` : son nouveau nom, au plus `kArmorySetNameBytes` octets.
  kRenameSet,
  // `set_name` : le nom de sa copie, que le serveur pose à la fin de la
  // grille avec les mêmes places.
  kCopySet,
  // Le set disparaît ; ses pièces restent.
  kDeleteSet,
  // `layer`, `place`, `piece_no` : la pièce tient désormais cette place.
  kSetPlace,
  // `layer`, `place`, `bag_slot` : l'objet du sac entre dans l'armurerie, puis
  // la pièce qu'il devient tient cette place.
  kDepositToPlace,
  // `layer`, `place` : la place redevient libre.
  kClearPlace,
  // Les pièces rangées du set passent dans l'Inventory.
  kTakeSet,
  // Les mêmes, puis le personnage porte le set ; `store_replaced` (D9) dit
  // où vont les pièces qu'il remplace.
  kWearSet,
  // Tout ce que le personnage a du set, porté ou dans l'Inventory, revient à
  // l'armurerie.
  kStoreSet,
  // `before_set_no` : le set passe devant celui-ci, ou à la fin de la grille
  // (zéro). Le serveur renumérote les rangs, et la grille suit les siens.
  kMoveSet,
  // `color`, `locked` : la marque et le verrou du set, l'un des deux tel
  // qu'il est.
  kStyleSet,
  // LE JOURNAL : relire les plus récentes, ou la page d'avant.
  kLogRefresh,
  kLogOlder,

  // ── La garde-robe ──────────────────────────────────────────────────────────
  // `look_id`, `wardrobe_place` : le look se porte à cette place.
  kWearLook,
  // `look_id`, `wardrobe_place` : la place ne porte plus de look.
  kRemoveLook,
  // `piece_no` : le costume rangé débloque son look, et se lie au compte. La
  // fenêtre l'a fait confirmer.
  kUnlockLook,
  // `entries` : les costumes rangés qui débloquent chacun un look manquant,
  // liés au compte un par un. La fenêtre l'a fait confirmer.
  kUnlockLooks,
};

struct ArmoryWindowAction {
  ArmoryVerb verb = ArmoryVerb::kNothing;
  std::uint32_t piece_no = 0;
  std::uint16_t bag_slot = 0;
  std::uint16_t set_no = 0;
  // `kMoveSet` : le set devant lequel `set_no` passe ; zéro : à la fin.
  std::uint16_t before_set_no = 0;
  // `kStyleSet` : la marque voulue (`ArmorySetHue`) et le verrou voulu.
  std::uint8_t color = 0;
  bool locked = false;
  ArmoryLayer layer = ArmoryLayer::kGeneral;
  std::uint8_t place = 0;
  std::string set_name;
  bool from_worn = false;
  bool store_replaced = false;
  // `kFavorite` : l'étoile voulue.
  bool favorite = false;
  // La pièce sous la souris, et son objet pour l'aperçu de description.
  std::optional<std::uint32_t> hovered_piece;
  std::uint32_t hovered_id = 0;
  // La carte de set sous la souris.
  std::optional<std::uint16_t> hovered_set;
  // Le look sous la souris, par son objet.
  std::optional<std::uint32_t> hovered_look;
  // L'objet dont il veut la description, zéro si aucun.
  std::uint32_t describe_id = 0;
  // La puce de la barre de titre : le menu de la fenêtre.
  bool settings_asked = false;
  // « Signaler un bug » : `app` joint ce que la fenêtre montre — l'onglet, la
  // recherche, les filtres et la fiche ouverte.
  bool report_bug = false;
  // UN CLIC SUR LE PANNEAU DE RÉVÉLATION : il se ferme.
  bool reveal_closed = false;
  // UN OBJET DE L'INVENTORY LÂCHÉ SUR UNE PLACE DU SET `set_no` QUI NE LE
  // PREND PAS : la fenêtre entière le range, et ceci dit pourquoi la place l'a
  // refusé. Vide sinon. ⚠ NE VAUT QU'AVEC `kDeposit` : sans lui, rien n'est
  // parti.
  std::string unplaced_reason;
  // `kWithdrawMany`, `kDepositMany` : les entrées choisies, de une à toutes.
  std::vector<std::uint32_t> entries;
  // `kWearLook`, `kRemoveLook` : le look, par son représentant, et sa place.
  std::uint32_t look_id = 0;
  ArmoryWardrobePlace wardrobe_place = ArmoryWardrobePlace::kTop;
};

// UN GESTE DE LA GARDE-ROBE qu'offre le menu d'une vignette : porter ou
// retirer à une place, ou débloquer. `reason`, déjà traduit, dit pourquoi il
// est fermé ; nul : il est ouvert.
struct ArmoryWardrobeGesture {
  ArmoryVerb verb = ArmoryVerb::kNothing;
  ArmoryWardrobePlace place = ArmoryWardrobePlace::kTop;
  const char* reason = nullptr;
};

// LES GESTES D'UN LOOK, dans l'ordre du menu. Aucun sans garde-robe. Un look
// acquis : porter à chaque place où il se porte, ou retirer là où il l'est ;
// un seul geste fermé, qui dit pourquoi, sans sprite ou hors du job. Un look
// manquant : « Débloquer », fermé sans costume rangé qui le débloque.
// `gestures_open` : l'armurerie est tenue et entière.
[[nodiscard]] std::vector<ArmoryWardrobeGesture> ArmoryWardrobeGesturesOf(
    const ArmoryLooksView& view, const ArmoryLookView& look, bool gestures_open);

// La taille d'ouverture, qui est aussi le plancher.
inline constexpr float kArmoryFirstWidthPixels = 560.0F;
inline constexpr float kArmoryFirstHeightPixels = 520.0F;
inline constexpr float kArmoryLeastWidthPixels = 440.0F;
inline constexpr float kArmoryLeastHeightPixels = 400.0F;

[[nodiscard]] ArmoryWindowAction DrawArmoryWindow(ArmoryWindowState& state, const ArmoryView& view,
                                                  const SkinArt& art);

// LES GESTES SONT-ILS FERMÉS ? Quand un autre compte de jeu tient l'armurerie,
// quand la session ne la tient pas encore — refusée, sans réponse, ou en
// attente de sa liste ou du rejeu de son ouverture —, ou quand sa liste est
// incomplète : le serveur refuserait tout, ou la fenêtre montrerait une liste
// fausse.
[[nodiscard]] constexpr bool ArmoryGesturesShut(const ArmoryView& view) noexcept {
  return view.blocked || view.unheld || view.loading || view.incomplete;
}

// LA PIÈCE RÉPOND-ELLE À LA RECHERCHE ? Le nom, les cards serties, les options
// et les noms de ses sets, à la casse ASCII près. Une recherche vide ne cache
// rien.
[[nodiscard]] bool ArmoryPieceMatches(const ArmoryPieceView& piece,
                                      std::span<const ArmorySetView> sets, std::string_view needle);

// LE COMPTE DE « ÉQUIPEMENTS » : celui de « Tout », moins les costumes, sous
// la recherche et les cases de l'onglet Pièces à leur dernier ordre.
[[nodiscard]] int ArmoryEquipmentCount(const ArmoryWindowState& state) noexcept;

// LE NOM D'UN SET TEL QU'IL PART : sans blanc aux bords, ramené à
// `kArmorySetNameBytes` octets sans couper un caractère.
[[nodiscard]] std::string ClampArmorySetName(std::string_view name);

// LE NOM PROPOSÉ POUR LA COPIE D'UN SET : « <nom> (copie) », le nom raccourci
// sans couper un caractère pour que le tout tienne en `kArmorySetNameBytes`
// octets.
[[nodiscard]] std::string ArmorySetCopyName(std::string_view name);

// LA CIBLE D'UNE PIÈCE QU'ON TIRE HORS DE L'ARMURERIE, à poser par la fenêtre
// qui la reçoit, juste après l'élément qui sert de cible. Rend le numéro de la
// pièce lâchée, vide si rien n'a été lâché. Seule une pièce RANGÉE s'y lâche :
// les autres sont déjà hors de l'armurerie.
[[nodiscard]] std::optional<std::uint32_t> AcceptArmoryPieceDrop();

// LES ENTRÉES D'UN GESTE GROUPÉ sur les pièces d'une ligne, `members` étant
// leurs rangs (`ArmoryRowPiece`) : les pièces rangées pour prendre, les places
// du sac pour ranger — ni en attente, ni perdues, ni refusées d'avance.
[[nodiscard]] std::vector<std::uint32_t> ArmoryGroupEntries(const ArmoryView& view,
                                                            std::span<const int> members,
                                                            bool take);

// UNE LIGNE GROUPÉE DEMANDE COMBIEN : la question se pose, sur des pièces
// rangées pour prendre, sur des places du sac pour ranger. Faux, et rien ne se
// pose, à moins de deux entrées : le geste vise alors sa seule pièce.
bool AskArmoryGroup(ArmoryWindowState& state, bool take, std::vector<std::uint32_t> entries);
// LA RÉPONSE À LA QUESTION : le geste groupé sur les `amount` premières
// entrées, borné à une et à toutes.
[[nodiscard]] ArmoryWindowAction ArmoryGroupAnswer(const ArmoryWindowState& state, int amount);

// LA PIÈCE RANGÉE QU'ON LÂCHE SUR L'ÉQUIPEMENT PORTÉ, pour la porter : la
// fiche de personnage et la fenêtre d'équipement l'appellent entre
// `BeginDragDropTarget` et `EndDragDropTarget`. Rend son numéro au lâcher.
// Seule une pièce RANGÉE que ce personnage peut porter s'y lâche. `flags` :
// ceux d'`AcceptDragDropPayload`, pour une cible qui dessine son propre
// cadre ou suit la pièce avant le lâcher.
[[nodiscard]] std::optional<std::uint32_t> AcceptArmoryPieceToWear(
    ImGuiDragDropFlags flags = ImGuiDragDropFlags_None);

// LA PIÈCE RANGÉE QU'ON TIRE, si ce personnage peut la porter : ses places
// (`ArmoryPieceDrag::wear_places`). Rien n'est accepté.
[[nodiscard]] std::optional<std::uint16_t> CarriedArmoryPieceToWearPlaces();

// LA PIÈCE SUR MOI, NON PORTÉE, QU'ON TIRE : sa place dans l'Inventory, si ce
// personnage peut la porter. Rien n'est accepté : la cible accepte la charge
// à sa façon, et la porte comme un objet du sac.
[[nodiscard]] std::optional<std::uint16_t> CarriedArmoryPieceToWearFromBag();

}  // namespace ro::ui
