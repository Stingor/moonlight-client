#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace ro::ui {

// ── LE CHAMP D'UNE QUANTITÉ, BORNÉ PENDANT LA FRAPPE ───────────────────────
//
// 🔴 UN CHAMP QUI A LE FOCUS GARDE CE QU'ON Y TAPE : borner la valeur après coup
// ne change pas le texte montré, et « 99999 » resterait affiché sur une pile de
// trente jusqu'à la validation. Ce champ-ci réécrit son texte à chaque frappe :
// un nombre au-delà de la borne devient la borne, sous les yeux, sans perdre le
// focus. Il n'accepte que des chiffres.

// Le texte qui doit remplacer `typed`, ou rien s'il tient : un nombre au-delà
// de `most` — trop long pour un entier compris — devient `most`.
[[nodiscard]] std::optional<std::string> CountTextBeyond(std::string_view typed, int most);

// Le champ. `amount` suit la saisie ; vrai quand la frappe l'a changé. Un champ
// vidé vaut zéro : c'est à l'appelant de borner par en bas.
bool CountField(const char* id, int& amount, int most);

// Le même champ, qui ne rend vrai qu'à Entrée : `amount` ne suit alors la saisie
// qu'à la validation, comme un `InputInt` à `ImGuiInputTextFlags_EnterReturnsTrue`.
bool CountFieldEntered(const char* id, int& amount, int most);

// CE QU'UN DÉPLACEMENT D'UNE PILE DE `amount` PORTE AU PLUS : la pile, bornée
// par la place de la destination quand elle est dite. ZÉRO quand la destination
// est pleine : le geste ne part pas — le serveur le refuserait sans un mot —,
// et l'entrée qui l'offre se grise.
[[nodiscard]] int MovableAmount(int amount, std::optional<int> room) noexcept;

// L'infobulle d'une entrée grisée parce que la pile de destination est pleine.
void DestinationFullTooltip();

}  // namespace ro::ui
