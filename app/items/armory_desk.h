#pragma once

#include <cstdint>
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
#include "ro/vfs/item_link.h"

#include "items/armory_mannequins.h"
#include "items/armory_piece_views.h"
#include "items/armory_set_views.h"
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

  // LES ICÔNES DES PIÈCES DESSINÉES, après `Compose` et à chaque image fenêtre
  // ouverte. `drawn` : `ArmoryWindowState::pieces_drawn`.
  void ComposeIcons(std::span<const std::uint32_t> drawn) { pieces_.LoadIcons(drawn, tables_); }

  // LA TOILE DES MANNEQUINS, confiée une fois : sans elle, les sets restent sur
  // leur forme d'attente.
  void SeeMannequinCanvas(ArmoryMannequinCanvasMaker make) {
    mannequins_.SeeCanvasMaker(std::move(make));
  }
  // LES MANNEQUINS DES SETS, après `Compose` et à chaque image fenêtre ouverte.
  // `body` : le personnage connecté réduit à son corps et à ses couleurs, nul
  // sans personnage. `drawn` : `ArmoryWindowState::mannequins_drawn`. Voir
  // `ArmoryMannequins`. Les toiles se libèrent quand la fenêtre se ferme.
  void ComposeMannequins(const ro::render::ActorLook* body, std::span<const std::uint16_t> drawn);
  [[nodiscard]] const ArmoryMannequins& mannequins() const noexcept { return mannequins_; }

  // ROUTE CE QUE LA FENÊTRE A DEMANDÉ. ⚠ À CHAQUE IMAGE, fenêtre fermée
  // comprise : c'est aussi ici que les lots s'enchaînent, que la liste
  // incomplète se redemande, qu'une ouverture trop rapide se rejoue, que le
  // verrou d'une fenêtre fermée se rend et que les comptes rendus s'éteignent.
  void Apply(const ro::ui::ArmoryWindowAction& asked, const ro::ui::ArmoryWindowState& state,
             ro::net::Connection& link, const ro::sim::World& world, std::uint32_t now_ms);

  // « VERS L'ARMURERIE » : l'objet de cette place du sac y entre.
  void Deposit(std::uint16_t bag_slot, ro::net::Connection& link, const ro::sim::World& world,
               std::uint32_t now_ms);
  // UNE PIÈCE RANGÉE LÂCHÉE SUR LE SAC : elle en sort.
  void Withdraw(std::uint32_t piece_no, ro::net::Connection& link, const ro::sim::World& world,
                std::uint32_t now_ms);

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
                      const ro::sim::World& world, std::uint32_t now_ms);
  void Report(ArmoryNotice notice, std::uint32_t now_ms);
  void Refuse(ArmoryLocalRefusal refusal, std::uint32_t now_ms);
  // Ce que le dernier verdict dit, s'il est neuf.
  void ReportVerdict(std::uint32_t now_ms);
  // Les commandes restées sans réponse au-delà de leur délai de grâce : leur
  // attente se lève, et le joueur le lit.
  void ExpireOrders(std::uint32_t now_ms);
  // DEMANDER L'ARMURERIE au serveur, sa liste avec.
  void AskOpen(ro::net::Connection& link, const ro::sim::World& world, std::uint32_t now_ms);
  // RENDRE LE VERROU, s'il a pu être donné, et tout oublier.
  void ReleaseLock(ro::net::Connection& link, const ro::sim::World& world, std::uint32_t now_ms);
  // La session tient l'armurerie, la reçoit, ou l'a demandée.
  [[nodiscard]] bool Held() const noexcept;
  // La liste incomplète se redemande, une fois.
  void ReopenIfIncomplete(const ro::ui::ArmoryWindowState& state, ro::net::Connection& link,
                          const ro::sim::World& world, std::uint32_t now_ms);
  [[nodiscard]] std::string PieceName(std::uint32_t piece_no) const;
  [[nodiscard]] std::string SetName(std::uint16_t set_no) const;
  // Le nom d'un set neuf, qu'aucun set ne porte encore.
  [[nodiscard]] std::string NewSetName() const;

  ro::sim::Armory armory_;
  ArmoryPieceViews pieces_;
  ArmorySetViews sets_;
  ArmoryMannequins mannequins_;
  ro::ui::ArmoryView view_;
  // Les tables de la dernière composition : elles nomment la pièce d'une
  // commande. Vides tant que la fenêtre ne s'est pas composée.
  ArmoryTables tables_;

  std::vector<Sent> sent_;
  std::uint32_t verdict_seen_ = 0;
  int reopen_tries_ = 0;
  // UNE OUVERTURE EST PARTIE depuis la dernière fermeture dite au serveur : il
  // a pu donner le verrou, qu'il faut alors lui rendre.
  bool lock_asked_ = false;

  ArmoryNotice notice_;
  std::uint32_t notice_ms_ = 0;
  std::uint32_t now_ms_ = 0;
};

}  // namespace moonclient
