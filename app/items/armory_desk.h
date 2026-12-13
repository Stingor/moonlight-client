#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ro/net/armory.h"
#include "ro/net/connection.h"
#include "ro/net/world_update.h"
#include "ro/render/sprite_catalog.h"
#include "ro/sim/armory.h"
#include "ro/sim/world_fwd.h"
#include "ro/ui/armory_window.h"
#include "ro/ui/inventory_window.h"
#include "ro/vfs/item_link.h"

#include "items/armory_look_effects.h"
#include "items/armory_look_reveals.h"
#include "items/armory_look_studio.h"
#include "items/armory_look_tiers.h"
#include "items/armory_look_views.h"
#include "items/armory_look_vignettes.h"
#include "items/armory_mannequins.h"
#include "items/armory_piece_views.h"
#include "items/armory_place_deposits.h"
#include "items/armory_set_views.h"
#include "items/armory_wear_chain.h"
#include "items/armory_words.h"

namespace moonclient {

// L'ARMURERIE, VUE DE LA PARTIE.
//
// Elle possède l'état que le serveur lui envoie (`sim::Armory`), hors du monde,
// comme l'album de cartes : c'est un conteneur du COMPTE Moonlight, pas du
// personnage. Elle lui passe chaque trame, compose ce que la fenêtre montre,
// route ce que la fenêtre demande, et DIT chaque verdict.
//
// 🔴 UN PAQUET NE DÉSIGNE QUE CE QUE SON ÉMETTEUR PORTE : une place de son sac,
// le numéro local d'une pièce ou d'un set, une place de set. Rien d'autre ne
// part d'ici.
//
// ⚠ ELLE N'APPLIQUE RIEN D'AVANCE : une pièce ou un set change quand sa
// différence arrive, et la fenêtre grise le geste d'ici là. Une commande
// restée sans réponse au-delà de son délai de grâce voit son attente levée,
// et le joueur le lit.
class ArmoryDesk {
 public:
  // LE SERVEUR SERT-IL L'ARMURERIE ? Il l'annonce par sa règle : sans elle, la
  // fenêtre ne s'offre nulle part.
  [[nodiscard]] static bool Served(const ro::sim::World& world) noexcept;
  // LE REFUS QUI VAUT SANS ELLE : ses règles encore attendues, ou dites sans
  // l'armurerie.
  [[nodiscard]] static ArmoryLocalRefusal UnservedRefusal(const ro::sim::World& world) noexcept;
  // LE SERVEUR SERT-IL LA COLLECTION DE LOOKS ? Sa règle l'annonce, en plus de
  // celle de l'armurerie : sans elle, l'onglet Looks ne se montre pas et rien
  // ne la demande.
  [[nodiscard]] static bool LooksServed(const ro::sim::World& world) noexcept;

  // Une trame de l'armurerie ; `kUnhandled` pour toute autre.
  [[nodiscard]] ro::net::FrameOutcome ApplyFrame(const ro::net::Frame& frame, std::uint32_t now_ms);

  // OUVRIR — et prendre l'armurerie au serveur — ou refermer, ce qui la lui
  // rend AUSSITÔT : interface masquée, la fenêtre ne se dessine pas et ne dirait
  // jamais qu'elle s'est fermée. Sans la règle du serveur, rien ne s'ouvre et
  // la conversation dit pourquoi.
  void Toggle(ro::ui::ArmoryWindowState& state, ro::net::Connection& link, ro::sim::World& world,
              std::uint32_t now_ms);
  // OUVRIR SANS JAMAIS REFERMER : déjà ouverte, la fenêtre passe devant, et
  // redemande l'armurerie si la session ne la tient pas. C'est le geste du
  // bouton des réglages et de `/armurerie` : une demande tapée ou cliquée qui
  // fermerait se lirait comme une commande ratée.
  void Open(ro::ui::ArmoryWindowState& state, ro::net::Connection& link, ro::sim::World& world,
            std::uint32_t now_ms);

  // Recompose ce que la fenêtre montrera. ⚠ SEULEMENT FENÊTRE OUVERTE : trois
  // mille pièces à nommer pour personne seraient du gaspillage.
  //
  // ⚠ L'HEURE EST CELLE DU DERNIER `Apply` : c'est elle qui éteint un compte
  // rendu.
  void Compose(const ArmoryTables& tables, const ro::sim::World& world);
  [[nodiscard]] const ro::ui::ArmoryView& view() const noexcept { return view_; }
  // LA FENÊTRE PREND-ELLE UNE PIÈCE DU SAC ? Ses gestes ouverts, lus sur la
  // dernière vue composée.
  [[nodiscard]] bool AcceptsPieces() const noexcept { return !ro::ui::ArmoryGesturesShut(view_); }
  // « VERS L'ARMURERIE » ET LE DÉPÔT DEPUIS LE SAC : la fenêtre ouverte, le
  // serveur qui sert l'armurerie, et des gestes ouverts. Fenêtre fermée, la
  // dernière vue composée ne vaut plus rien.
  [[nodiscard]] bool AcceptsFromBag(const ro::ui::ArmoryWindowState& state,
                                    const ro::sim::World& world) const noexcept {
    return state.open && Served(world) && AcceptsPieces();
  }
  // CE QUE LE SAC SAIT DE L'ARMURERIE, posé dans sa vue après chaque
  // composition : s'il peut y envoyer, et les places que le plafond de leur
  // étagère refuserait. ⚠ Les places sont une vue sur la dernière composition.
  void DressBag(ro::ui::InventoryWindowView& bag, const ro::ui::ArmoryWindowState& state,
                const ro::sim::World& world) const noexcept {
    bag.armory_accepts = AcceptsFromBag(state, world);
    bag.armory_full_slots = view_.shelf_full_slots;
  }

  // LES ICÔNES DES PIÈCES DESSINÉES, après `Compose` et à chaque image fenêtre
  // ouverte. `drawn` : `ArmoryWindowState::pieces_drawn`.
  void ComposeIcons(std::span<const std::uint32_t> drawn) {
    pieces_.LoadIcons(drawn, ArmoryIconsOf(tables_.icons));
  }

  // LA TOILE DES MANNEQUINS, confiée une fois : sans elle, les sets restent sur
  // leur forme d'attente.
  void SeeMannequinCanvas(ArmoryMannequinCanvasMaker make) {
    mannequins_.SeeCanvasMaker(std::move(make));
  }
  // LES MANNEQUINS DES SETS, après `Compose` et à chaque image fenêtre ouverte.
  // `body` : le personnage connecté réduit à son corps et à ses couleurs, nul
  // sans personnage. `drawn` : `ArmoryWindowState::mannequins_drawn`. Voir
  // `ArmoryMannequins`. Les toiles se libèrent quand la fenêtre se ferme.
  //
  // 🔴 LES EFFETS DE CHAPEAU DES PIÈCES s'allument sur chaque mannequin posé,
  // de la liste comme de la fiche, par les mêmes peintres que l'album — voir
  // `ArmorySetEffects` et `ArmoryLookEffects`, dont les bornes valent ici :
  // au plus quarante peintres montrés, un né par image, et une réserve.
  void ComposeMannequins(const ro::render::ActorLook* body, std::span<const std::uint16_t> drawn);
  [[nodiscard]] const ArmoryMannequins& mannequins() const noexcept { return mannequins_; }
  [[nodiscard]] const ArmoryLookEffects& set_effects() const noexcept { return set_effects_; }

  // L'ATELIER DES PANTINS DE LOOKS, confié une fois : sans lui, les looks
  // restent sur leur forme d'attente. Voir `ArmoryLookStudio`.
  void SeeLookStudio(ArmoryLookStudioMaker make) {
    look_vignettes_.SeeStudioMaker(std::move(make));
  }
  // LES PEINTRES DES EFFETS DE CHAPEAU DES LOOKS, confiés une fois : sans eux,
  // un pantin se montre sans son effet. Voir `ArmoryLookEffects`.
  void SeeLookEffectPainter(ArmoryLookEffectPainterMaker make) {
    set_effects_.SeePainterMaker(make);
    look_effects_.SeePainterMaker(std::move(make));
  }
  // LES PANTINS DES LOOKS, après `Compose` et à chaque image fenêtre ouverte.
  // `body` : comme pour les mannequins. `looks` : l'état de l'onglet, dont
  // les relevés de l'image précédente disent s'il s'est dessiné et quels
  // pantins se sont posés. Voir `ArmoryLookVignettes`. Les pantins à effet
  // de chapeau reçoivent le leur, vivant : voir `ArmoryLookEffects`.
  void ComposeLooks(const ro::render::ActorLook* body, const ro::ui::ArmoryLooksState& looks);
  [[nodiscard]] const ArmoryLookVignettes& look_vignettes() const noexcept {
    return look_vignettes_;
  }
  [[nodiscard]] const ArmoryLookEffects& look_effects() const noexcept { return look_effects_; }
  // LE SKIN A CHANGÉ : les effets des pantins oublient leurs textures. Voir
  // `ArmoryLookEffects::ForgetTextures`.
  void ForgetLookEffectTextures() {
    look_effects_.ForgetTextures();
    set_effects_.ForgetTextures();
  }

  // ROUTE CE QUE LA FENÊTRE A DEMANDÉ. ⚠ À CHAQUE IMAGE, fenêtre fermée
  // comprise : c'est aussi ici que les lots s'enchaînent, que la liste
  // incomplète se redemande, qu'une ouverture trop rapide se rejoue, que le
  // verrou d'une fenêtre fermée se rend et que les comptes rendus s'éteignent.
  void Apply(const ro::ui::ArmoryWindowAction& asked, const ro::ui::ArmoryWindowState& state,
             ro::net::Connection& link, const ro::sim::World& world, std::uint32_t now_ms);
  // LA COPIE D'UN SET FAITE : la fiche passe à la copie, si elle montre encore
  // le set copié. Après `Apply`, à chaque image.
  void FollowCopy(ro::ui::ArmoryWindowState& state);

  // « VERS L'ARMURERIE » : l'objet de cette place du sac y entre.
  // Vrai si le dépôt est parti. `refused` : ce que l'avis dira en plus, quand
  // une place de set l'a refusé — son set et sa raison.
  bool Deposit(std::uint16_t bag_slot, ro::net::Connection& link, const ro::sim::World& world,
               std::uint32_t now_ms, ArmorySubject refused = {});
  // UNE PIÈCE RANGÉE LÂCHÉE SUR LE SAC : elle en sort.
  void Withdraw(std::uint32_t piece_no, ro::net::Connection& link, const ro::sim::World& world,
                std::uint32_t now_ms);
  // « ÉQUIPER », OU UNE PIÈCE RANGÉE LÂCHÉE SUR L'ÉQUIPEMENT : elle sort, puis
  // le personnage la porte, selon `aim`. Voir `ArmoryWearChain`.
  void WithdrawAndWear(std::uint32_t piece_no, ArmoryWearAim aim, ro::net::Connection& link,
                       const ro::sim::World& world, std::uint32_t now_ms);

  // LE PERSONNAGE EST ARRIVÉ SUR SA CARTE, et le serveur vient d'en être avisé.
  // Entre un changement de carte et cet avis, il tait tout paquet reçu : une
  // fermeture partie depuis l'avis précédent a pu se perdre, et se redit —
  // sauf si l'armurerie a été redemandée depuis. Une fermeture de trop, sur
  // une session qui ne tient rien, ne fait rien.
  void NoteMapLoaded(ro::net::Connection& link, const ro::sim::World& world, std::uint32_t now_ms);

  // UNE NOUVELLE PARTIE COMMENCE : tout s'oublie, sans un mot au serveur — la
  // session d'avant est finie, et son verrou avec elle. La fenêtre se referme ;
  // `store_replaced` reprend le réglage du joueur.
  void Forget(ro::ui::ArmoryWindowState& state, bool store_replaced);

  // LA PIÈCE EN LIEN D'OBJET, pour la décrire ou l'apercevoir telle qu'elle
  // est : raffinement, cards et options. Vide pour un numéro inconnu.
  [[nodiscard]] std::optional<ro::vfs::ItemLink> PieceLink(std::uint32_t piece_no) const;

  [[nodiscard]] const ro::sim::Armory& armory() const noexcept { return armory_; }
  // Le compte rendu en cours, vide s'il n'y en a plus.
  [[nodiscard]] std::string_view notice() const noexcept { return notice_.text; }

 private:
  // UNE COMMANDE PARTIE, et le nom de ce qu'elle désignait : le verdict ne
  // rend qu'un numéro, et la pièce ou le set a pu disparaître entre-temps.
  struct Sent {
    ro::sim::ArmoryCommand command = ro::sim::ArmoryCommand::kOpen;
    // Ce que rend `ro::sim::ArmoryOrderKey` : l'argument, la pièce pour
    // l'étoile.
    std::uint32_t arg = 0;
    ArmorySubject subject;
  };

  // Envoie, ou dit pourquoi rien n'est parti. Vrai si la commande est partie.
  bool Send(const ro::net::ArmoryRequest& request, ArmorySubject subject, ro::net::Connection& link,
            const ro::sim::World& world, std::uint32_t now_ms);
  bool Send(ro::sim::ArmoryCommand command, std::uint32_t arg, std::string piece_name,
            ro::net::Connection& link, const ro::sim::World& world, std::uint32_t now_ms);
  // UN GESTE DE SET part avec le numéro du set, sa place et la pièce qui la
  // tiendra : rien d'autre.
  void SendSetGesture(const ro::ui::ArmoryWindowAction& asked, ro::net::Connection& link,
                      const ro::sim::World& world, std::uint32_t now_ms,
                      const std::string& piece_name = {}, bool after_deposit = false);
  // LES PLACES QUE DES DÉPÔTS FAITS ATTENDENT, fenêtre ouverte et armurerie
  // tenue ; sinon les enchaînements s'abandonnent. Voir `ArmoryPlaceDeposits`.
  void SendDuePlaces(const ro::ui::ArmoryWindowState& state, ro::net::Connection& link,
                     const ro::sim::World& world, std::uint32_t now_ms);
  // LA PLACE QU'UN DÉPÔT FAIT ATTEND, REJUGÉE avant de partir, sur la vue
  // fraîchement composée : le set a pu changer pendant le dépôt. Rien : elle
  // part. Un texte vide : elle ne part pas, sans rien dire. Sinon, la raison.
  [[nodiscard]] std::optional<std::string> JudgeDuePlace(const ArmoryPlaceDue& due) const;
  // UN GESTE DU JOUEUR SUR UNE PLACE DE SET, ou sur le set entier : les
  // enchaînements qui la visaient cèdent. Le dernier choix du joueur l'emporte.
  void ForgetChainsFor(const ro::ui::ArmoryWindowAction& asked);
  // Les sets qu'un enchaînement attend, triés : ils se disent en attente.
  [[nodiscard]] std::vector<std::uint16_t> AwaitedSets() const;
  void Report(ArmoryNotice notice, std::uint32_t now_ms);
  void Refuse(ArmoryLocalRefusal refusal, std::uint32_t now_ms);
  // Ce que le dernier verdict dit, s'il est neuf.
  void ReportVerdict(std::uint32_t now_ms);
  // Ce qu'un enchaînement de lots a rangé, par étagère.
  [[nodiscard]] ArmoryUnwornTally UnwornTally() const;
  // LES LOOKS NEUFS QUE `sim` A RELEVÉS, dits quand la commande à laquelle ils
  // répondent n'est plus en vol : APRÈS son verdict, que leur phrase remplace
  // — elle dit aussi le costume rangé.
  void ReportLookNews(std::uint32_t now_ms);
  // Les commandes restées sans réponse au-delà de leur délai de grâce : leur
  // attente se lève, et le joueur le lit.
  void ExpireOrders(std::uint32_t now_ms);
  // DEMANDER L'ARMURERIE au serveur, sa liste avec.
  void AskOpen(ro::net::Connection& link, const ro::sim::World& world, std::uint32_t now_ms);
  // RENDRE LE VERROU, s'il a pu être donné, et tout oublier.
  void ReleaseLock(ro::net::Connection& link, const ro::sim::World& world, std::uint32_t now_ms);
  // La session tient l'armurerie, la reçoit, ou l'a demandée.
  [[nodiscard]] bool Held() const noexcept;
  // LA COLLECTION DE LOOKS SE DEMANDE À LA PRISE, quel que soit l'onglet : la
  // session tenant l'armurerie, sa liste reçue et son ouverture jugée, et
  // seulement si personne ne l'a encore — voir `kMostLooksTries`. Fermée par
  // le serveur, elle ne se redemande plus de la prise.
  void AskLooksIfDue(const ro::ui::ArmoryWindowState& state, ro::net::Connection& link,
                     const ro::sim::World& world, std::uint32_t now_ms);
  // Ce que le verdict de la demande des looks change à la suivante.
  void NoteLooksVerdict(const ro::sim::ArmoryVerdict& verdict, std::uint32_t now_ms);
  // La vue de l'onglet, sa liste, ses paliers et son état ; `wardrobe` : le
  // serveur sert la garde-robe.
  void ComposeLooksView(const ArmoryTables& tables, bool wardrobe);
  // UN GESTE DE LA GARDE-ROBE part : porter, retirer, débloquer.
  void SendWardrobe(const ro::ui::ArmoryWindowAction& asked, ro::net::Connection& link,
                    const ro::sim::World& world, std::uint32_t now_ms);
  // LES EFFETS DE CHAPEAU des pantins posés, après leurs pantins : `shown`
  // faux les libère tous.
  void ComposeLookEffects(bool shown, const ro::ui::ArmoryLooksState& looks);
  // Les effets des mannequins des sets posés, puis leurs images et leurs
  // effets sur les vues.
  void ComposeSetEffects(bool shown, std::span<const std::uint16_t> drawn);
  void DressSets() { sets_.Dress(mannequins_, set_effects_, armory_, tables_.hat_effects); }
  void ReleaseSetEffects() noexcept;
  // LE PANNEAU DE RÉVÉLATION : ses looks, leur rang et leur fondu ; puis,
  // l'atelier passé, leurs pantins.
  void ComposeReveal();
  void DressReveal();
  // Tout ce que la collection tient s'oublie : une nouvelle prise de
  // l'armurerie la redemandera.
  void ForgetLooks();
  // LE DÉBLOCAGE GROUPÉ (armory_desk_unlocks.cpp) : la file des costumes à
  // lier, un déblocage à la fois, au retour du précédent ; ce que son verdict
  // change — vrai s'il ne se dit pas par la voie ordinaire.
  void QueueUnlocks(std::span<const std::uint32_t> pieces);
  void SendQueuedUnlock(const ro::ui::ArmoryWindowState& state, ro::net::Connection& link,
                        const ro::sim::World& world, std::uint32_t now_ms);
  [[nodiscard]] bool NoteUnlockVerdict(const ro::sim::ArmoryVerdict& verdict,
                                       const ArmorySubject& subject, std::uint32_t now_ms);
  void ReportUnlockSummary(bool interrupted, std::uint32_t now_ms);
  [[nodiscard]] std::size_t UnlocksWaiting() const noexcept {
    return unlocks_.queue.size() + (unlocks_.in_flight != 0 ? 1U : 0U);
  }
  // LE JOURNAL (armory_desk_journal.cpp) : une page demandée, avant le
  // curseur `before`, zéro pour les plus récentes ; ce que son verdict change
  // — vrai s'il ne se dit pas ; ses relectures, à chaque image ; sa vue.
  //
  // 🔴 AUCUNE BOUCLE DE LECTURE : il se lit quand son onglet s'ouvre, d'un
  // bouton, et une fois après les gestes faits tant que l'onglet est ouvert.
  void AskJournal(std::uint64_t before, ro::net::Connection& link, const ro::sim::World& world,
                  std::uint32_t now_ms);
  [[nodiscard]] bool NoteJournalVerdict(const ro::sim::ArmoryVerdict& verdict,
                                        std::uint32_t now_ms);
  void PumpJournal(const ro::ui::ArmoryWindowState& state, ro::net::Connection& link,
                   const ro::sim::World& world, std::uint32_t now_ms);
  void ComposeJournalView(const ArmoryTables& tables);
  void ForgetJournal();
  // La liste incomplète se redemande, une fois.
  void ReopenIfIncomplete(const ro::ui::ArmoryWindowState& state, ro::net::Connection& link,
                          const ro::sim::World& world, std::uint32_t now_ms);
  // LE GESTE GROUPÉ (armory_desk_many.cpp) : le commencer avec les noms de
  // ses entrées, envoyer sa commande due, dire sa marche et son bilan.
  void StartGroup(const ro::ui::ArmoryWindowAction& asked, const ro::sim::World& world,
                  std::uint32_t now_ms);
  void PumpGroup(ro::net::Connection& link, const ro::sim::World& world, std::uint32_t now_ms);
  // Relève les objets d'une question de rangement qui s'ouvre, l'oublie
  // quand elle se ferme.
  void NoteDepositQuestion(const ro::ui::ArmoryWindowState& state, const ro::sim::World& world);
  // Le bilan, une fois, quand le groupe a fini ; `stop_reason` dit ce qui l'a
  // arrêté sans refus du serveur.
  void ReportGroupIfDone(std::uint32_t now_ms, std::string_view stop_reason);
  // Après un verdict du groupe : sa marche, ou son bilan.
  void ReportGroupStep(std::uint32_t now_ms);
  [[nodiscard]] std::string PieceName(std::uint32_t piece_no) const;
  [[nodiscard]] std::string SetName(std::uint16_t set_no) const;
  // Le nom d'un set neuf, qu'aucun set ne porte encore.
  [[nodiscard]] std::string NewSetName() const;

  ro::sim::Armory armory_;
  ArmoryPieceViews pieces_;
  ArmorySetViews sets_;
  ArmoryMannequins mannequins_;
  // Les effets des mannequins posés, par numéro de set, et ce que la
  // dernière image en a posé.
  ArmoryLookEffects set_effects_;
  ArmorySetEffectsDrawn set_effects_drawn_;
  ArmoryLookViews looks_;
  ArmoryLookVignettes look_vignettes_;
  ArmoryLookEffects look_effects_;
  ro::ui::ArmoryLooksView looks_view_;
  // Les paliers, tirés des succès, et ce qui les a donnés.
  std::vector<ArmoryLookTier> look_tiers_;
  std::vector<ro::ui::ArmoryLookTierView> look_tier_views_;
  const ro::vfs::AchievementCatalog* tiers_achievements_ = nullptr;
  const ro::render::TitleTable* tiers_titles_ = nullptr;
  std::span<const std::uint32_t> tiers_ids_;
  bool tiers_composed_ = false;
  // Les demandes de la collection depuis la dernière prise de l'armurerie,
  // et quand la prochaine peut partir après un refus pour la vitesse.
  int looks_tries_ = 0;
  std::optional<std::uint32_t> looks_due_ms_;
  // Les sprites des looks dont le pantin s'est posé, par image.
  std::vector<ArmoryLookSprite> drawn_looks_;
  // Les pantins à effet posés, par image : le panneau de révélation d'abord.
  std::vector<ArmoryLookEffects::Drawn> drawn_effects_;
  ro::ui::ArmoryView view_;
  // LE JOURNAL : sa vue et la révision qu'elle a composée ; la page refusée
  // pour sa vitesse, son curseur et quand elle se redemande ; une relecture
  // due ; l'onglet montré à l'image précédente.
  ro::ui::ArmoryJournalView journal_view_;
  std::optional<std::uint32_t> journal_composed_;
  std::optional<std::uint32_t> journal_due_ms_;
  std::uint64_t journal_retry_before_ = 0;
  bool journal_stale_ = false;
  bool journal_tab_shown_ = false;
  // Les tables de la dernière composition : elles nomment la pièce d'une
  // commande. Vides tant que la fenêtre ne s'est pas composée.
  ArmoryTables tables_;

  std::vector<Sent> sent_;
  // LES ENTRÉES DU GESTE GROUPÉ, nommées au départ, et l'objet de chacune.
  struct GroupEntry {
    std::uint32_t entry = 0;
    ro::sim::InventoryItem item;
    std::string name;
  };
  std::vector<GroupEntry> group_;
  // LES OBJETS QUE MONTRAIT LA QUESTION « COMBIEN » D'UN RANGEMENT, relevés
  // à son ouverture : c'est eux que le joueur a choisis, et non ce que leurs
  // places tiendront à sa réponse. Vide hors d'une telle question.
  std::vector<GroupEntry> asked_deposits_;
  // Le dernier bilan dit (`ArmoryBatch::finished_revision`).
  std::uint32_t group_finished_seen_ = 0;
  // LA COPIE FAITE que la fiche suivra : le set copié, puis sa copie.
  struct CopyMade {
    std::uint16_t source_no = 0;
    std::uint16_t copy_no = 0;
  };
  std::optional<CopyMade> copy_made_;
  // Les objets du sac choisis pour une place, et les places que leurs dépôts
  // faits attendent.
  ArmoryPlaceDeposits place_deposits_;
  std::vector<ArmoryPlaceDue> places_due_;
  // Les pièces sorties pour être portées, jusqu'à ce que le sac les tienne.
  ArmoryWearChain wear_chain_;
  // LA PLACE QUI PART APRÈS SON DÉPÔT, le temps de son envoi : un refus que le
  // client prononce la dit rangée quand même.
  const ArmorySubject* placing_after_deposit_ = nullptr;
  // Ceux qu'un geste du joueur a ouverts, que le panneau révèle, et sa vue.
  ArmoryLookReveals reveals_;
  std::vector<ro::ui::ArmoryLookRevealView> reveal_views_;
  std::string reveal_notice_;
  // La révision de la file sur laquelle la phrase s'est composée.
  std::optional<std::uint32_t> reveal_notice_revision_;
  // LE BILAN D'UN LOT ARRÊTÉ PAR UN PLAFOND attend la composition qui suit :
  // le sac y dit ce que chaque étagère a laissé.
  bool unworn_summary_due_ = false;
  std::uint32_t verdict_seen_ = 0;
  int reopen_tries_ = 0;
  // UNE OUVERTURE EST PARTIE depuis la dernière fermeture dite au serveur : il
  // a pu donner le verrou, qu'il faut alors lui rendre.
  bool lock_asked_ = false;
  // UNE FERMETURE EST PARTIE depuis le dernier avis de chargement de carte.
  bool closed_since_map_loaded_ = false;

  ArmoryNotice notice_;
  std::uint32_t notice_ms_ = 0;
  std::uint32_t now_ms_ = 0;

  // LE DÉBLOCAGE GROUPÉ EN COURS : les costumes qui attendent, celui dont le
  // verdict est attendu, l'instant où la file reprend après un refus pour la
  // vitesse, et son bilan.
  struct UnlockBatch {
    std::deque<std::uint32_t> queue;
    std::uint32_t in_flight = 0;
    std::uint32_t resume_ms = 0;
    int unlocked = 0;
    int refused = 0;
  };
  UnlockBatch unlocks_;
};

}  // namespace moonclient
