#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "ro/ui/staff_item_grant.h"
#include "ro/ui/staff_tools.h"

namespace moonclient {

// ── « @item » : LES ITEMS QUE LE STAFF SE FAIT DONNER ───────────────────────
//
//     @item <item_id> <quantité>
//
// ⚠ L'IDENTIFIANT, JAMAIS LE NOM : le serveur cherche d'abord un nom, et un
// nom à espaces ou à deux-points y serait coupé en plusieurs items.
//
// Le serveur lit une quantité nulle ou négative comme UN : une demande vide ne
// se compose donc pas, plutôt que de donner un item que personne n'a demandé.

// La commande d'une demande : vide quand elle ne demande rien — item nul,
// quantité nulle. La quantité est ramenée à `most_amount`, la plus grande pile
// du serveur.
[[nodiscard]] std::string StaffItemCommand(const ro::ui::StaffItemGrant& grant, int most_amount);

// LES COMMANDES À ENVOYER, dans l'ordre des demandes. 🔴 AUCUNE SANS LE DROIT
// du staff, relu au geste : le bouton a pu être dessiné une image avant que le
// lien ne tombe.
[[nodiscard]] std::vector<std::string> StaffItemCommands(
    std::span<const ro::ui::StaffItemGrant> grants, ro::ui::SessionRights rights, int most_amount);

// ── « @itemreset » : LE STAFF VIDE SON SAC ──────────────────────────────────
//
// Le serveur supprime tout l'inventaire SAUF l'équipement porté, les favoris
// et l'œuf du familier sorti. Il ne demande aucune confirmation, et le client
// non plus : c'est le choix du bouton.
//
// La commande, VIDE SANS LE DROIT du staff, relu au geste comme pour `@item`.
[[nodiscard]] std::string StaffItemResetCommand(ro::ui::SessionRights rights);

// ── « @storeall » : LE STAFF RANGE SON SAC DANS LE STORAGE ──────────────────
//
// Le serveur ouvre le storage et y dépose tout l'inventaire non porté, dans la
// partition 0 (non classé) ; le premier refus se dit au chat.
//
// La commande, VIDE SANS LE DROIT du staff, relu au geste comme pour `@item`.
[[nodiscard]] std::string StaffStoreAllCommand(ro::ui::SessionRights rights);

// ── « @monster » : LE STAFF FAIT APPARAÎTRE UN MONSTRE ──────────────────────
//
//     @monster <monstre> <nombre>
//
// Le serveur pose les monstres sur des cases libres autour du personnage, dans
// un carré qui grandit avec leur nombre, et ramène le nombre à sa limite.
//
// `monster` est l'identifiant de base, ou, à défaut, le nom aegis : un nom
// sans espace, que le serveur cherche quand le texte n'est pas un nombre.
//
// La commande, VIDE SANS LE DROIT du staff, relu au geste comme pour `@item`,
// sans monstre, ou pour un nombre nul : le serveur lirait ce dernier comme un.
[[nodiscard]] std::string StaffMonsterCommand(std::string_view monster, int amount,
                                              ro::ui::SessionRights rights);

}  // namespace moonclient
