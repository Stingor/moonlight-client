#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "ro/ui/chat_link.h"
#include "ro/ui/item_link_cell.h"
#include "ro/ui/rich_text.h"
#include "ro/ui/skin_art.h"

namespace ro::ui {

// ── LE JOURNAL DES QUÊTES ───────────────────────────────────────────────────
//
// Une seule fenêtre : la liste à gauche, le détail de la quête choisie à
// droite. Six onglets — en cours, recommandées, suspendues, en attente,
// historique, atlas —, des catégories repliables, un tri, une recherche plein
// texte et un filtre de catégorie.
//
// 🔴 `ui` NE TIENT AUCUN ÉTAT DE JEU : `app` compose la vue à chaque image —
// lignes déjà filtrées, triées et groupées selon l'état d'interface qu'elle lit
// ici, textes déjà traduits — et reçoit en retour l'intention du joueur. La
// fenêtre ne garde que de l'état d'INTERFACE : onglet, filtre, recherche, tri,
// sélection, groupes repliés.

// L'identité de la fenêtre : clé de sa place et de la pile d'Échap.
inline constexpr const char* kQuestWindowId = "quest_log";

// ⚠ LES VALEURS SONT GRAVÉES dans `savedata\quetes.yml` : un onglet neuf prend
// la suivante, et l'ordre d'affichage est `kQuestTabOrder`.
enum class QuestTab : std::uint8_t {
  // Les quêtes actives, sauf les attentes.
  kActive = 0,
  // Les quêtes que le joueur a suspendues (le cadenas).
  kSuspended = 1,
  // Les quêtes sorties du journal, retenues par le client.
  kHistory = 2,
  // Des affiches qui invitent à commencer un contenu ; pas des quêtes.
  kRecommended = 3,
  // Les quêtes actives qui ne font qu'attendre leur échéance.
  kWaiting = 4,
  // Toutes les quêtes que le serveur sert, par région : pas le journal.
  kAtlas = 5,
};
inline constexpr std::size_t kQuestTabCount = 6;
// L'ordre des onglets à l'écran.
inline constexpr std::array<QuestTab, kQuestTabCount> kQuestTabOrder = {
    QuestTab::kActive,  QuestTab::kRecommended, QuestTab::kSuspended,
    QuestTab::kWaiting, QuestTab::kHistory,     QuestTab::kAtlas};

enum class QuestSort : std::uint8_t {
  // Les plus récemment reçues d'abord.
  kRecent = 0,
  // La plus proche de son échéance d'abord ; les quêtes sans limite à la fin.
  kTimeLeft = 1,
  kName = 2,
  // La plus avancée d'abord.
  kProgress = 3,
};
inline constexpr std::size_t kQuestSortCount = 4;

// La recherche tient dans ce tampon, zéro final compris.
inline constexpr std::size_t kQuestSearchBytes = 64;

// L'ART DE LA FENÊTRE, lu par `app` dans `renew_questui`. Une pièce absente
// n'est pas dessinée ; la fenêtre reste lisible sans aucune.
struct QuestArt {
  // Le fond d'une ligne, au repos et sélectionnée (330×46).
  SkinImage row;
  SkinImage row_selected;
  // Le cadenas : quête active, puis suspendue (20×17).
  SkinImage lock_active;
  SkinImage lock_suspended;
  // La case « suivie » (14×14).
  SkinImage track_on;
  SkinImage track_off;
  // Le filigrane du détail vide (le Poring de `bg_detail_quest`), et celui de
  // l'onglet des recommandations.
  SkinImage detail_empty;
  SkinImage detail_recommended;
};

// UN FILTRE de la barre : « all », « normal », « etc »…, son libellé, et
// l'icône qui le représente (peut être inutilisable : le libellé suffit).
struct QuestCategoryView {
  std::string_view key;
  std::string_view label;
  SkinImage image;
};

// UNE CHASSE, telle que la liste et le détail la montrent.
struct QuestHuntView {
  // « Poring Lv.1~Lv.10 », déjà composé.
  std::string_view label;
  std::int32_t killed = 0;
  // Zéro tant que le serveur ne l'a pas dit : la ligne n'a pas de compte.
  std::int32_t total = 0;
  bool done = false;
  // Le monstre dont on peut ouvrir la fiche ; zéro pour une chasse générique.
  std::uint32_t mob_id = 0;
};

// UNE RÉCOMPENSE D'ITEM : son icône, son nom, et combien.
struct QuestRewardView {
  std::uint32_t item_id = 0;
  std::string_view name;
  SkinImage icon;
  std::uint32_t count = 0;
};

// L'identifiant sous lequel vivent les boutons du lieu, à côté de ceux du PNJ.
inline constexpr const char* kQuestPlaceRowId = "##lieu";

// LE PNJ D'UNE QUÊTE, ou son lieu : là où le guidage mène.
struct QuestNpcView {
  // « prt_fild03 (365, 255) », déjà composé, et le nom affiché de la carte.
  std::string_view label;
  std::string_view map_name;
  std::int32_t cell_x = 0;
  std::int32_t cell_y = 0;
  // UN LIEU, sans PNJ : le guidage vise la case elle-même.
  bool cell = false;
};

// UNE QUÊTE DU JOURNAL.
//
// ⚠ DES VUES : elles pointent dans les tampons de `app`, valables le temps de
// l'image.
struct QuestRowView {
  std::uint32_t quest_id = 0;
  std::string_view title;
  std::string_view summary;
  // L'icône de catégorie ; inutilisable : la ligne n'en montre pas.
  SkinImage icon;
  std::string_view icon_label;
  bool active = true;
  bool tracked = false;
  // Reçue depuis la dernière fois que le joueur l'a regardée.
  bool fresh = false;
  // Toutes ses chasses sont faites : il reste à retourner voir le PNJ.
  bool objectives_met = false;
  // Le temps qui reste, déjà composé (« 2 h 13 min », « expirée ») ; vide : sans
  // limite. `expired` et `urgent` choisissent sa couleur.
  std::string_view time_left;
  bool urgent = false;
  bool expired = false;
  // UNE QUÊTE D'ATTENTE : son temps compte vers le moment où elle sera prête, et
  // `expired` veut dire « prête » — une bonne nouvelle, pas un échec.
  bool waiting = false;
  // L'avancée de 0 à 1 sur l'ensemble des chasses ; négative : aucune chasse.
  float progress = -1.0F;
  std::span<const QuestHuntView> hunts;

  // ── LE DÉTAIL ─────────────────────────────────────────────────────────────
  // Les lignes de la description, balisage du jeu compris (couleurs, <NAVI>).
  std::span<const std::string> description;
  // L'échéance en clair, « 2026/10/07 18:00 » ; vide : sans limite.
  std::string_view deadline;
  std::optional<QuestNpcView> npc;
  // Le lieu à atteindre, `cell` posé ; il prime sur le PNJ pour « Y aller ».
  std::optional<QuestNpcView> place;
  // « 1 500 » ; vide : pas de récompense de ce genre.
  std::string_view reward_base_exp;
  std::string_view reward_job_exp;
  std::span<const QuestRewardView> reward_items;
  // Sa page sur iRO Wiki, celle de la quête de l'atlas dont elle est une étape ;
  // vide : pas de bouton.
  std::string_view wiki_address;
  // L'adresse mène à la page de son épisode, faute d'une page à elle.
  bool wiki_whole_episode = false;
  // LA QUÊTE DE L'ATLAS dont elle est une étape, par sa première étape ;
  // zéro : l'atlas ne la compte pas, pas de bouton.
  std::uint32_t atlas_entry_id = 0;
  // L'ÉTAPE DES RECOMMANDÉES QUI LA PORTE : le détail y mène, et son titre
  // précède celui de la quête quand il en diffère. Affiche nulle : aucune.
  std::string_view chain_step_title;
  std::uint32_t chain_entry_id = 0;
  std::string_view chain_step_key;
  // SON RANG DANS UNE SUITE DE QUÊTES qui se remplacent une à une, de 1 à
  // `step_count` ; zéro : rien de sûr à montrer.
  std::size_t step_rank = 0;
  std::size_t step_count = 0;
  // Le catalogue ne connaît pas cette quête : le détail le dit.
  bool unknown = false;
};

// UN GROUPE DE LIGNES, sous l'en-tête de sa catégorie ; un seul groupe sans
// en-tête quand le regroupement est éteint.
struct QuestGroupView {
  std::string_view key;
  // Vide : pas d'en-tête.
  std::string_view label;
  SkinImage image;
  std::span<const QuestRowView> rows;
};

// UNE QUÊTE SORTIE DU JOURNAL.
struct QuestHistoryView {
  std::uint32_t quest_id = 0;
  std::string_view title;
  SkinImage icon;
  // « 2026/10/06 16:40 », déjà composé.
  std::string_view left_at;
  // Comment elle est sortie — « Achevée », « Abandonnée »… —, déjà traduit ;
  // vide quand on ne le sait pas.
  std::string_view ending;
  // L'étape qui l'a remplacée, et son titre : la ligne en fait un lien. Zéro :
  // aucune.
  std::uint32_t next_quest_id = 0;
  std::string_view next_title;
};

// ── LE PARCOURS D'UNE AFFICHE ───────────────────────────────────────────────
//
// Les quêtes d'un contenu en LIGNES, comme un plan de métro : chaque ligne est
// une suite d'arrêts, chaque arrêt une ou plusieurs étapes à faire dans l'ordre
// qu'on veut. `app` a déjà jugé l'état de chaque étape.

enum class QuestStepLook : std::uint8_t {
  kDone,
  kInProgress,
  // On peut la commencer.
  kOpen,
  kLocked,
};

// UNE FICHE DE L'ATLAS qu'une étape recommandée traverse : l'ouvrir sur la
// quête de l'étape qu'elle compte.
struct QuestAtlasLinkView {
  std::uint32_t first_quest_id = 0;
  std::uint32_t step_quest_id = 0;
  // Le titre de la fiche ; vide : le catalogue ne le connaît pas.
  std::string_view title;
};

struct QuestChainStepView {
  std::string_view key;
  std::string_view title;
  // « 13.1 » ; vide : non dit.
  std::string_view episode;
  // Ce qu'on y fait, balisage du jeu compris.
  std::span<const std::string> hint;
  std::optional<QuestNpcView> npc;
  // EN COURS : les autres PNJ qui la font aussi avancer à ce point.
  std::span<const QuestNpcView> other_npcs;
  // EN COURS, les scripts du serveur ne nomment aucun PNJ à ce point : la
  // carte le dit plutôt que d'en montrer un faux.
  bool npc_unknown = false;
  // EN COURS : la quête où l'on en est, et son rang parmi les quêtes de
  // l'étape, à partir de 1 ; zéro : on ne le sait pas.
  std::string_view current_title;
  std::string_view current_summary;
  std::size_t current_rank = 0;
  std::size_t quest_count = 0;
  // POUR LE STAFF : la variable qui suit l'étape, la valeur que le serveur a
  // dite, et sa plage ; vide : aucune variable.
  std::string_view variable;
  std::optional<std::int32_t> variable_value;
  std::int32_t started_at = 0;
  std::int32_t done_at = 0;
  QuestStepLook look = QuestStepLook::kLocked;
  // D'où l'on sait qu'elle est achevée, déjà traduit ; vide : de ses quêtes, ou
  // elle ne l'est pas.
  std::string_view proof;
  // Le joueur l'a marquée achevée lui-même ; et il peut poser ou ôter cette
  // marque (ni en cours, ni prouvée par ses quêtes).
  bool marked = false;
  bool markable = false;
  // Les étapes qu'elle demande, par rang dans `QuestChainView::steps`, combien
  // en sont achevées et combien il en faut.
  std::span<const std::size_t> after;
  std::size_t after_done = 0;
  std::size_t after_needed = 0;
  // Celles qu'il suffit d'avoir commencées, et combien le sont.
  std::span<const std::size_t> after_started;
  std::size_t started_done = 0;
  // Le niveau de base qu'elle demande, zéro : aucun ; et s'il manque.
  int base_level = 0;
  bool level_short = false;
  // Une annexe : le jeu ne la demande pas pour continuer, et elle ne compte dans
  // aucune avancée.
  bool side = false;
  // La quête qu'elle a au journal : le lien l'y ouvre. Zéro : aucune.
  std::uint32_t journal_quest_id = 0;
  // Les fiches de l'atlas qui comptent ses quêtes, celle où l'on en est
  // d'abord ; vide : aucune.
  std::span<const QuestAtlasLinkView> atlas;
  // Le panneau de suivi la montre.
  bool tracked = false;
  // L'affiche qui la porte, quand ce parcours l'emprunte : elle n'est sur
  // aucune de ses lignes, et un clic mène à cette affiche. Zéro : la sienne.
  std::uint32_t home_entry_id = 0;
};

struct QuestChainLineView {
  std::string_view title;
  // 0xRRGGBB, choisi pour du papier blanc.
  std::uint32_t color_rgb = 0;
  // Les arrêts : chacun un morceau de `steps`.
  std::span<const std::span<const std::size_t>> stops;
  // Les étapes d'AUTRES lignes que son premier arrêt demande : d'où elle part.
  std::span<const std::size_t> departs_from;
  // Combien de ses étapes sont achevées, sur combien, annexes exclues.
  std::size_t done = 0;
  std::size_t total = 0;
};

struct QuestChainView {
  std::string_view title;
  std::span<const QuestChainStepView> steps;
  std::span<const QuestChainLineView> lines;
  // La ligne de chaque étape, au rang de `steps`.
  std::span<const std::size_t> line_of_step;
  // Les étapes à proposer, la meilleure d'abord : en cours, puis ouvertes.
  std::span<const std::size_t> suggestions;
  // POUR LE STAFF : chaque variable d'épisode que le parcours lit, avec la
  // valeur que le serveur a dite — « ep14_2_mylord = 24 », ou « ? ».
  std::span<const std::string> variables;
  // Ses étapes achevées, sur combien ; ni les étapes empruntées ni les annexes
  // n'y comptent.
  std::size_t done = 0;
  std::size_t total = 0;
};

// L'AVANCÉE D'UN PARCOURS, telle que la liste des affiches la montre, sans le
// reste de sa vue.
struct QuestChainTally {
  // Ses étapes achevées, sur combien ; ni les étapes empruntées ni les annexes
  // n'y comptent.
  std::size_t done = 0;
  std::size_t total = 0;
  // Une de ses étapes qui comptent est en cours.
  bool started = false;
};

// UNE AFFICHE RECOMMANDÉE : elle invite à commencer un contenu, et n'est pas
// une quête — ni cadenas, ni suivi, ni échéance.
struct QuestRecommendedView {
  std::uint32_t entry_id = 0;
  std::string_view title;
  std::string_view summary;
  SkinImage icon;
  std::string_view icon_label;
  // L'illustration du détail ; inutilisable : il n'en montre pas.
  SkinImage image;
  // Jamais ouverte par ce personnage.
  bool fresh = false;
  // Le PNJ de départ.
  std::optional<QuestNpcView> npc;
  // Les blocs de texte, balisage du jeu compris ; un bloc peut tenir plusieurs
  // lignes.
  std::span<const std::string> blocks;
  // Son parcours ; nullptr : elle n'en a pas, ou elle n'est pas choisie.
  const QuestChainView* chain = nullptr;
  // L'avancée de son parcours, pour la liste ; vide : elle n'en a pas.
  std::optional<QuestChainTally> tally;
};

// ── L'ATLAS ─────────────────────────────────────────────────────────────────
//
// Les quêtes que le serveur sert, rangées par région, et où le personnage en
// est de chacune. `app` a déjà jugé cet état.

enum class QuestAtlasLook : std::uint8_t {
  kToDo,
  // Une de ses étapes est au journal.
  kInProgress,
  // Une de ses étapes est achevée, ou le joueur l'a marquée faite, et aucune
  // n'est au journal.
  kDone,
};

// LE FILTRE D'ÉTAT DE L'ATLAS. ⚠ LES VALEURS SONT GRAVÉES dans
// `savedata\quetes.yml`.
enum class QuestAtlasFilter : std::uint8_t {
  kAll = 0,
  kToDo = 1,
  kInProgress = 2,
  kDone = 3,
};
inline constexpr std::size_t kQuestAtlasFilterCount = 4;

// UNE CHASSE D'UNE ÉTAPE : quel monstre, combien.
struct QuestAtlasHuntView {
  std::uint32_t mob_id = 0;
  std::string_view mob_name;
  std::uint32_t count = 0;
};

// UNE ÉTAPE D'UNE QUÊTE DE L'ATLAS, dans la liste de son détail.
struct QuestAtlasStepView {
  std::uint32_t quest_id = 0;
  std::string_view title;
  // Achevée, au journal, ou à faire.
  QuestAtlasLook look = QuestAtlasLook::kToDo;
  // Une fin d'embranchement que le joueur n'a pas prise : elle ne sera pas
  // posée, et ne compte pas parmi les étapes de la quête.
  bool bypassed = false;
};

struct QuestAtlasRowView {
  // Sa première étape : la clé de la ligne, et celle de son lien dans le chat.
  std::uint32_t entry_id = 0;
  std::string_view title;
  // La seconde ligne : le PNJ et sa carte, déjà composés.
  std::string_view place;
  SkinImage icon;
  std::string_view icon_label;
  QuestAtlasLook look = QuestAtlasLook::kToDo;
  // Faite parce que le joueur l'a marquée lui-même, le serveur n'en sachant
  // rien ; et il peut poser ou ôter cette marque (ni au journal, ni prouvée).
  bool marked = false;
  bool markable = false;
  // Ses étapes, et combien sont achevées.
  std::size_t steps = 0;
  std::size_t steps_done = 0;

  // ── LE DÉTAIL ─────────────────────────────────────────────────────────────
  // Le PNJ qui donne la quête : celui de sa première étape.
  std::optional<QuestNpcView> npc;
  // Toutes ses étapes, dans l'ordre.
  std::span<const QuestAtlasStepView> step_list;
  // L'ÉTAPE QUE LE DÉTAIL MONTRE : celle que le joueur a choisie, à défaut
  // celle au journal, à défaut la première. `step` porte ce que le catalogue
  // en sait, comme au journal (titre, résumé, description, PNJ, lieu,
  // récompenses) ; `step_giver` est le PNJ qui la pose, d'après les scripts du
  // serveur ; `hunts`, ses chasses.
  std::uint32_t shown_step = 0;
  const QuestRowView* step = nullptr;
  std::optional<QuestNpcView> step_giver;
  std::span<const QuestAtlasHuntView> hunts;
  // L'étape qu'elle a au journal : « Voir au journal » l'y ouvre. Zéro : aucune.
  std::uint32_t journal_quest_id = 0;
  // Sa page sur iRO Wiki, que le bouton du détail ouvre ; vide : pas de bouton.
  std::string_view wiki_address;
  // L'adresse mène à la page de son épisode, faute d'une page à elle.
  bool wiki_whole_episode = false;
};

// UNE RÉGION, sous son en-tête : une ville, un camp, les instances.
struct QuestAtlasGroupView {
  std::string_view key;
  std::string_view label;
  std::span<const QuestAtlasRowView> rows;
};

// UNE ÉTAPE RECOMMANDÉE EN COURS, en tête de l'onglet « En cours » : le serveur
// efface les quêtes de bien des étapes à mesure, et le journal ne la montre pas.
struct QuestJourneyView {
  std::uint32_t entry_id = 0;
  std::string_view step_key;
  std::string_view title;
  // Le titre de son affiche : « Épisode 14.2 : Eclage ».
  std::string_view poster;
  // « Quête 15 sur 37 : Avant's back » ; vide : on ne sait pas où l'on en est.
  std::string_view progress;
  bool tracked = false;
};

struct QuestWindowView {
  // L'onglet pour lequel cette vue a été composée. ⚠ C'EST LUI QUI CHOISIT CE
  // QUE LE CORPS MONTRE, pas l'état : un clic sur un onglet change l'état avant
  // le dessin, et la vue de l'ancien onglet se peindrait sous le nouveau.
  QuestTab tab = QuestTab::kActive;
  // « En cours » : les étapes recommandées en cours, avant les quêtes.
  std::span<const QuestJourneyView> journeys;
  std::span<const QuestGroupView> groups;
  std::span<const QuestHistoryView> history;
  std::span<const QuestRecommendedView> recommended;
  // Les régions de l'atlas, déjà filtrées par la recherche, la catégorie et
  // l'état.
  std::span<const QuestAtlasGroupView> atlas_groups;
  std::span<const QuestCategoryView> categories;
  // Le compte de chaque onglet, pour son libellé.
  std::array<std::size_t, kQuestTabCount> tab_counts{};
  // La quête choisie, si elle est encore dans le journal (ou dans l'historique,
  // sans détail de jeu : seuls titre et description).
  const QuestRowView* selected = nullptr;
  // L'affiche choisie, dans l'onglet des recommandations.
  const QuestRecommendedView* selected_recommended = nullptr;
  // La quête choisie dans l'atlas, même cachée par un filtre.
  const QuestAtlasRowView* selected_atlas = nullptr;
  // L'atlas manque : l'onglet le dit. ⚠ DÉJÀ TRADUIT.
  std::string_view atlas_problem;
  // Le catalogue manque : la fenêtre le dit au lieu de montrer des ids nus.
  // ⚠ LE TEXTE EST DÉJÀ TRADUIT.
  std::string_view catalog_problem;
  // Le panneau de suivi se montre (la case du pied de fenêtre).
  bool tracker_shown = false;
  // Le compte a les outils du staff : « S'y téléporter » suit « Y aller », et
  // « Modifier » ouvre la retouche de la quête.
  bool staff_tools = false;
  // Ce que le menu d'un objet ou d'un monstre sait d'avance : vote shop, album,
  // balises du staff.
  ItemLinkFacts link_facts;
};

// LE MENU D'UN LIEU DE LA DESCRIPTION, celui de tout lien de lieu : ce que la
// fenêtre en garde d'une image à l'autre.
struct QuestPlaceMenu {
  // Un clic droit l'a demandé ; il s'ouvre à l'image où la fenêtre le dessine.
  bool armed = false;
  RichPlace place;
  // La tête du menu : le texte du lien.
  std::string label;
};

// UN GESTE DU MENU D'UN LIEU, autre que « Y aller » (qui rend `guide_to`).
struct QuestPlaceGesture {
  ChatLinkGesture gesture = ChatLinkGesture::kNothing;
  RichPlace place;
};

// CE QU'UN MAJ+CLIC A DÉSIGNÉ DANS LE JOURNAL : une quête, une affiche, ou
// l'étape de son parcours. `app` en fait un lien dans le chat.
struct QuestShareAsk {
  // La quête ; zéro pour une affiche.
  std::uint32_t quest_id = 0;
  // L'affiche ; zéro pour une quête.
  std::uint32_t entry_id = 0;
  // L'étape de l'affiche ; vide : l'affiche entière.
  std::string step_key;
};

// LE MENU DU CLIC DROIT d'une ligne de quête, d'une affiche ou d'une étape :
// ouvrir, lier dans le chat, suivre, y aller.
struct QuestRowMenu {
  // Un clic droit l'a demandé ; il s'ouvre à l'image où la fenêtre le dessine.
  bool armed = false;
  // Ce qu'il désigne : ce qu'un Maj+clic aurait désigné.
  QuestShareAsk target;
  // La tête du menu : le titre.
  std::string label;
  // Le PNJ où guider ; rien : pas de « Y aller ».
  std::optional<RichPlace> place;
  // Une quête du journal : elle se suit à l'écran, et l'est ou non.
  bool trackable = false;
  bool tracked = false;
};

struct QuestWindowState {
  bool open = false;
  QuestTab tab = QuestTab::kActive;
  // La clé du filtre de catégorie ; « all » par défaut.
  std::string category = "all";
  std::array<char, kQuestSearchBytes> search{};
  QuestSort sort = QuestSort::kRecent;
  bool group_by_category = true;
  // Les clés de groupe repliés.
  std::vector<std::string> folded_groups;
  // La quête choisie ; zéro : aucune.
  std::uint32_t selected = 0;
  // L'affiche recommandée choisie ; zéro : aucune. Ses clés ne sont pas des
  // quêtes, d'où une sélection à part.
  std::uint32_t selected_recommended = 0;
  // L'étape dépliée du parcours de l'affiche choisie ; vide : aucune.
  std::string chain_step_open;
  // L'ATLAS : la quête choisie (sa première étape ; zéro : aucune), le filtre
  // d'état, et les régions DÉPLIÉES — repliées par défaut, sinon des milliers
  // de lignes s'ouvriraient d'un coup. Une recherche les déplie toutes.
  std::uint32_t selected_atlas = 0;
  // L'étape choisie dans le détail de l'atlas ; zéro, ou une étape d'une autre
  // quête : celle au journal, à défaut la première.
  std::uint32_t selected_atlas_step = 0;
  QuestAtlasFilter atlas_filter = QuestAtlasFilter::kAll;
  // « SUR CETTE CARTE » : l'atlas ne garde que les quêtes dont le PNJ à voir
  // est sur la carte où se tient le joueur, toutes régions dépliées. ⚠ NE SE
  // RETIENT PAS d'une partie à l'autre : la carte aura changé.
  bool atlas_here = false;
  std::vector<std::string> unfolded_regions;
  // L'étape que la souris survolait à l'image précédente : ce qu'elle demande
  // et ce qu'elle ouvre s'éclairent. Vide : aucune.
  std::string chain_step_hovered;
  // Amener la sélection en vue à l'image suivante (posé par `app` quand le
  // suivi ou un lien ouvre la fenêtre sur une quête).
  bool scroll_to_selected = false;
  // Amener l'étape dépliée en vue à l'image suivante (posé par `app` quand un
  // lien de quête désigne une étape).
  bool scroll_to_chain_step = false;
  // Hisser la fenêtre au premier plan à l'image suivante.
  bool raise = false;
  // LE BOUTON « SIGNALER UN BUG » de sa barre de titre, posé par `app` depuis
  // les réglages.
  bool bug_report = false;
  // Le menu du lien d'une récompense.
  ItemLinkMenu reward_menu;
  // Le menu d'un lieu de la description.
  QuestPlaceMenu place_menu;
  // Le menu d'une ligne, d'une affiche ou d'une étape.
  QuestRowMenu row_menu;
};

// LA MARQUE D'UNE ÉTAPE DE PARCOURS : « je l'ai déjà faite », posée ou ôtée.
struct QuestChainMark {
  std::uint32_t entry_id = 0;
  std::string step_key;
  bool marked = false;
};

// UNE ÉTAPE DE PARCOURS À MONTRER, par son affiche et sa clé.
struct QuestChainStepAsk {
  std::uint32_t entry_id = 0;
  std::string step_key;
};

// LA MARQUE D'UNE QUÊTE DE L'ATLAS : « je l'ai déjà faite », posée ou ôtée.
struct QuestAtlasMark {
  std::uint32_t entry_id = 0;
  bool marked = false;
};

struct QuestWindowAction {
  // Le joueur vient de choisir cette quête (elle n'est plus « nouvelle »).
  std::optional<std::uint32_t> selected;
  // Le joueur vient d'ouvrir cette affiche recommandée.
  std::optional<std::uint32_t> read_recommended;
  // Suspendre (faux) ou reprendre (vrai) : le cadenas.
  std::optional<std::uint32_t> toggle_active;
  // Suivre ou ne plus suivre à l'écran : la case.
  std::optional<std::uint32_t> toggle_tracked;
  // Guider vers ce lieu : le PNJ, ou un lien <NAVI> de la description.
  std::optional<RichPlace> guide_to;
  // Le `@warp` du staff jusqu'au PNJ de la quête.
  std::optional<RichPlace> warp_to;
  // « Modifier », au staff : la retouche de cette quête.
  std::optional<std::uint32_t> edit_quest;
  // Le menu d'un lieu de la description : la navigation, ce qu'il y a là-bas,
  // le nom de la carte, le relais, le `@warp` du staff.
  std::optional<QuestPlaceGesture> place_gesture;
  // Ouvrir la fiche de ce monstre.
  std::uint32_t open_monster = 0;
  // Un geste sur une récompense — description, lien, menu —, ou son survol.
  ChatLinkAsk item;
  // Un lien d'adresse de la description, tel quel : `app` décide.
  std::string followed_address;
  // Oublier cette quête de l'historique.
  std::optional<std::uint32_t> forget;
  // Montrer cette quête : le lien vers l'étape suivante d'une ligne d'historique,
  // ou celui d'une étape de parcours en cours.
  std::optional<std::uint32_t> open_quest;
  // Montrer cette étape des recommandées : celle qui porte la quête choisie.
  std::optional<QuestChainStepAsk> open_chain_step;
  // Montrer cette quête de l'atlas, par sa première étape : celle qui compte la
  // quête choisie. Zéro : rien.
  std::uint32_t open_atlas = 0;
  // L'étape qu'y montrer ; zéro : celle au journal, à défaut la première.
  std::uint32_t open_atlas_step = 0;
  // Une étape de parcours marquée ou démarquée par le joueur.
  std::optional<QuestChainMark> chain_mark;
  // Une étape de parcours suivie (`marked`) ou plus suivie dans le panneau.
  std::optional<QuestChainMark> chain_track;
  // Une quête de l'atlas marquée ou démarquée par le joueur.
  std::optional<QuestAtlasMark> atlas_mark;
  // Un Maj+clic sur une ligne, une affiche ou une étape : son lien dans le chat.
  std::optional<QuestShareAsk> share;
  // Tout l'historique.
  bool forget_all = false;
  // La case « Montrer le suivi » a changé.
  std::optional<bool> show_tracker;
  // La puce de la barre de titre : la page des réglages du journal et du suivi.
  bool open_settings = false;
  // Le joueur a demandé le rapport de bug depuis la barre de titre.
  bool report_bug = false;
};

[[nodiscard]] QuestWindowAction DrawQuestWindow(QuestWindowState& state,
                                                const QuestWindowView& view, const QuestArt& art,
                                                const SkinArt& skin);

}  // namespace ro::ui
