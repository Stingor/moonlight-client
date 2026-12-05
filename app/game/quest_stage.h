#pragma once

// LES QUÊTES, DANS LA BOUCLE DE LA PARTIE : le journal que le serveur pousse,
// la fenêtre qui le montre, ce que le joueur suit à l'écran, les lignes de
// conversation des nouvelles, et ce que le client retient que le serveur ne
// sait pas (suivi, nouveautés, historique).
//
// Le journal vit dans `sim::QuestLog` ; les textes viennent de
// `data\yaml_files\quests.yml` ; suspendre ou reprendre passe par un verbe de
// `net`, et l'état ne change qu'à la réponse du serveur.

#include <algorithm>
#include <array>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "ro/net/connection.h"
#include "ro/net/world_update.h"
#include "ro/render/game_images.h"
#include "ro/sim/quest_log.h"
#include "ro/sim/world_fwd.h"
#include "ro/ui/chat_link.h"
#include "ro/ui/quest_editor_window.h"
#include "ro/ui/quest_window.h"
#include "ro/ui/rich_text.h"
#include "ro/ui/tracker_panel.h"

#include "chat/chat_quest_link.h"
#include "game/bug_report_context.h"
#include "game/trade_items.h"
#include "quest/quest_atlas.h"
#include "quest/quest_catalog.h"
#include "quest/quest_chain_view.h"
#include "quest/quest_delta.h"
#include "quest/quest_journey_follow.h"
#include "quest/quest_link.h"
#include "quest/quest_memory.h"
#include "quest/quest_standing_ask.h"
#include "quest/recommended_catalog.h"
#include "quest/tracker_memory.h"

namespace moonclient {

// L'ÉCLAT D'UNE QUÊTE QUI AVANCE dans le panneau de suivi, en millisecondes.
inline constexpr std::uint32_t kQuestFlashMs = 1500;

// Où en est un éclat qui s'éteint à `until_ms`, de 1 à 0.
[[nodiscard]] inline float QuestFlashShare(std::uint32_t until_ms, std::uint32_t now_ms) {
  const auto left_ms = static_cast<std::int32_t>(until_ms - now_ms);
  return std::clamp(static_cast<float>(left_ms) / static_cast<float>(kQuestFlashMs), 0.0F, 1.0F);
}

// La couleur des nouvelles des quêtes dans la conversation : le jaune du
// client, dans le canal d'information des quêtes.
inline constexpr std::uint32_t kQuestChatColor = 0xFFFF00;

// LES PIÈCES DES QUÊTES, telles que `UiStage::Windows` les porte.
struct QuestWindows {
  ro::ui::QuestWindowState window;
  const ro::ui::QuestWindowView* view = nullptr;
  const ro::ui::QuestArt* art = nullptr;
  ro::ui::QuestWindowAction answer;
  // L'icône du menu s'allume : une quête vient d'arriver, et la fenêtre ne
  // s'est pas rouverte depuis.
  bool news_lit = false;
  // Le compte a les outils du staff, relu à chaque image.
  bool staff_tools = false;
  // Ce que le menu d'un objet ou d'un monstre sait d'avance, relu de même.
  ro::ui::ItemLinkFacts link_facts;
  // LA RETOUCHE D'UNE QUÊTE, au staff : sa fenêtre, ce qu'elle montre — nul
  // quand elle est fermée —, et ce qu'elle a rendu.
  ro::ui::QuestEditorState editor;
  const ro::ui::QuestEditorView* editor_view = nullptr;
  ro::ui::QuestEditorAnswer editor_answer;
};

// LE PANNEAU DE SUIVI, commun aux quêtes et aux succès : deux panneaux au
// plus, leurs sections composées à chaque image, et ce qu'ils ont rendu.
struct TrackerWindows {
  std::array<ro::ui::TrackerPanelState, kTrackerPanelCount> panels;
  std::array<std::span<const ro::ui::TrackerSection>, kTrackerPanelCount> sections;
  std::array<ro::ui::TrackerPanelAction, kTrackerPanelCount> answers;
  ro::ui::TrackerLook look;
  // Le joueur veut le suivi à l'écran (la case « Montrer le suivi »).
  bool shown = true;
  // CE QUE LES FENÊTRES DEMANDENT AU SUIVI, consommé par son étage : la case,
  // et les réglages pris sous la puce des succès ou dans les options.
  std::optional<bool> shown_asked;
  std::optional<ro::ui::TrackerSettingsAnswer> settings_asked;
};

class QuestStage {
 public:
  // Le catalogue — nul quand `data\yaml_files\quests.yml` manque ou ne se lit
  // pas, `catalog_problem` dit alors pourquoi —, les items et leurs icônes, les
  // images de l'installation.
  // Les recommandations — nulles quand leur fichier manque : l'onglet est vide.
  void See(const QuestCatalog* catalog, std::string catalog_problem,
           const RecommendedCatalog* recommended, const ro::vfs::ItemTable* items,
           ro::render::ItemIcons* icons, const ro::vfs::ItemWords* words,
           ro::render::GameImages* images) noexcept;

  // L'ATLAS — nul quand `data\yaml_files\quest_atlas.yml` manque ou ne se lit
  // pas, `problem` dit alors pourquoi : l'onglet le montre.
  void SeeAtlas(const QuestAtlas* atlas, std::string problem) noexcept {
    atlas_ = atlas;
    atlas_problem_ = std::move(problem);
  }

  // Où se trouve l'installation : la mémoire vit sous son `savedata\`.
  void SeeSaveRoot(std::filesystem::path client_root) { client_root_ = std::move(client_root); }

  // Une partie commence : le journal repart vide. ⚠ LE SERVEUR NE REDIT LA
  // LISTE QU'À L'ENTRÉE SUR LE SERVEUR DE CARTE, et jamais quand elle est vide.
  void StartSession();

  // Une trame reçue : le journal suit, et la conversation dit les nouvelles.
  [[nodiscard]] ro::net::FrameOutcome ApplyFrame(const ro::net::Frame& frame, QuestWindows& windows,
                                                 ro::sim::World& world, std::uint32_t now_ms);

  // L'ICÔNE DU MENU ET SA TOUCHE : ouvrir ou refermer. Joué à l'image suivante.
  void Toggle() noexcept { toggle_asked_ = true; }

  // L'IMAGE : ce que la fenêtre et le panneau ont rendu, puis les vues de la
  // prochaine. `now_unix_s` est l'heure du mur, celle des échéances.
  void Advance(QuestWindows& windows, TrackerWindows& tracker, ro::net::Connection& link,
               ro::sim::World& world, std::int64_t now_unix_s, std::uint32_t now_ms);

  // CE QUE LA FENÊTRE OU LE PANNEAU DEMANDE AILLEURS — une fois chacun.
  [[nodiscard]] std::optional<ro::ui::RichPlace> TakeGuide() noexcept;
  // Le `@warp` du staff jusqu'au PNJ d'une quête.
  [[nodiscard]] std::optional<ro::ui::RichPlace> TakeWarp() noexcept;
  // Un geste du menu d'un lieu de la description.
  [[nodiscard]] std::optional<ro::ui::QuestPlaceGesture> TakePlaceGesture() noexcept;
  [[nodiscard]] std::uint32_t TakeMonster() noexcept;
  // La puce du journal : la page « Quêtes et suivi » des options.
  [[nodiscard]] bool TakeSettings() noexcept;
  [[nodiscard]] ro::ui::ChatLinkAsk TakeItemGesture() noexcept;
  [[nodiscard]] std::string TakeAddress() noexcept;
  [[nodiscard]] std::optional<BugReportContext> TakeBugReport() noexcept;

  // LE SUIVI : les entrées des quêtes suivies, composées par `Advance`.
  [[nodiscard]] std::span<const ro::ui::TrackerEntry> tracker_entries() const noexcept {
    return tracker_entries_;
  }
  [[nodiscard]] std::string_view tracker_more() const noexcept { return tracker_more_; }
  // Toutes les quêtes suivies et actives, montrées ou non.
  [[nodiscard]] std::size_t tracker_total() const noexcept { return tracker_total_; }
  // Une action du panneau sur une quête.
  void FollowTracker(QuestWindows& windows, const ro::ui::TrackerPanelAction& asked);
  // OÙ MÈNE CE QUE LE PANNEAU MONTRE, pour la minimap : le lieu ou le PNJ de
  // chaque quête suivie, les PNJ de chaque étape suivie, quelle qu'en soit la
  // carte. Composé par `Advance`.
  struct TrackedPlace {
    std::string map_name;
    int cell_x = 0;
    int cell_y = 0;
    // Ce qu'on y fait : le titre de la quête ou de l'étape, puis son PNJ.
    std::string label;
  };
  [[nodiscard]] std::span<const TrackedPlace> tracked_places() const noexcept {
    return tracked_places_;
  }

  [[nodiscard]] const ro::sim::QuestLog& log() const noexcept { return log_; }

  // LA QUÊTE CHOISIE DANS LE JOURNAL, pour « Poser sur la quête choisie » :
  // zéro quand aucune ne l'est.
  struct ChosenQuest {
    std::uint32_t quest_id = 0;
    std::string title;
  };
  [[nodiscard]] ChosenQuest Chosen(const QuestWindows& windows) const;
  // LE STAFF POSE CE PNJ SUR LA QUÊTE : le delta du disque le retient, et le
  // journal le montre aussitôt. Faux si l'écriture a échoué.
  bool PoseNpc(std::uint32_t quest_id, const QuestNpcPlace& place);
  // LE STAFF ASSIGNE CE LIEU À LA QUÊTE, de même.
  bool PosePlace(std::uint32_t quest_id, const QuestPlace& place);

  // ── LES LIENS DE QUÊTE (`quest/quest_link.h`) ───────────────────────────
  // Ce que ce joueur connaît, qui nomme un lien et décide qu'il en est un.
  [[nodiscard]] QuestLinkBook link_book() const noexcept {
    return QuestLinkBook{.quests = catalog_, .recommended = recommended_};
  }
  // LE JOURNAL OUVERT SUR CE QUE LA CLÉ DÉSIGNE : l'affiche et son étape
  // dépliée, ou la quête. Une quête absente du journal et de l'historique mène
  // à l'étape de parcours qui la compte, s'il y en a une. Faux : rien à montrer.
  bool OpenLink(QuestWindows& windows, const QuestLinkKey& key);
  // LE GESTE D'UN LIEN, d'où qu'il vienne : le clic ouvre, le Maj+clic rend le
  // lien à reposer dans la saisie. Rien pour une clé que ce joueur ignore.
  [[nodiscard]] std::optional<PendingChatLink> FollowLink(QuestWindows& windows,
                                                          std::string_view key,
                                                          ro::ui::ChatLinkGesture gesture);
  // Le chemin de la clé dans le journal, pour l'infobulle ; rien si inconnue.
  [[nodiscard]] std::optional<std::string> LinkTip(std::string_view key) const;
  // Ce que le journal a désigné d'un Maj+clic, pour un lien dans le chat.
  [[nodiscard]] std::optional<QuestLinkKey> TakeShare() noexcept;

 private:
  void OpenOnRecommended(QuestWindows& windows, std::uint32_t entry_id, std::string_view step_key);
  void OpenOnAtlas(QuestWindows& windows, std::uint32_t first_quest_id,
                   std::uint32_t step_quest_id = 0);
  void Restore(QuestWindows& windows, const ro::sim::World& world, std::int64_t now_unix_s);
  void Remember(const QuestWindows& windows);
  [[nodiscard]] RememberedQuests& Kept();
  void Follow(QuestWindows& windows, TrackerWindows& tracker, ro::net::Connection& link,
              std::int64_t now_unix_s);
  void OpenOn(QuestWindows& windows, std::uint32_t quest_id);
  // La même, ou sa ligne d'historique si elle a quitté le journal ; rien si elle
  // n'est ni l'un ni l'autre.
  void OpenOnAnywhere(QuestWindows& windows, std::uint32_t quest_id);
  void Track(std::uint32_t quest_id, bool tracked);
  [[nodiscard]] bool Tracked(std::uint32_t quest_id) const;
  void NoteArrival(std::uint32_t quest_id, std::int64_t now_unix_s, bool auto_track);
  void NoteDeparture(std::uint32_t quest_id, std::int64_t now_unix_s,
                     std::optional<ro::sim::QuestEnding> ending);
  // La ligne de conversation d'une quête qui sort du journal, selon la raison
  // que le serveur a dite ; sans raison, celle du client d'origine.
  [[nodiscard]] std::string DepartureLine(std::uint32_t quest_id,
                                          const std::optional<ro::sim::QuestEnding>& ending) const;
  void PruneToJournal();
  void SayProgress(const ro::sim::QuestRecord& quest, std::size_t hunt_rank, ro::sim::World& world,
                   std::uint32_t now_ms) const;
  void SayReadyWaits(QuestWindows& windows, ro::sim::World& world, std::int64_t now_unix_s,
                     std::uint32_t now_ms);
  [[nodiscard]] ro::ui::QuestTab TabOf(const ro::sim::QuestRecord& quest) const;
  [[nodiscard]] std::string TitleOf(std::uint32_t quest_id) const;
  // Le titre que le catalogue donne, VIDE s'il n'en donne pas : les lignes du
  // client d'origine n'ont pas de nom de repli.
  [[nodiscard]] std::string CatalogTitle(std::uint32_t quest_id) const;
  // Le PNJ de la quête : celui que le staff a posé, sinon celui du catalogue.
  [[nodiscard]] std::optional<QuestNpc> NpcOf(std::uint32_t quest_id, const QuestInfo* info) const;
  // Le lieu de la quête : celui que le staff a assigné, sinon celui du catalogue.
  [[nodiscard]] std::optional<QuestPlace> PlaceOf(std::uint32_t quest_id,
                                                  const QuestInfo* info) const;
  // Où « Y aller » mène depuis le suivi : le lieu, sinon le PNJ.
  [[nodiscard]] std::optional<ro::ui::RichPlace> GuideOf(std::uint32_t quest_id,
                                                         const QuestInfo* info) const;
  // ── LA RETOUCHE D'UNE QUÊTE, au staff : `quest_edit.cpp` ─────────────────
  // Les textes du catalogue, et ceux que le journal montre — retouches comprises.
  [[nodiscard]] QuestTexts CatalogTexts(std::uint32_t quest_id) const;
  [[nodiscard]] QuestTexts TextsOf(std::uint32_t quest_id) const;
  // Ce que la fenêtre a rendu, puis sa vue de l'image suivante.
  void FollowEditor(QuestWindows& windows);
  void ComposeEditor(QuestWindows& windows);
  void LoadArt();
  [[nodiscard]] ro::ui::SkinImage ImageAt(std::string_view leaf) const;
  [[nodiscard]] ro::ui::SkinImage IconOf(std::string_view icon_key) const;
  void ComposeWindow(const QuestWindows& windows, std::int64_t now_unix_s);
  // SANS QUÊTE CHOISIE, la première ligne de la liste l'est, comme sous un
  // clic : une étape franchie retire l'ancienne quête du journal, et le
  // détail ne doit pas retomber à vide.
  void ChooseFirstWhenNone(QuestWindows& windows);
  void ComposeRow(const ro::sim::QuestRecord* quest, const QuestHistoryEntry* left,
                  std::int64_t now_unix_s, ro::ui::QuestRowView& into);
  // CE QUE L'ON SAIT D'UNE QUÊTE hors de l'état de jeu : catalogue, retouches
  // du staff, atlas et recommandées. `fallback_title` sert quand le catalogue
  // ne la nomme pas ; vide : son numéro.
  void ComposeQuestFacts(std::uint32_t quest_id, std::string_view fallback_title,
                         ro::ui::QuestRowView& into);
  void ComposeRecommended(const ro::ui::QuestWindowState& state);
  void ComposeHistory(const ro::ui::QuestWindowState& state, std::int64_t now_unix_s);
  [[nodiscard]] ro::ui::QuestRecommendedView RecommendedRow(const RecommendedQuest& entry);
  // L'ATLAS (`quest_atlas_compose.cpp`) : ses régions filtrées, et le détail de
  // la quête choisie.
  void ComposeAtlas(const ro::ui::QuestWindowState& state);
  // CE QUE LE PERSONNAGE A FAIT : ses quêtes au journal et ses quêtes achevées,
  // rangées pour la recherche.
  struct AtlasFacts {
    std::vector<std::uint32_t> active;
    std::vector<std::uint32_t> finished;
    // Les étapes que le joueur a marquées faites lui-même.
    std::vector<std::uint32_t> marked;
    // Les fins d'un embranchement que le joueur n'a pas prises.
    std::vector<std::uint32_t> bypassed;
  };
  [[nodiscard]] AtlasFacts AtlasFactsNow() const;
  // CE QU'UNE LIGNE COMPOSE : son état seul (sa région est repliée), de quoi la
  // montrer, ou tout son détail (elle est choisie).
  enum class AtlasRowDepth : std::uint8_t { kCounted, kListed, kDetailed };
  // Le PNJ d'une quête de l'atlas, nommé et placé ; aucun sans PNJ.
  [[nodiscard]] std::optional<ro::ui::QuestNpcView> NpcViewOf(const AtlasGiver* giver);
  // `chosen_step` : l'étape que le détail montre, si elle en est une.
  void ComposeAtlasRow(const AtlasQuest& entry, const AtlasFacts& facts, AtlasRowDepth depth,
                       std::uint32_t chosen_step, ro::ui::QuestAtlasRowView& into);
  // LE PARCOURS DE L'AFFICHE CHOISIE, composé pour ce personnage ; nullptr si
  // elle n'en a pas.
  [[nodiscard]] const ro::ui::QuestChainView* ComposeChainOf(std::uint32_t entry_id);
  // CE QUE L'ON SAIT DU PERSONNAGE pour un parcours : les faits pointent dans
  // `active`, `finished` et `marks`, remplis ici. Les marques sont celles de
  // toutes les affiches : une clé d'étape n'en désigne qu'une dans le fichier,
  // et un parcours emprunte les étapes d'autres affiches.
  [[nodiscard]] QuestChainFacts ChainFacts(std::vector<std::uint32_t>& active,
                                           std::vector<std::uint32_t>& finished,
                                           std::vector<std::string>& marks) const;
  // OÙ CE JOUEUR EN EST de ce qu'un lien désigne, en une ligne déjà traduite.
  [[nodiscard]] std::string ReaderStanding(const QuestLinkTarget& target) const;
  // L'AVANCÉE DES PARCOURS (`quest_standing.cpp`) se redemande au serveur tant
  // qu'un parcours, l'atlas ou une étape suivie se montre, quand
  // `QuestStandingAsk` le dit.
  void AskStanding(const QuestWindows& windows, ro::net::Connection& link,
                   const ro::sim::World& world, std::uint32_t now_ms);
  [[nodiscard]] bool ChainShown(const QuestWindows& windows) const;
  void ComposeTracker(const ro::sim::World& world, const ro::ui::TrackerLook& look,
                      std::int64_t now_unix_s, std::uint32_t now_ms);
  // LES ÉTAPES RECOMMANDÉES EN COURS (`quest_journeys.cpp`) : leur liste en tête
  // de « En cours », leur compte, le suivi de celles que le joueur suit — au
  // plus `most` entrées —, et ses gestes sur elles. Le geste du panneau rend
  // vrai quand il visait une étape suivie.
  void ComposeJourneys(const ro::ui::QuestWindowState& state);
  void ComposeTrackedJourneys(std::size_t most, std::uint32_t now_ms);
  [[nodiscard]] bool FollowJourneyTracker(QuestWindows& windows,
                                          const ro::ui::TrackerPanelAction& asked);
  // LE GESTE DU JOUEUR : suivre, ou cesser de suivre — ce que le suivi d'office
  // respecte ensuite.
  void TrackJourney(std::uint32_t entry_id, std::string_view step_key, bool tracked);
  [[nodiscard]] bool JourneyTracked(std::uint32_t entry_id, std::string_view step_key) const;
  [[nodiscard]] bool JourneyUntracked(std::uint32_t entry_id, std::string_view step_key) const;
  // CE QUE L'AVANCÉE CHANGE AU SUIVI, chaque fois qu'elle bouge : une étape en
  // cours que le journal ne montre pas se suit d'office, une étape suivie qui
  // avance s'éclaire, et une étape suivie achevée passe la main à sa suite.
  void WatchJourneys(ro::sim::World& world, std::uint32_t now_ms);
  void FollowJourneyUnasked(std::uint32_t entry_id, std::string_view step_key,
                            std::uint32_t now_ms);
  void PassTrackedJourneysOn(const RecommendedQuest& poster, std::span<const QuestStepMark> marks,
                             const QuestJourneyNews& news, ro::sim::World& world,
                             std::uint32_t now_ms);
  void FlashJourney(std::uint32_t entry_id, std::string_view step_key, std::uint32_t now_ms);

  const QuestCatalog* catalog_ = nullptr;
  std::string catalog_problem_;
  const RecommendedCatalog* recommended_ = nullptr;
  const QuestAtlas* atlas_ = nullptr;
  std::string atlas_problem_;
  ro::render::GameImages* images_ = nullptr;
  TradeItems items_;
  bool art_loaded_ = false;
  // Voir `AchievementStage::art_generation_`.
  std::uint64_t art_generation_ = 0;
  ro::ui::QuestArt art_;

  ro::sim::QuestLog log_;
  std::filesystem::path client_root_;
  QuestMemory memory_;
  // Les retouches du staff — PNJ posés, textes —, relues du delta à chaque
  // partie et après chaque écriture.
  std::vector<QuestDeltaEntry> delta_;
  // La vue de la fenêtre de retouche, et ce qu'elle dit du dernier geste.
  ro::ui::QuestEditorView editor_view_;
  QuestTexts editor_start_;
  std::string editor_notice_;
  bool editor_notice_ok_ = true;
  // Le personnage dont la mémoire s'est posée ; vide tant qu'on ne le sait pas.
  std::string character_;
  // Les quêtes reçues avant que le personnage soit connu : leur arrivée se
  // note à la restauration.
  std::vector<std::uint32_t> arrived_early_;
  bool toggle_asked_ = false;
  // Le réglage du suivi, relu à chaque image : une quête reçue se suit-elle ?
  bool track_new_quests_ = true;
  // La liste entière est arrivée dans cette session.
  bool list_received_ = false;
  // Un personnage vu pour la première fois attend sa liste : ce qui arrive se
  // tient pour déjà vu.
  bool first_journal_pending_ = false;
  bool was_open_ = false;
  bool remember_asked_ = false;
  // L'ÉCLAT D'UNE QUÊTE QUI AVANCE : jusqu'à quand, en millisecondes du jeu.
  std::vector<std::pair<std::uint32_t, std::uint32_t>> flash_until_ms_;
  // LES ATTENTES VUES EN COURS : la conversation dit le moment où chacune
  // s'achève. Une attente déjà échue à l'arrivée ne s'annonce pas — l'onglet
  // la montre « prête ».
  std::vector<std::uint32_t> pending_waits_;

  std::optional<ro::ui::RichPlace> guide_;
  std::optional<ro::ui::RichPlace> warp_;
  std::optional<ro::ui::QuestPlaceGesture> place_gesture_;
  std::uint32_t monster_ = 0;
  bool settings_asked_ = false;
  ro::ui::ChatLinkAsk item_gesture_;
  std::string address_;
  std::optional<BugReportContext> bug_report_;
  std::optional<QuestLinkKey> share_;

  // ── L'AVANCÉE DES PARCOURS ───────────────────────────────────────────────
  // Les variables d'épisode que les parcours lisent, demandées au serveur.
  std::vector<std::string> standing_variables_;
  // Quand la redemander.
  QuestStandingAsk standing_ask_;
  // ── LE SUIVI DES ÉTAPES RECOMMANDÉES ─────────────────────────────────────
  // LE DERNIER RELEVÉ DE CHAQUE PARCOURS, par affiche, et ce dont il dépend :
  // il se refait quand cela bouge. ⚠ RIEN TANT QUE LE SERVEUR N'A PAS DIT
  // L'AVANCÉE de cette partie : jugé sur le journal seul, tout paraîtrait
  // commencer d'un coup à sa première réponse.
  struct JourneyStamp {
    std::uint64_t log_revision = 0;
    std::uint64_t marks_revision = 0;
    int base_level = 0;
    [[nodiscard]] bool operator==(const JourneyStamp&) const = default;
  };
  std::map<std::uint32_t, std::vector<QuestStepMark>> journey_marks_;
  std::optional<JourneyStamp> journey_stamp_;
  // LES QUÊTES QUE CES RELEVÉS SAVENT ACHEVÉES — toutes celles d'une étape
  // achevée —, rangées : l'atlas les tient pour faites, le serveur en ayant
  // souvent effacé la trace.
  std::vector<std::uint32_t> journey_done_quests_;
  // Monte à chaque étape que le joueur marque ou démarque.
  std::uint64_t chain_marks_revision_ = 0;
  // L'ÉCLAT D'UNE ÉTAPE SUIVIE qui avance ou qui prend la suite.
  struct JourneyFlash {
    std::uint32_t entry_id = 0;
    std::string step_key;
    std::uint32_t until_ms = 0;
  };
  std::vector<JourneyFlash> journey_flashes_;
  // Le niveau de base du personnage, relu à chaque image ; inconnu : zéro.
  int base_level_ = 0;
  // La carte où il se tient, relue de même ; vide tant qu'on ne la connaît pas.
  std::string map_name_;

  // ── CE QUI SE COMPOSE À CHAQUE IMAGE ─────────────────────────────────────
  // ⚠ LES VUES POINTENT DEDANS. Les textes et les listes d'une ligne vivent
  // dans des `deque`, dont un ajout ne déplace pas les éléments déjà là ; les
  // vecteurs que des spans désignent se remplissent EN ENTIER avant qu'on
  // prenne la première.
  std::vector<ro::ui::QuestCategoryView> categories_;
  std::deque<std::string> texts_;
  std::deque<std::vector<ro::ui::QuestHuntView>> hunt_lists_;
  std::deque<std::vector<ro::ui::QuestRewardView>> reward_lists_;
  std::deque<std::vector<std::string>> description_lists_;
  std::vector<ro::ui::QuestRowView> rows_;
  std::vector<ro::ui::QuestGroupView> groups_;
  std::vector<ro::ui::QuestHistoryView> history_;
  std::vector<ro::ui::QuestRecommendedView> recommended_rows_;
  ro::ui::QuestRecommendedView selected_recommended_;
  std::deque<std::vector<ro::ui::QuestAtlasHuntView>> atlas_hunt_lists_;
  std::deque<std::vector<ro::ui::QuestAtlasStepView>> atlas_step_lists_;
  // L'étape que montre le détail de l'atlas : une seule ligne est détaillée.
  ro::ui::QuestRowView atlas_step_row_;
  std::vector<ro::ui::QuestAtlasRowView> atlas_rows_;
  std::vector<ro::ui::QuestAtlasGroupView> atlas_groups_;
  ro::ui::QuestAtlasRowView selected_atlas_row_;
  // Le parcours de l'affiche choisie, et les faits d'où il se juge.
  QuestChainBuffers chain_;
  std::vector<std::uint32_t> chain_active_;
  std::vector<std::uint32_t> chain_finished_;
  std::vector<std::string> chain_marks_;
  // LES ÉTAPES RECOMMANDÉES EN COURS, pour « En cours ».
  std::vector<ro::ui::QuestJourneyView> journeys_;
  std::deque<std::string> journey_texts_;
  // LES ÉTAPES SUIVIES, dans l'ordre du panneau : le rang d'une étape fait sa
  // clé de suivi. Avec, pour chacune, où guider et la fiche de l'atlas.
  struct TrackedJourney {
    std::uint32_t entry_id = 0;
    std::string step_key;
    std::optional<ro::ui::RichPlace> place;
    std::uint32_t atlas_entry = 0;
    std::uint32_t atlas_step = 0;
  };
  std::vector<TrackedJourney> tracked_journeys_;
  QuestChainBuffers journey_chain_;
  ro::ui::QuestRowView selected_row_;
  ro::ui::QuestWindowView view_;
  std::deque<std::string> tracker_texts_;
  std::deque<std::vector<ro::ui::TrackerLine>> tracker_line_lists_;
  std::vector<ro::ui::TrackerEntry> tracker_entries_;
  std::vector<TrackedPlace> tracked_places_;
  std::string tracker_more_;
  std::size_t tracker_total_ = 0;
};

}  // namespace moonclient
