#include "items/armory_words.h"

#include <cstdint>

#include "ro/core/i18n.h"

#include "game/braces_filled.h"

namespace moonclient {
namespace {

using ro::core::Tr;
using ro::sim::ArmoryCommand;
using ro::sim::ArmoryResult;
using ro::ui::ArmoryTone;

// « Nom : raison », ou la raison seule quand la pièce n'est pas nommée.
[[nodiscard]] std::string Named(std::string_view piece_name, std::string reason) {
  if (piece_name.empty()) {
    return reason;
  }
  return BracesFilled(Tr("{} : {}"), {piece_name, reason});
}

}  // namespace

std::string ArmoryRefusalText(ArmoryResult result) {
  switch (result) {
    case ArmoryResult::kOk:
      return {};
    case ArmoryResult::kFail:
      return Tr("L'armurerie n'a pas pu faire ce geste.");
    case ArmoryResult::kNoAccount:
      return Tr(
          "Ce compte de jeu n'est rattaché à aucun compte Moonlight : l'armurerie ne peut pas "
          "s'ouvrir.");
    case ArmoryResult::kInUse:
      return Tr(
          "L'armurerie est déjà ouverte sur un autre de vos comptes de jeu. Fermez-la là-bas "
          "d'abord.");
    case ArmoryResult::kNotOpen:
      return Tr("L'armurerie n'est pas ouverte : rouvrez la fenêtre.");
    case ArmoryResult::kBusy:
      return Tr("Impossible pendant un échange, une échoppe ou avec un storage ouvert.");
    case ArmoryResult::kNoPermission:
      return Tr("Votre compte n'a pas accès à l'armurerie.");
    case ArmoryResult::kNotEquipment:
      return Tr("Seuls l'équipement et les costumes entrent dans l'armurerie.");
    case ArmoryResult::kRental:
      return Tr("Un item en location n'entre pas dans l'armurerie.");
    case ArmoryResult::kBound:
      return Tr(
          "Une pièce liée à un personnage, à une guilde ou à un groupe n'entre pas dans "
          "l'armurerie.");
    case ArmoryResult::kEquipSwitch:
      return Tr("Retirez d'abord cette pièce de l'équipement de rechange.");
    case ArmoryResult::kNotStorable:
      return Tr("Cette pièce ne peut pas être rangée : le storage la refuserait aussi.");
    case ArmoryResult::kFull:
      return Tr("L'armurerie est pleine.");
    case ArmoryResult::kDuplicate:
      return Tr("Cette pièce est déjà rangée dans l'armurerie : le dépôt est refusé.");
    case ArmoryResult::kNoPiece:
      return Tr("Cette pièce n'est plus dans l'armurerie.");
    case ArmoryResult::kPieceAway:
      return Tr("Cette pièce est sortie par un autre personnage.");
    case ArmoryResult::kInventoryFull:
      return Tr("Votre Inventory est plein.");
    case ArmoryResult::kOverweight:
      return Tr("Vous portez trop de poids pour la prendre.");
    case ArmoryResult::kItemGone:
      return Tr("La pièce n'est plus à cette place de l'Inventory.");
    case ArmoryResult::kUnavailable:
      return Tr("L'armurerie est indisponible pour le moment : réessayez dans un instant.");
    case ArmoryResult::kTooFast:
      return Tr("Doucement : attendez un instant avant le geste suivant.");
    case ArmoryResult::kNotInBag:
      return Tr("Cette pièce n'est pas dans votre Inventory.");
    case ArmoryResult::kAlreadyStored:
      return Tr("Cette pièce est déjà rangée.");
  }
  return BracesFilled(Tr("L'armurerie a refusé ce geste (code {})."),
                      {std::to_string(static_cast<unsigned>(result))});
}

ArmoryNotice ArmoryVerdictNotice(const ro::sim::ArmoryVerdict& verdict,
                                 std::string_view piece_name) {
  if (verdict.result != ArmoryResult::kOk) {
    return ArmoryNotice{.text = Named(piece_name, ArmoryRefusalText(verdict.result)),
                        .tone = ArmoryTone::kRefusal};
  }
  switch (verdict.command) {
    case ArmoryCommand::kDeposit:
    case ArmoryCommand::kDepositPiece:
      return ArmoryNotice{
          .text = piece_name.empty()
                      ? std::string(Tr("La pièce est rangée dans l'armurerie."))
                      : BracesFilled(Tr("« {} » est rangée dans l'armurerie."), {piece_name})};
    case ArmoryCommand::kWithdraw:
      return ArmoryNotice{
          .text = piece_name.empty()
                      ? std::string(Tr("La pièce est dans votre Inventory."))
                      : BracesFilled(Tr("« {} » est dans votre Inventory."), {piece_name})};
    case ArmoryCommand::kOpen:
    case ArmoryCommand::kClose:
    case ArmoryCommand::kDepositUnworn:
      break;
  }
  return {};
}

ArmoryNotice ArmoryUnwornText(int stored, bool running) {
  const std::string count = std::to_string(stored);
  if (running) {
    return ArmoryNotice{
        .text = BracesFilled(Tr("Rangement en cours : {} pièce(s) rangée(s)..."), {count})};
  }
  if (stored == 0) {
    return ArmoryNotice{
        .text = Tr("Rien à ranger : l'équipement porté, et ce que l'armurerie refuse, restent "
                   "dans l'Inventory.")};
  }
  return ArmoryNotice{.text = BracesFilled(Tr("{} pièce(s) rangée(s) dans l'armurerie."), {count})};
}

std::string ArmoryLocalRefusalText(ArmoryLocalRefusal refusal) {
  switch (refusal) {
    case ArmoryLocalRefusal::kNotServed:
      return Tr("Ce serveur ne sert pas l'armurerie.");
    case ArmoryLocalRefusal::kAlreadyAsked:
      return Tr("Ce geste attend déjà la réponse du serveur.");
    case ArmoryLocalRefusal::kUnwornRunning:
      return Tr("Le rangement de l'équipement non porté est déjà en cours.");
    case ArmoryLocalRefusal::kNotSent:
      return Tr("La demande n'a pas pu partir : la connexion au serveur est coupée.");
    case ArmoryLocalRefusal::kSetsNotServed:
      return Tr(
          "Les sets ne sont pas encore servis par le serveur : seules les pièces se rangent "
          "pour l'instant.");
    case ArmoryLocalRefusal::kListIncomplete:
      return Tr("La liste de l'armurerie est arrivée incomplète : fermez et rouvrez la fenêtre.");
  }
  return {};
}

}  // namespace moonclient
