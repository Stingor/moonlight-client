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

#include "ro/ui/armory_look_model.h"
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

// LES DEUX ÉTAGES D'UN SET, comme les deux onglets de la fenêtre
// d'équipement. C'est aussi le GENRE d'un set : un set Costume change le look
// sans toucher à l'équipement.
enum class ArmoryLayer : std::uint8_t { kGeneral, kCostume };
inline constexpr std::size_t kArmoryLayerCount = 2;

// LA CHARGE D'UNE PIÈCE QU'ON GLISSE DEPUIS L'ONGLET PIÈCES OU DEPUIS LA PLACE
// D'UN SET : vers une place de set, hors du set, ou hors de l'armurerie.
//
// ⚠ UN NOM À ELLE, et non celui des objets du sac : une pièce de l'armurerie
// n'est pas une place d'Inventory. Seule une cible qui la demande nommément
// l'accepte. Une place de set prend toute pièce qui ne sort pas d'une place ;
// l'Inventory ne prend qu'une pièce RANGÉE — voir `AcceptArmoryPieceDrop`.
inline constexpr const char* kArmoryPieceDragPayload = "ro_armory_piece";
struct ArmoryPieceDrag {
  std::uint32_t piece_no = 0;
  std::uint32_t item_id = 0;
  // Rangée dans l'armurerie : elle seule peut en sortir.
  bool stored = false;
  // CE PERSONNAGE PEUT LA PORTER : seule une pièce rangée qu'il peut porter
  // s'équipe d'un lâcher sur la fiche ou la fenêtre d'équipement.
  bool wearable_here = false;
  // SUR MOI ET NON PORTÉE : sa place dans l'Inventory, d'où elle se porte comme
  // un objet du sac. Zéro pour toute autre pièce.
  std::uint16_t unworn_bag_slot = 0;
  // LES PLACES OÙ ELLE SE PORTE, générales et costume réunies, un bit par rang
  // de place — ceux de la fenêtre d'équipement.
  std::uint16_t wear_places = 0;
  // TIRÉE DE LA PLACE D'UN SET : celle qu'elle quitterait, lâchée sur « Retirer
  // du set ». Une autre place ne la prend pas : rien ne s'y échange.
  bool from_place = false;
  std::uint16_t set_no = 0;
  ArmoryLayer layer = ArmoryLayer::kGeneral;
  std::uint8_t place = 0;
};

// LES DIX PLACES D'UN ÉTAGE, numérotées comme celles de la fenêtre
// d'équipement (`kEquipWindowPlaceCount`), dans l'ordre des bits du serveur :
//
//   gauche :  8 coiffe haute · 0 coiffe basse · 1 arme · 2 cape · 3 accessoire
//   droite :  9 coiffe du milieu · 4 armure · 5 bouclier · 6 chaussures · 7 accessoire
inline constexpr std::size_t kArmoryPlaceCount = 10;
// L'arme, et la place qu'une arme à deux mains tient avec elle.
inline constexpr std::uint8_t kArmoryWeaponPlace = 1;
inline constexpr std::uint8_t kArmoryShieldPlace = 5;
// LES PLACES DE L'ÉTAGE COSTUME, comme au serveur : les trois coiffes et la
// cape, aux rangs de leurs places générales.
inline constexpr std::uint8_t kArmoryHeadLowPlace = 0;
inline constexpr std::uint8_t kArmoryGarmentPlace = 2;
inline constexpr std::uint8_t kArmoryHeadTopPlace = 8;
inline constexpr std::uint8_t kArmoryHeadMidPlace = 9;
// Les mêmes, un bit au rang de chaque place.
inline constexpr std::uint16_t kArmoryCostumePlaces =
    (1U << kArmoryHeadLowPlace) | (1U << kArmoryGarmentPlace) | (1U << kArmoryHeadTopPlace) |
    (1U << kArmoryHeadMidPlace);

// LE NOM D'UN SET tient en 24 octets d'UTF-8, terminateur non compris.
inline constexpr std::size_t kArmorySetNameBytes = 24;

// UNE PLACE D'UN SET, et la pièce qui la tient.
//
// ⚠ SON ÉTAT NE SE DIT PAS ICI : il se lit sur la pièce — rangée, sur moi,
// ailleurs —, et une place sans pièce est libre. Deux vues ne peuvent pas se
// contredire si l'une n'existe pas.
struct ArmorySetPlaceView {
  ArmoryLayer layer = ArmoryLayer::kGeneral;
  // De zéro à `kArmoryPlaceCount` exclu.
  std::uint8_t place = 0;
  // Vide : place libre.
  std::optional<std::uint32_t> piece_no;
};

// UN SET.
struct ArmorySetView {
  std::uint16_t set_no = 0;
  std::string_view name;
  ArmoryLayer kind = ArmoryLayer::kGeneral;
  // LE RANG DANS LA GRILLE, donné par le serveur ; le numéro départage.
  std::uint16_t order = 0;
  // Le job pour lequel il est fait, déjà traduit ; vide : aucun.
  std::string_view job;
  // FAIT POUR LE JOB DU PERSONNAGE CONNECTÉ — le même numéro de job —, ou pour
  // aucun : la case « Portables par… » de la grille ne montre que ceux-là.
  bool job_here = true;
  // LES PLACES QU'IL DÉCLARE, une pastille chacune sur sa carte. Une place
  // que la fiche montre sans qu'il la déclare est libre.
  std::span<const ArmorySetPlaceView> places;
  // Le personnage connecté peut-il le porter ? Sinon, il le prend sans le
  // porter.
  bool wearable_here = true;
  // UNE COMMANDE LE CONCERNANT EST PARTIE, sans réponse encore : ses gestes se
  // grisent.
  bool pending = false;
  // LE MANNEQUIN : le personnage connecté habillé du set, composé par `app` à
  // la boîte `kArmoryMannequin*Pixels`. Vide : une forme d'attente le remplace.
  SkinImage mannequin;
  // SES PIÈCES ALLUMENT UN EFFET DE CHAPEAU : le mannequin se réduit pour lui
  // faire place, comme le pantin d'un look — voir `kArmoryLookEffectDollScale`.
  bool has_effect = false;
  // Le rappel qui peint ces effets autour de lui, vide tant que son peintre
  // n'est pas venu. Voir `DollOverlay`.
  DollOverlay effect;
};

// LA BOÎTE OÙ `app` COMPOSE UN MANNEQUIN, en pixels de sprite. La fiche la
// montre à l'échelle de l'interface, une carte la réduit ; l'image garde ses
// proportions et pose ses pieds au bas de la boîte.
inline constexpr float kArmoryMannequinWidthPixels = 96.0F;
inline constexpr float kArmoryMannequinHeightPixels = 128.0F;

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
  // SUR MOI pour le serveur, mais l'Inventory ne l'a plus — jetée, vendue
  // depuis la liste. « Ranger » se grise : le serveur ne la trouverait pas.
  bool lost = false;
  // AILLEURS : le personnage qui la tient.
  std::string_view holder;
  // Le personnage connecté peut-il la porter — job, niveau, sexe ?
  bool wearable_here = false;
  // UNE ARME À DEUX MAINS : dans un set, elle tient aussi la place du
  // bouclier.
  bool two_handed = false;
  // LES PLACES QU'ELLE PEUT TENIR DANS UN SET, à chaque étage : un bit au rang
  // de chaque place, d'après les emplacements de l'objet, comme le serveur
  // les juge. Une cape costume ne tient que la cape, une coiffe haute que la
  // coiffe haute.
  std::uint16_t general_places = 0;
  std::uint16_t costume_places = 0;
  // UNE COMMANDE LA CONCERNANT EST PARTIE, sans réponse encore : son geste se
  // grise, pour qu'un second clic ne la redemande pas.
  bool pending = false;
  // L'ÉTOILE DES FAVORIS. Sur moi, celle de l'Inventory, que le sac et le
  // storage montrent aussi ; sinon, celle de sa ligne.
  bool favorite = false;
  // Son étoile attend le verdict du serveur : la case se grise.
  bool favorite_pending = false;
  // SA PLACE DANS L'INVENTORY, pour une pièce sur moi que le sac tient et pour
  // un objet du sac ; zéro sinon. C'est ce qu'un objet tiré de l'Inventory
  // désigne.
  std::uint16_t bag_slot = 0;
  // LA SORTE DE SON EXEMPLAIRE : deux vues de même sorte portent des objets
  // que rien ne distingue — objet, identification, état, lien, location,
  // raffinement, grade, cards, options —, comme au Storage. Zéro : aucune,
  // elle reste seule sur sa ligne.
  std::uint32_t alike = 0;
  // SON RAFFINEMENT, que le badge d'une case de la grille écrit — son nom le
  // porte déjà.
  int refine_level = 0;

  // ── UN OBJET DU SAC QUI N'EST PAS ENCORE UNE PIÈCE (`ArmoryView::bag_items`)
  // Son `piece_no` est nul, sa `place` est `kOnMe`, `pending` dit qu'un dépôt
  // de sa place attend son verdict, et `favorite` est l'étoile de
  // l'Inventory. Le choisir pour une place le range d'abord.
  bool bag_item = false;
  // Louée : l'armurerie refuse ce qui expire.
  bool rented = false;
  // Inscrite au jeu d'équipement de rechange : l'armurerie la refuse.
  bool in_equip_switch = false;
  // La fiche de l'objet, ou d'une card sertie, interdit le storage : le
  // serveur refuse aussi l'armurerie.
  bool not_storable = false;
  // L'ÉTAGÈRE DE SA LIGNE : celle des costumes, sinon celle des pièces. Pour
  // une pièce, le serveur l'a dite ; pour un objet du sac, c'est celle où il
  // entrerait.
  bool costume = false;
  // OBJET DU SAC SANS LIGNE, son étagère est pleine : le dépôt le refuserait.
  // Une pièce sortie qui revient garde sa ligne, et n'est jamais retenue.
  bool shelf_full = false;
};

// LE TON D'UN VERDICT DU SERVEUR.
enum class ArmoryTone : std::uint8_t { kDone, kRefusal };

// CE QUE LA FENÊTRE SAIT DE L'ARMURERIE, posé par l'appelant à chaque image.
struct ArmoryView {
  std::span<const ArmoryPieceView> pieces;
  // LES OBJETS DU SAC QUE L'ARMURERIE POURRAIT PRENDRE et qui n'y sont pas
  // encore, ceux qu'elle refuserait compris (`rented`, `not_storable`) : le
  // sélecteur d'une place les propose à part, et grise ceux-là.
  std::span<const ArmoryPieceView> bag_items;
  std::span<const ArmorySetView> sets;
  // CHANGE À CHAQUE LISTE OU DIFFÉRENCE REÇUE, de pièces comme de sets : c'est
  // ce qui refait les filtres, les tris et l'index des pièces, et rien d'autre.
  // Une pièce qui change d'état sans que la révision bouge resterait à sa place
  // d'avant.
  std::uint32_t revision = 0;
  // LES PLAFONDS DU SERVEUR, pour le titre : celui des pièces, celui des
  // costumes, celui des sets. Un plafond nul ne s'écrit pas, sauf celui d'une
  // étagère que `shelves_known` dit reçu.
  int piece_capacity = 0;
  int costume_capacity = 0;
  int set_capacity = 0;
  // LA LISTE A DIT LES PLAFONDS DES ÉTAGÈRES : un plafond nul y est réel.
  bool shelves_known = false;
  // LES PLACES DU SAC DONT L'OBJET BUTERAIT SUR LE PLAFOND DE SON ÉTAGÈRE, par
  // ordre croissant : ni la zone de dépôt ni la liste ne le prennent.
  std::span<const std::uint16_t> shelf_full_slots;
  // LE PERSONNAGE CONNECTÉ, pour la case « Portables par ».
  std::string_view character_name;
  // L'ÉQUIPEMENT DE L'INVENTORY QUE LE PERSONNAGE NE PORTE PAS et que
  // l'armurerie accepterait : le compte du bouton « Ranger l'équipement non
  // porté ».
  int unworn_count = 0;
  // LE SERVEUR SERT L'ORGANISATION (règle 40) : une ligne groupée se prend et
  // se range entière, par un geste groupé, après la question « combien ».
  // Sans elle, le geste d'une ligne groupée vise sa première pièce.
  bool organize = false;
  // LA FENÊTRE ATTEND SA LISTE : elle arrive en morceaux, ou l'ouverture est
  // partie, ou attend de se rejouer après un refus pour la vitesse, sans que la
  // session tienne déjà l'armurerie. Rien n'y est encore sûr : les gestes se
  // grisent (`ArmoryGesturesShut`), et la fenêtre ne se dit pas vide.
  bool loading = false;
  // UN AUTRE COMPTE DE JEU DU MÊME COMPTE MOONLIGHT TIENT L'ARMURERIE : tous les
  // gestes se grisent.
  bool blocked = false;
  // LA SESSION NE TIENT PAS L'ARMURERIE — ni ouverte, ni en réception, ni prise
  // ailleurs : l'ouverture a été refusée ou est restée sans réponse. La fenêtre
  // le dit et grise ses gestes, que le serveur refuserait tous.
  bool unheld = false;
  // LA LISTE EST ARRIVÉE INCOMPLÈTE et ne s'est pas réparée : les gestes se
  // grisent tant qu'une liste entière n'est pas venue.
  bool incomplete = false;
  // « RÉESSAYER » S'OFFRE : la fenêtre n'est pas tenue, ou l'est mal, et aucune
  // ouverture n'est en vol.
  bool retry_offered = false;
  // Le dernier verdict, traduit, VIDE quand il n'y a plus rien à dire.
  std::string_view notice;
  ArmoryTone notice_tone = ArmoryTone::kDone;
  // LA COLLECTION DE LOOKS, NULLE TANT QUE LE SERVEUR NE LA SERT PAS : son
  // onglet ne se montre alors pas.
  const ArmoryLooksView* looks = nullptr;
  // LES LOOKS QU'UN GESTE DU JOUEUR VIENT D'OUVRIR : le panneau se montre par
  // -dessus l'onglet, quel qu'il soit, tant qu'il en porte.
  ArmoryRevealView reveal;
};

// LES ONGLETS, dans l'ordre où ils se montrent. Ne s'y trouvent que ceux que la
// fenêtre sait dessiner : un onglet sans contenu ne se montre pas.
//
// SUR MOI : tout l'équipement que le personnage connecté tient et que
// l'armurerie pourrait prendre — ses pièces, et l'équipement de l'Inventory
// qu'elle n'a pas encore (`ArmoryView::bag_items`) —, porté d'abord. LOOKS :
// la collection des costumes, quand la vue la porte.
enum class ArmoryTab : std::uint8_t { kSets, kPieces, kOnMe, kLooks };
inline constexpr std::size_t kArmoryTabCount = 4;

// LE TRI DE L'ONGLET PIÈCES. Chacun départage par le nom.
enum class ArmorySort : std::uint8_t {
  kName,
  // Par famille d'emplacement, dans l'ordre des filtres.
  kFamily,
  // Rangées, puis sur moi, puis ailleurs (par personnage).
  kPlace,
  // Hors set d'abord, puis par le nom du premier de ses sets, dans l'ordre
  // des noms.
  kSets,
  // Les favorites d'abord.
  kFavorite,
};
inline constexpr std::size_t kArmorySortCount = 5;

// LE TRI D'UNE TABLE PAR SES EN-TÊTES : la clé, vide quand aucune flèche n'est
// posée, et le sens.
struct ArmoryHeaderSort {
  std::optional<ArmorySort> key;
  bool descending = false;
  // L'EN-TÊTE A DÉJÀ REÇU CE TRI. Sans cela, la première image prendrait
  // l'en-tête vierge pour un clic qui ôte la flèche.
  bool shown = false;
};

// ── LES JAUGES DE CAPACITÉ ─────────────────────────────────────────────────
//
// Trois jauges discrètes sur la ligne de la recherche — pièces, costumes,
// sets —, chacune avec son nombre, qui changent de couleur à l'approche du
// plafond.

// LA COULEUR D'UNE JAUGE : au calme, près du plafond, pleine.
enum class ArmoryGaugeTone : std::uint8_t { kCalm, kNear, kFull };

// LES SEUILS, en part du plafond : à partir de `kArmoryGaugeNearShare`, la
// jauge prévient ; à partir de `kArmoryGaugeFullShare`, elle se dit pleine.
inline constexpr float kArmoryGaugeNearShare = 0.8F;
inline constexpr float kArmoryGaugeFullShare = 0.95F;

// La couleur de `count` sous `capacity`. Un plafond nul ou inconnu laisse la
// jauge au calme : c'est son appelant qui sait si l'étagère est fermée.
[[nodiscard]] ArmoryGaugeTone ArmoryGaugeToneOf(int count, int capacity) noexcept;

enum class ArmoryGaugeKind : std::uint8_t { kPieces, kCostumes, kSets };
inline constexpr std::size_t kArmoryGaugeCount = 3;

// UNE JAUGE : son texte — « 11/1000 pièces » —, sa part remplie et sa
// couleur. Sans plafond connu, elle n'a que son nombre et aucune barre ; la
// jauge des costumes ne se montre pas tant que la liste n'a pas dit le sien.
struct ArmoryGaugeView {
  bool shown = false;
  std::string label;
  // De 0 à 1 ; négative : aucune barre.
  float share = -1.0F;
  ArmoryGaugeTone tone = ArmoryGaugeTone::kCalm;
};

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
  // L'INFOBULLE D'UNE PIÈCE MONTRE À CÔTÉ CELLE QUE LE PERSONNAGE PORTE au
  // même emplacement. C'est le réglage « Comparer avec l'item porté » des
  // descriptions, que `app` recopie à chaque image. Voir `ArmoryWornAlongside`.
  bool compare_worn = true;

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
  // case, et triés, refaits quand la révision, la recherche ou la case change.
  // `set_order_hidden` compte les sets que la case seule écarte.
  std::vector<int> set_order;
  int set_order_hidden = 0;
  bool set_order_ready = false;
  bool set_order_wearable_only = false;
  std::uint32_t set_order_revision = 0;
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
};

struct ArmoryWindowAction {
  ArmoryVerb verb = ArmoryVerb::kNothing;
  std::uint32_t piece_no = 0;
  std::uint16_t bag_slot = 0;
  std::uint16_t set_no = 0;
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
  // UN CLIC SUR LE PANNEAU DE RÉVÉLATION : il se ferme.
  bool reveal_closed = false;
  // UN OBJET DE L'INVENTORY LÂCHÉ SUR UNE PLACE DU SET `set_no` QUI NE LE
  // PREND PAS : la fenêtre entière le range, et ceci dit pourquoi la place l'a
  // refusé. Vide sinon. ⚠ NE VAUT QU'AVEC `kDeposit` : sans lui, rien n'est
  // parti.
  std::string unplaced_reason;
  // `kWithdrawMany`, `kDepositMany` : les entrées choisies, de une à toutes.
  std::vector<std::uint32_t> entries;
};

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
