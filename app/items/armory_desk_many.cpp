// LE GESTE GROUPÉ DU BUREAU : prendre ou ranger toute une ligne groupée. Le
// groupe vit dans `sim::Armory` (`ArmoryBatch`) ; le bureau le commence avec
// les noms de ses pièces, envoie chaque commande quand elle est due, et dit
// sa marche puis son bilan.

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ro/net/armory.h"
#include "ro/sim/armory.h"
#include "ro/sim/armory_batch.h"
#include "ro/sim/world.h"

#include "items/armory_desk.h"
#include "items/armory_words.h"

namespace moonclient {

using ro::sim::ArmoryCommand;
using ro::sim::ArmoryResult;

void ArmoryDesk::StartGroup(const ro::ui::ArmoryWindowAction& asked, const ro::sim::World& world,
                            std::uint32_t now_ms) {
  const ArmoryCommand command = asked.verb == ro::ui::ArmoryVerb::kWithdrawMany
                                    ? ArmoryCommand::kWithdrawMany
                                    : ArmoryCommand::kDepositMany;
  if (!Served(world)) {
    Refuse(UnservedRefusal(world), now_ms);
    return;
  }
  if (armory_.batch().running()) {
    Refuse(ArmoryLocalRefusal::kGroupRunning, now_ms);
    return;
  }
  // LES NOMS ET LES OBJETS AU DÉPART : une pièce faite quitte la liste ou le
  // sac avant le bilan, et une place du sac se revérifie avant de partir.
  std::vector<GroupEntry> named;
  std::vector<std::uint32_t> entries;
  for (const std::uint32_t entry : asked.entries) {
    if (command == ArmoryCommand::kWithdrawMany) {
      const ro::sim::ArmoryPiece* const piece = armory_.Find(entry);
      if (piece == nullptr) {
        continue;
      }
      named.push_back(GroupEntry{.entry = entry,
                                 .item_id = piece->item.item_id,
                                 .name = ArmoryPieceName(piece->item, tables_)});
    } else {
      const ro::sim::InventoryItem* const item =
          world.inventory().Find(static_cast<std::uint16_t>(entry));
      if (item == nullptr) {
        continue;
      }
      named.push_back(GroupEntry{
          .entry = entry, .item_id = item->item_id, .name = ArmoryPieceName(*item, tables_)});
    }
    entries.push_back(entry);
  }
  if (!armory_.StartBatch(command, std::move(entries))) {
    return;
  }
  group_ = std::move(named);
  group_finished_seen_ = armory_.batch().finished_revision();
  Report(ArmoryGroupNotice(armory_.batch().tally(), true, {}, {}), now_ms);
}

void ArmoryDesk::PumpGroup(ro::net::Connection& link, const ro::sim::World& world,
                           std::uint32_t now_ms) {
  std::optional<ro::sim::ArmoryBatchChunk> due = armory_.batch().Due(now_ms);
  if (!due.has_value()) {
    return;
  }
  // UNE PLACE DU SAC QUI NE TIENT PLUS L'OBJET CHOISI ne part pas : elle
  // rangerait autre chose.
  if (due->command == ArmoryCommand::kDepositMany) {
    for (const std::uint32_t entry : due->entries) {
      const ro::sim::InventoryItem* const item =
          world.inventory().Find(static_cast<std::uint16_t>(entry));
      const auto chosen = std::ranges::find(group_, entry, &GroupEntry::entry);
      if (item == nullptr || chosen == group_.end() || item->item_id != chosen->item_id) {
        armory_.SkipBatchEntry(entry, ArmoryResult::kItemGone);
      }
    }
    due = armory_.batch().Due(now_ms);
    if (!due.has_value()) {
      return;
    }
  }
  if (Send(
          ro::net::ArmoryRequest{
              .command = due->command, .arg = due->request_no, .entries = std::move(due->entries)},
          {}, link, world, now_ms)) {
    armory_.NoteBatchSent(due->request_no, now_ms);
    return;
  }
  armory_.AbortBatch();
  ReportGroupIfDone(now_ms, ArmoryLocalRefusalText(ArmoryLocalRefusal::kNotSent));
}

void ArmoryDesk::ReportGroupIfDone(std::uint32_t now_ms, std::string_view stop_reason) {
  const ro::sim::ArmoryBatch& batch = armory_.batch();
  if (batch.running() || batch.finished_revision() == group_finished_seen_) {
    return;
  }
  group_finished_seen_ = batch.finished_revision();
  const ro::sim::ArmoryBatchTally& tally = batch.tally();
  const auto refused = std::ranges::find(group_, tally.first_refused_entry, &GroupEntry::entry);
  Report(ArmoryGroupNotice(
             tally, false,
             refused != group_.end() ? std::string_view(refused->name) : std::string_view(),
             stop_reason),
         now_ms);
  group_.clear();
}

void ArmoryDesk::ReportGroupStep(std::uint32_t now_ms) {
  if (armory_.batch().running()) {
    Report(ArmoryGroupNotice(armory_.batch().tally(), true, {}, {}), now_ms);
  } else {
    ReportGroupIfDone(now_ms, {});
  }
}

}  // namespace moonclient
