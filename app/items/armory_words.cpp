#include "items/armory_words.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>

#include "ro/core/i18n.h"
#include "ro/net/armory.h"

#include "game/braces_filled.h"

namespace moonclient {
namespace {

using ro::core::Tr;
using ro::sim::ArmoryCommand;
using ro::sim::ArmoryResult;
using ro::ui::ArmoryTone;

// « Nom : raison », ou la raison seule quand rien n'est nommé.
[[nodiscard]] std::string Named(std::string_view name, std::string reason) {
  if (name.empty()) {
    return reason;
  }
  return BracesFilled(Tr("{} : {}"), {name, reason});
}

// La phrase qui nomme, ou celle qui s'en passe.
[[nodiscard]] std::string NamedOrNot(std::string_view name, std::string_view named_pattern,
                                     std::string_view bare_pattern, std::string_view value = {}) {
  if (name.empty()) {
    return BracesFilled(bare_pattern, {value});
  }
  return BracesFilled(named_pattern, {name, value});
}

// UN GESTE DE SET QUI A LAISSÉ DES PIÈCES le dit après ce qu'il a fait.
[[nodiscard]] std::string WithLeft(std::string done, std::uint16_t left) {
  if (left == 0) {
    return done;
  }
  return done + " " +
         BracesFilled(Tr("{} pièce(s) du set laissée(s) de côté : absentes, sur un autre "
                         "perso, non portables ou non identifiées."),
                      {std::to_string(left)});
}

// LES PIÈCES REMPLACÉES QUE PORTER UN SET N'A PAS RANGÉES restent dans
// l'Inventory : le joueur lit combien, et pourquoi.
[[nodiscard]] std::string WithKept(std::string done, const ro::sim::ArmoryVerdict& verdict) {
  if (verdict.wear_kept == 0) {
    return done;
  }
  // LE COMPTE TIENT DANS UN OCTET : à son plafond, il peut y en avoir plus.
  const bool capped = verdict.wear_kept == ro::sim::kArmoryWearByteMask;
  const std::string count = std::to_string(verdict.wear_kept);
  const std::string kept = capped ? BracesFilled(Tr("{} ou plus"), {count}) : count;
  // FAIL dit ici que l'armurerie n'a pas rangé ces pièces, et non que le geste
  // a échoué : le set, lui, est porté.
  std::string reason;
  if (verdict.wear_kept_result == ArmoryResult::kFail) {
    reason = verdict.wear_kept == 1 ? Tr("L'armurerie n'a pas pu la ranger.")
                                    : Tr("L'armurerie n'a pas pu les ranger.");
  } else {
    reason = ArmoryRefusalText(verdict.wear_kept_result);
  }
  // Un serveur qui retient des pièces sans dire pourquoi : le compte seul.
  if (reason.empty()) {
    return done + " " +
           BracesFilled(Tr("{} pièce(s) remplacée(s) restée(s) dans l'Inventory."), {kept});
  }
  return done + " " +
         BracesFilled(Tr("{} pièce(s) remplacée(s) restée(s) dans l'Inventory : {}"),
                      {kept, reason});
}

[[nodiscard]] std::string SetDoneText(const ro::sim::ArmoryVerdict& verdict,
                                      const ArmorySubject& subject) {
  const std::string_view set = subject.set_name;
  const std::string count = std::to_string(verdict.count);
  switch (verdict.command) {
    case ArmoryCommand::kSetCreate: {
      std::string text = NamedOrNot(set, Tr("Le set « {} » est créé."), Tr("Le set est créé."));
      if (verdict.remaining > 0) {
        text += " " + BracesFilled(Tr("{} pièce(s) portée(s) n'y entrent pas : l'armurerie les "
                                      "refuse."),
                                   {std::to_string(verdict.remaining)});
      }
      return text;
    }
    case ArmoryCommand::kSetRename:
      return NamedOrNot(set, Tr("Le set s'appelle désormais « {} »."), Tr("Le set est renommé."));
    case ArmoryCommand::kSetCopy:
      if (set.empty() || subject.copy_name.empty()) {
        return BracesFilled(Tr("Le set est copié : {} place(s) reprise(s)."), {count});
      }
      return BracesFilled(Tr("« {} » est copié dans « {} » : {} place(s) reprise(s)."),
                          {set, subject.copy_name, count});
    case ArmoryCommand::kSetDelete:
      return NamedOrNot(set, Tr("Le set « {} » est supprimé ; aucune pièce ne l'est."),
                        Tr("Le set est supprimé ; aucune pièce ne l'est."));
    case ArmoryCommand::kSetPlace:
      if (subject.piece_name.empty() || set.empty()) {
        return Tr("La pièce prend sa place dans le set.");
      }
      return BracesFilled(Tr("« {} » prend sa place dans « {} »."), {subject.piece_name, set});
    case ArmoryCommand::kSetClear:
      return NamedOrNot(set, Tr("Une place est libérée dans « {} »."), Tr("La place est libérée."));
    case ArmoryCommand::kSetTake:
      return WithLeft(NamedOrNot(set, Tr("« {} » : {} pièce(s) prise(s) dans l'Inventory."),
                                 Tr("{} pièce(s) prise(s) dans l'Inventory."), count),
                      verdict.remaining);
    case ArmoryCommand::kSetWear:
      return WithKept(WithLeft(NamedOrNot(set, Tr("« {} » est porté : {} pièce(s) habillée(s)."),
                                          Tr("Le set est porté : {} pièce(s) habillée(s)."), count),
                               verdict.remaining),
                      verdict);
    case ArmoryCommand::kSetStore:
      return WithLeft(NamedOrNot(set, Tr("« {} » : {} pièce(s) rangée(s) dans l'armurerie."),
                                 Tr("{} pièce(s) rangée(s) dans l'armurerie."), count),
                      verdict.remaining);
    default:
      return {};
  }
}

// UN REFUS DE LA GARDE-ROBE qui ne se dit pas comme pour une pièce : le même
// verdict y a un autre sens. Rien pour les autres.
[[nodiscard]] std::string WardrobeRefusal(const ro::sim::ArmoryVerdict& verdict) {
  switch (verdict.result) {
    case ArmoryResult::kBadPlace:
      return Tr("Ce look ne se porte pas à cette place.");
    case ArmoryResult::kBound:
      return Tr("Cette pièce est déjà liée : elle ne débloque aucun look.");
    case ArmoryResult::kRental:
      return Tr("Une pièce en location ne débloque aucun look.");
    case ArmoryResult::kPieceAway:
      return Tr("Seule une pièce rangée débloque son look : celle-ci est sortie.");
    default:
      return {};
  }
}

// CE QUE DIT LE VERDICT D'UN PORT, D'UN RETRAIT OU D'UN DÉBLOCAGE.
[[nodiscard]] ArmoryNotice WardrobeNotice(const ro::sim::ArmoryVerdict& verdict,
                                          const ArmorySubject& subject) {
  if (verdict.result != ArmoryResult::kOk) {
    std::string reason = WardrobeRefusal(verdict);
    if (reason.empty()) {
      reason = ArmoryRefusalText(verdict.result);
    }
    const std::string_view named =
        verdict.command == ArmoryCommand::kLookUnlock ? subject.piece_name : subject.look_name;
    return ArmoryNotice{.text = Named(named, std::move(reason)), .tone = ArmoryTone::kRefusal};
  }
  const bool changed = verdict.count != 0;
  switch (verdict.command) {
    case ArmoryCommand::kLookWear:
      return ArmoryNotice{
          .text = changed ? BracesFilled(Tr("« {} » est porté : {}."),
                                         {subject.look_name, subject.place_name})
                          : BracesFilled(Tr("« {} » y était déjà porté."), {subject.look_name})};
    case ArmoryCommand::kLookRemove:
      return ArmoryNotice{
          .text = changed
                      ? BracesFilled(Tr("{} : le look est retiré."), {subject.place_name})
                      : BracesFilled(Tr("{} : aucun look n'y était porté."), {subject.place_name})};
    case ArmoryCommand::kLookUnlock:
      return ArmoryNotice{
          .text = BracesFilled(Tr("« {} » est liée au compte : son look est débloqué pour tous vos "
                                  "personnages."),
                               {subject.piece_name})};
    default:
      return {};
  }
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
      return Tr("L'armurerie n'est pas ouverte : « Réessayer » la rouvre.");
    case ArmoryResult::kBusy:
      return Tr(
          "Impossible pendant un échange, une échoppe, un courrier en cours de rédaction, avec "
          "un storage ouvert ou sous un statut qui interdit d'agir.");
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
      return Tr("L'armurerie n'a plus de place pour les pièces.");
    case ArmoryResult::kCostumesFull:
      return Tr("L'armurerie n'a plus de place pour les costumes.");
    case ArmoryResult::kDuplicate:
      return Tr(
          "Cette pièce existe déjà ailleurs : le geste est refusé pour ne pas la "
          "dédoubler.");
    case ArmoryResult::kNoPiece:
      return Tr("Cette pièce n'est plus dans l'armurerie.");
    case ArmoryResult::kPieceAway:
      return Tr("Cette pièce est sortie par un autre personnage.");
    case ArmoryResult::kInventoryFull:
      return Tr("Votre Inventory est plein.");
    case ArmoryResult::kOverweight:
      return Tr("Vous portez trop de poids pour la prendre.");
    case ArmoryResult::kItemGone:
      return Tr(
          "Cet item n'est plus là : sa case de l'Inventory est vide, ou il n'existe plus sur le "
          "serveur.");
    case ArmoryResult::kUnavailable:
      return Tr("L'armurerie est indisponible pour le moment : réessayez dans un instant.");
    case ArmoryResult::kTooFast:
      return Tr("Doucement : attendez un instant avant le geste suivant.");
    case ArmoryResult::kNotInBag:
      return Tr("Cette pièce n'est pas dans votre Inventory.");
    case ArmoryResult::kAlreadyStored:
      return Tr("Cette pièce est déjà rangée.");
    case ArmoryResult::kEquipLocked:
      return Tr("Votre personnage ne peut pas changer d'équipement en ce moment : rien n'a bougé.");
    case ArmoryResult::kNoSet:
      return Tr("Ce set n'existe plus.");
    case ArmoryResult::kSetsFull:
      return Tr("Le nombre maximal de sets est atteint : supprimez-en un d'abord.");
    case ArmoryResult::kBadName:
      return Tr("Ce nom de set est refusé : vide, ou fait de blancs et de caractères invisibles.");
    case ArmoryResult::kBadPlace:
      return Tr("Cette pièce ne se porte pas à cette place.");
    case ArmoryResult::kSetLocked:
      return Tr(
          "Ce set est verrouillé : déverrouillez-le pour changer ses places, son nom, ou le "
          "supprimer.");
    case ArmoryResult::kNoUniqueId:
      return Tr(
          "Cette pièce n'a pas d'identifiant et ne peut pas être rangée dans l'armurerie. "
          "Passez-la par le storage et reprenez-la, puis réessayez.");
    case ArmoryResult::kLookNotAcquired:
      return Tr("Ce look n'est pas débloqué pour votre compte.");
    case ArmoryResult::kLookJob:
      return Tr("Le job de votre personnage ne permet aucun costume de ce look.");
    case ArmoryResult::kLookNotInAlbum:
      return Tr("Ce costume n'est d'aucun look de la collection.");
    case ArmoryResult::kLookAlready:
      return Tr("Ce look est déjà débloqué : la pièce n'a pas été liée.");
  }
  return BracesFilled(Tr("L'armurerie a refusé ce geste (code {})."),
                      {std::to_string(static_cast<unsigned>(result))});
}

ArmoryNotice ArmoryVerdictNotice(const ro::sim::ArmoryVerdict& verdict,
                                 const ArmorySubject& subject) {
  if (ro::net::ArmoryIsWardrobeCommand(verdict.command)) {
    return WardrobeNotice(verdict, subject);
  }
  const bool of_set = ro::sim::ArmoryIsSetCommand(verdict.command);
  if (verdict.result != ArmoryResult::kOk && subject.after_deposit &&
      verdict.command == ArmoryCommand::kSetPlace) {
    return ArmoryPlaceAfterDepositNotice(subject.piece_name, subject.set_name,
                                         ArmoryRefusalText(verdict.result));
  }
  if (verdict.result == ArmoryResult::kOk && verdict.command == ArmoryCommand::kDeposit &&
      !subject.unplaced_reason.empty()) {
    return ArmoryPlaceAfterDepositNotice(subject.piece_name, subject.set_name,
                                         subject.unplaced_reason);
  }
  if (verdict.result != ArmoryResult::kOk) {
    return ArmoryNotice{.text = Named(of_set ? subject.set_name : subject.piece_name,
                                      ArmoryRefusalText(verdict.result)),
                        .tone = ArmoryTone::kRefusal};
  }
  if (of_set) {
    return ArmoryNotice{.text = SetDoneText(verdict, subject)};
  }
  const std::string_view piece_name = subject.piece_name;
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
    default:
      return {};
  }
}

ArmoryNotice ArmoryPlaceAfterDepositNotice(std::string_view piece_name, std::string_view set_name,
                                           std::string_view reason) {
  return ArmoryNotice{.text = BracesFilled(Tr("« {} » est rangée dans l'armurerie, mais n'a pas "
                                              "pu prendre sa place dans « {} » : {}"),
                                           {piece_name, set_name, reason}),
                      .tone = ArmoryTone::kRefusal};
}

ArmoryNotice ArmoryGroupNotice(const ro::sim::ArmoryBatchTally& tally, bool running,
                               std::string_view refused_name, std::string_view stop_reason) {
  const bool take = tally.command == ArmoryCommand::kWithdrawMany;
  const std::string done = std::to_string(tally.done);
  const std::string asked = std::to_string(tally.asked);
  if (running) {
    return ArmoryNotice{.text = BracesFilled(take ? Tr("Prise en cours : {} / {} pièce(s)...")
                                                  : Tr("Rangement en cours : {} / {} pièce(s)..."),
                                             {done, asked})};
  }
  std::string text =
      tally.done == tally.asked
          ? BracesFilled(take ? Tr("{} pièce(s) prise(s).") : Tr("{} pièce(s) rangée(s)."), {done})
          : BracesFilled(
                take ? Tr("{} pièce(s) prise(s) sur {}.") : Tr("{} pièce(s) rangée(s) sur {}."),
                {done, asked});
  if (tally.first_refusal != ArmoryResult::kOk) {
    const std::string reason = ArmoryRefusalText(tally.first_refusal);
    text += " ";
    text += refused_name.empty()
                ? reason
                : BracesFilled(Tr("Première refusée, « {} » : {}"), {refused_name, reason});
    // L'ARRÊT QUE LE PREMIER REFUS MASQUAIT se dit à sa suite.
    // Un arrêt d'ici — plus de réponse, envoi impossible — se dit de même.
    if (tally.stop_refusal != ArmoryResult::kOk && tally.stop_refusal != tally.first_refusal) {
      text += " ";
      text += BracesFilled(Tr("Groupe arrêté : {}"), {ArmoryRefusalText(tally.stop_refusal)});
    } else if (tally.stop_refusal == ArmoryResult::kOk && !stop_reason.empty()) {
      text += " ";
      text += BracesFilled(Tr("Groupe arrêté : {}"), {stop_reason});
    }
  } else if (tally.stop_refusal != ArmoryResult::kOk) {
    // ARRÊTÉ SANS REFUS AVANT LUI : l'arrêt se dit seul.
    text += " ";
    text += BracesFilled(Tr("Groupe arrêté : {}"), {ArmoryRefusalText(tally.stop_refusal)});
  } else if (!stop_reason.empty()) {
    text += " ";
    text += stop_reason;
  }
  return ArmoryNotice{.text = std::move(text),
                      .tone = tally.not_done > 0 ? ArmoryTone::kRefusal : ArmoryTone::kDone};
}

std::string ArmoryGroupUnansweredText() {
  return Tr(
      "Le serveur n'a pas répondu à temps. Une partie a pu se faire quand même : ce "
      "compte peut être trop bas, la liste de l'armurerie fait foi.");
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

ArmoryNotice ArmoryUnwornSummary(const ArmoryUnwornTally& tally) {
  const auto at = [](ro::sim::ArmoryShelf shelf) { return ro::sim::ArmoryShelfRank(shelf); };
  const int pieces = tally.stored[at(ro::sim::ArmoryShelf::kPieces)];
  const int costumes = tally.stored[at(ro::sim::ArmoryShelf::kCostumes)];
  const int pieces_left = tally.left[at(ro::sim::ArmoryShelf::kPieces)];
  const int costumes_left = tally.left[at(ro::sim::ArmoryShelf::kCostumes)];
  if (pieces + costumes + pieces_left + costumes_left == 0) {
    return ArmoryUnwornText(0, false);
  }
  std::string text;
  if (pieces > 0 && costumes > 0) {
    text = BracesFilled(Tr("{} pièce(s) et {} costume(s) rangés dans l'armurerie."),
                        {std::to_string(pieces), std::to_string(costumes)});
  } else if (costumes > 0) {
    text = BracesFilled(Tr("{} costume(s) rangé(s) dans l'armurerie."), {std::to_string(costumes)});
  } else if (pieces > 0) {
    text = ArmoryUnwornText(pieces, false).text;
  }
  // CE QUE CHAQUE PLAFOND A RETENU, après ce qui est entré.
  const auto then = [&text](std::string part) {
    text += text.empty() ? std::move(part) : " " + part;
  };
  if (pieces_left > 0) {
    then(BracesFilled(Tr("{} pièce(s) reste(nt) dans l'Inventory : l'armurerie n'a plus de "
                         "place pour les pièces."),
                      {std::to_string(pieces_left)}));
  }
  if (costumes_left > 0) {
    then(BracesFilled(Tr("{} costume(s) reste(nt) dans l'Inventory : l'armurerie n'a plus "
                         "de place pour les costumes."),
                      {std::to_string(costumes_left)}));
  }
  return ArmoryNotice{
      .text = std::move(text),
      .tone = pieces_left + costumes_left > 0 ? ArmoryTone::kRefusal : ArmoryTone::kDone};
}

ArmoryNotice ArmoryLooksOpenedNotice(std::span<const std::string> names, std::size_t untold) {
  if (names.size() == 1 && untold == 0) {
    return ArmoryNotice{.text =
                            BracesFilled(Tr("Nouveau dans la collection : {}."), {names.front()})};
  }
  std::string listed;
  const std::size_t shown = std::min(names.size(), kArmoryLookNamesShown);
  for (std::size_t rank = 0; rank < shown; ++rank) {
    if (rank > 0) {
      listed += ", ";
    }
    listed += names[rank];
  }
  if (const std::size_t others = names.size() - shown + untold; others > 0) {
    listed = BracesFilled(Tr("{} et {} autres"), {listed, std::to_string(others)});
  }
  return ArmoryNotice{.text = BracesFilled(Tr("Nouveaux dans la collection : {}."), {listed})};
}

std::string ArmoryNewSetName(int rank) {
  return BracesFilled(Tr("Set {}"), {std::to_string(rank)});
}

std::string ArmoryLocalRefusalText(ArmoryLocalRefusal refusal) {
  switch (refusal) {
    case ArmoryLocalRefusal::kNotServed:
      return Tr("Ce serveur ne sert pas l'armurerie.");
    case ArmoryLocalRefusal::kRulesPending:
      return Tr("Les règles du serveur ne sont pas encore arrivées : réessayez dans un instant.");
    case ArmoryLocalRefusal::kAlreadyAsked:
      return Tr("Ce geste attend déjà la réponse du serveur.");
    case ArmoryLocalRefusal::kUnwornRunning:
      return Tr("Le rangement de l'équipement non porté est déjà en cours.");
    case ArmoryLocalRefusal::kGroupRunning:
      return Tr("Un geste groupé est déjà en cours : attendez qu'il finisse.");
    case ArmoryLocalRefusal::kNotSent:
      return Tr("La demande n'a pas pu partir : la connexion au serveur est coupée.");
    case ArmoryLocalRefusal::kEmptySetName:
      return Tr("Un set a besoin d'un nom.");
    case ArmoryLocalRefusal::kNoAnswer:
      return Tr("Le serveur n'a pas répondu à temps : réessayez dans un instant.");
    case ArmoryLocalRefusal::kNotChosenItem:
      return Tr("Ce n'est pas l'item choisi pour cette place.");
    case ArmoryLocalRefusal::kUnreadableList:
      return Tr(
          "Le serveur envoie l'armurerie dans un format que ce client ne lit pas : "
          "le client doit être mis à jour.");
    case ArmoryLocalRefusal::kUnreadableJournal:
      return Tr("Une page du journal n'a pas pu se lire : actualisez pour la redemander.");
  }
  return {};
}

}  // namespace moonclient
