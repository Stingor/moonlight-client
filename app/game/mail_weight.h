#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace moonclient {

// ── LE POIDS DES PIÈCES JOINTES, DIT AU JOUEUR ─────────────────────────────
//
// `limit` : `SessionSettings::mail_attachment_weight_max`, zéro quand rien ne
// borne ou que le serveur ne l'a pas dit. `attached` : ce que les pièces déjà
// jointes pèsent, tel que le serveur le compte (`Mailbox::attached_weight`).
// `weight_tenths` : le poids d'un exemplaire, en dixièmes, vide quand la table
// des propriétés d'item ne le dit pas — on ne le devine pas.

// LA PHRASE D'UN REFUS POUR LE POIDS : la limite, ce qui est déjà joint et
// combien d'exemplaires de cet objet passeraient encore, quand le client les
// sait. Sans limite connue, ou pour un objet sans poids connu, la phrase ne
// cite aucun nombre qu'elle ne sait pas.
[[nodiscard]] std::string MailOverWeightText(std::string_view item, std::int64_t limit,
                                             std::int64_t attached,
                                             std::optional<std::uint32_t> weight_tenths);

// CE QU'UN AJOUT DE CETTE CASE PEUT PROPOSER, sur `left` exemplaires montrés.
// Le poids restant le borne, mais jamais sous un : un ajout qui ne passerait
// pas du tout part quand même, et le refus du serveur dit pourquoi.
[[nodiscard]] int MailAttachableAmount(int left, std::int64_t limit, std::int64_t attached,
                                       std::optional<std::uint32_t> weight_tenths) noexcept;

}  // namespace moonclient
