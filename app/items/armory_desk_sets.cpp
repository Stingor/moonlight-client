// Les gestes d'un set : ce qui part pour chacun, et le nom d'un set neuf.
// Voir `armory_desk.h`.

#include <algorithm>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "ro/net/armory.h"
#include "ro/sim/armory.h"
#include "ro/ui/armory_set_model.h"
#include "ro/ui/armory_window.h"

#include "items/armory_desk.h"
#include "items/armory_words.h"

namespace moonclient {
namespace {

using ro::sim::ArmoryCommand;
using ro::ui::ArmoryVerb;

// LE NOM D'UN SET NEUF se cherche parmi ces rangs au plus : un catalogue de
// langue qui ne laisse pas de place au rang donnerait le même nom à chacun.
constexpr int kNewSetNameTries = 100;
// Le nom de repli, hors catalogue et en ASCII, quand aucun rang ne donne un
// nom libre : ce préfixe, puis le rang.
constexpr std::string_view kFallbackSetPrefix = "Set ";

}  // namespace

void ArmoryDesk::SendSetGesture(const ro::ui::ArmoryWindowAction& asked, ro::net::Connection& link,
                                const ro::sim::World& world, std::uint32_t now_ms,
                                const std::string& piece_name, bool after_deposit) {
  using ro::net::ArmoryRequest;
  const std::uint16_t set_no = asked.set_no;
  ArmorySubject subject{.set_name = SetName(set_no), .after_deposit = after_deposit};
  const std::uint32_t place_arg = ro::sim::ArmorySetArg(
      set_no, ro::sim::ArmorySetSlot(ArmorySetLayerOf(asked.layer), asked.place));
  switch (asked.verb) {
    case ArmoryVerb::kCreateSet: {
      // UN SET NEUF PORTE UN NOM D'USINE, que le joueur change ensuite : le
      // serveur refuse un nom vide.
      std::string name = NewSetName();
      const std::uint32_t arg = static_cast<std::uint32_t>(ArmorySetLayerOf(asked.layer)) |
                                (asked.from_worn ? ro::sim::kArmorySetFromWorn : 0U);
      subject.set_name = name;
      Send(
          ArmoryRequest{
              .command = ArmoryCommand::kSetCreate, .arg = arg, .set_name = std::move(name)},
          std::move(subject), link, world, now_ms);
      return;
    }
    case ArmoryVerb::kRenameSet: {
      std::string name = ro::ui::ClampArmorySetName(asked.set_name);
      if (name.empty()) {
        Refuse(ArmoryLocalRefusal::kEmptySetName, now_ms);
        return;
      }
      // Le verdict se dit au NOUVEAU nom : c'est lui que le joueur a écrit.
      subject.set_name = name;
      Send(
          ArmoryRequest{
              .command = ArmoryCommand::kSetRename, .arg = set_no, .set_name = std::move(name)},
          std::move(subject), link, world, now_ms);
      return;
    }
    case ArmoryVerb::kCopySet: {
      std::string name = ro::ui::ClampArmorySetName(asked.set_name);
      if (name.empty()) {
        Refuse(ArmoryLocalRefusal::kEmptySetName, now_ms);
        return;
      }
      // Le verdict se dit au nom du set copié et à celui de sa copie.
      subject.copy_name = name;
      Send(
          ArmoryRequest{
              .command = ArmoryCommand::kSetCopy, .arg = set_no, .set_name = std::move(name)},
          std::move(subject), link, world, now_ms);
      return;
    }
    case ArmoryVerb::kDeleteSet:
      Send(ArmoryRequest{.command = ArmoryCommand::kSetDelete, .arg = set_no}, std::move(subject),
           link, world, now_ms);
      return;
    case ArmoryVerb::kSetPlace:
      subject.piece_name = PieceName(asked.piece_no);
      if (subject.piece_name.empty()) {
        subject.piece_name = piece_name;
      }
      Send(
          ArmoryRequest{
              .command = ArmoryCommand::kSetPlace, .arg = place_arg, .piece_no = asked.piece_no},
          std::move(subject), link, world, now_ms);
      return;
    case ArmoryVerb::kClearPlace:
      Send(ArmoryRequest{.command = ArmoryCommand::kSetClear, .arg = place_arg}, std::move(subject),
           link, world, now_ms);
      return;
    case ArmoryVerb::kTakeSet:
      Send(ArmoryRequest{.command = ArmoryCommand::kSetTake, .arg = set_no}, std::move(subject),
           link, world, now_ms);
      return;
    case ArmoryVerb::kWearSet:
      // D9 : la case de la fiche, que le réglage du joueur pose à chaque entrée
      // en jeu, dit où vont les pièces que le set remplace.
      Send(
          ArmoryRequest{
              .command = ArmoryCommand::kSetWear,
              .arg = set_no | (asked.store_replaced ? ro::sim::kArmorySetWearStoresReplaced : 0U)},
          std::move(subject), link, world, now_ms);
      return;
    case ArmoryVerb::kStoreSet:
      Send(ArmoryRequest{.command = ArmoryCommand::kSetStore, .arg = set_no}, std::move(subject),
           link, world, now_ms);
      return;
    // LA MARQUE ET LE VERROU partent ensemble : l'un des deux reste tel quel.
    case ArmoryVerb::kStyleSet:
      Send(ArmoryRequest{.command = ArmoryCommand::kSetStyle,
                         .arg = ro::sim::ArmorySetStyleArg(set_no, asked.color, asked.locked)},
           std::move(subject), link, world, now_ms);
      return;
    // LE DÉPLACEMENT NE BOUGE RIEN ICI : les trames des sets renumérotés
    // rangent la grille.
    case ArmoryVerb::kMoveSet:
      Send(ArmoryRequest{.command = ArmoryCommand::kSetMove,
                         .arg = ro::sim::ArmorySetMoveArg(set_no, asked.before_set_no)},
           std::move(subject), link, world, now_ms);
      return;
    default:
      return;
  }
}

void ArmoryDesk::FollowCopy(ro::ui::ArmoryWindowState& state) {
  const std::optional<CopyMade> made = std::exchange(copy_made_, std::nullopt);
  // LE JOUEUR EST AILLEURS — fenêtre fermée, autre onglet, autre fiche : la
  // copie l'attend dans la grille.
  if (!made.has_value() || !state.open || state.tab != ro::ui::ArmoryTab::kSets ||
      state.open_set != made->source_no) {
    return;
  }
  state.open_set = made->copy_no;
  state.renaming = false;
  state.copying = false;
}

std::string ArmoryDesk::NewSetName() const {
  const std::span<const ro::sim::ArmorySet> sets = armory_.sets();
  const auto taken = [sets](const std::string& name) {
    return name.empty() || std::ranges::any_of(sets, [&name](const ro::sim::ArmorySet& set) {
             return set.name == name;
           });
  };
  const int first_rank = static_cast<int>(sets.size()) + 1;
  for (int rank = first_rank; rank < first_rank + kNewSetNameTries; ++rank) {
    std::string name = ro::ui::ClampArmorySetName(ArmoryNewSetName(rank));
    if (!taken(name)) {
      return name;
    }
  }
  // LE REPLI, HORS CATALOGUE : un nom distinct par rang, et un rang de plus
  // qu'il n'y a de sets en laisse toujours un de libre.
  const int last_rank = first_rank + static_cast<int>(sets.size());
  std::string name;
  for (int rank = first_rank; rank <= last_rank; ++rank) {
    name = std::string(kFallbackSetPrefix) + std::to_string(rank);
    if (!taken(name)) {
      break;
    }
  }
  return name;
}

}  // namespace moonclient
