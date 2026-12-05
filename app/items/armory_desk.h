#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "ro/net/connection.h"
#include "ro/net/world_update.h"
#include "ro/sim/armory.h"
#include "ro/sim/world_fwd.h"
#include "ro/ui/armory_window.h"
#include "ro/vfs/item_link.h"

#include "items/armory_piece_views.h"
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
// ou le numéro local d'une pièce. Rien d'autre ne part d'ici.
//
// ⚠ ELLE N'APPLIQUE RIEN D'AVANCE : une pièce change quand sa différence
// arrive, et la fenêtre grise le geste d'ici là.
//
// ⚠ LES SETS N'ONT PAS ENCORE DE PAQUETS : leurs gestes se refusent en le
// disant, sans rien envoyer.
class ArmoryDesk {
 public:
  // LE SERVEUR SERT-IL L'ARMURERIE ? Il l'annonce par sa règle : sans elle, la
  // fenêtre ne s'offre nulle part.
  [[nodiscard]] static bool Served(const ro::sim::World& world) noexcept;

  // Une trame de l'armurerie ; `kUnhandled` pour toute autre.
  [[nodiscard]] ro::net::FrameOutcome ApplyFrame(const ro::net::Frame& frame, std::uint32_t now_ms);

  // OUVRIR — et prendre l'armurerie au serveur — ou refermer, ce qui la lui
  // rend à l'image suivante. Sans la règle du serveur, rien ne s'ouvre et la
  // conversation dit pourquoi.
  void Toggle(ro::ui::ArmoryWindowState& state, ro::net::Connection& link, ro::sim::World& world,
              std::uint32_t now_ms);

  // Recompose ce que la fenêtre montrera. ⚠ SEULEMENT FENÊTRE OUVERTE : trois
  // mille pièces à nommer pour personne seraient du gaspillage.
  //
  // ⚠ L'HEURE EST CELLE DU DERNIER `Apply` : c'est elle qui éteint un compte
  // rendu.
  void Compose(const ArmoryTables& tables, const ro::sim::World& world);
  [[nodiscard]] const ro::ui::ArmoryView& view() const noexcept { return view_; }

  // ROUTE CE QUE LA FENÊTRE A DEMANDÉ. ⚠ À CHAQUE IMAGE, fenêtre fermée
  // comprise : c'est aussi ici que les lots s'enchaînent, que la liste
  // incomplète se redemande et que les comptes rendus s'éteignent.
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
  // rend qu'un numéro, et la pièce a pu disparaître de la liste entre-temps.
  struct Sent {
    ro::sim::ArmoryCommand command = ro::sim::ArmoryCommand::kOpen;
    std::uint32_t arg = 0;
    std::string piece_name;
  };

  // Envoie, ou dit pourquoi rien n'est parti. Vrai si la commande est partie.
  bool Send(ro::sim::ArmoryCommand command, std::uint32_t arg, std::string piece_name,
            ro::net::Connection& link, const ro::sim::World& world, std::uint32_t now_ms);
  void Report(ArmoryNotice notice, std::uint32_t now_ms);
  void Refuse(ArmoryLocalRefusal refusal, std::uint32_t now_ms);
  // Ce que le dernier verdict dit, s'il est neuf.
  void ReportVerdict(std::uint32_t now_ms);
  // La liste incomplète se redemande, quelques fois au plus.
  void ReopenIfIncomplete(const ro::ui::ArmoryWindowState& state, ro::net::Connection& link,
                          const ro::sim::World& world, std::uint32_t now_ms);
  [[nodiscard]] std::string PieceName(std::uint32_t piece_no) const;

  ro::sim::Armory armory_;
  ArmoryPieceViews pieces_;
  ro::ui::ArmoryView view_;
  // Les tables de la dernière composition : elles nomment la pièce d'une
  // commande. Vides tant que la fenêtre ne s'est pas composée.
  ArmoryTables tables_;

  std::vector<Sent> sent_;
  std::uint32_t verdict_seen_ = 0;
  int reopen_tries_ = 0;

  ArmoryNotice notice_;
  std::uint32_t notice_ms_ = 0;
  std::uint32_t now_ms_ = 0;
};

}  // namespace moonclient
