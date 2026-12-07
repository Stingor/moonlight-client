#include "ro/sim/armory_journal.h"

#include <algorithm>
#include <utility>

namespace ro::sim {
namespace {

[[nodiscard]] constexpr bool StaffAction(std::uint8_t action) noexcept {
  return action == static_cast<std::uint8_t>(ArmoryLogAction::kStaffRestore) ||
         action == static_cast<std::uint8_t>(ArmoryLogAction::kStaffRestored) ||
         action == static_cast<std::uint8_t>(ArmoryLogAction::kStaffSettle);
}

}  // namespace

bool ArmoryLogByStaff(const ArmoryLogLine& line) noexcept {
  return StaffAction(line.action) || StaffAction(line.cause);
}

void ArmoryJournal::NoteAsked(std::uint64_t before) noexcept {
  asked_before_ = before;
  asking_ = true;
}

void ArmoryJournal::ReceivePage(std::vector<ArmoryLogLine> lines) {
  if (!asking_) {
    return;
  }
  if (asked_before_ == 0) {
    lines_ = std::move(lines);
  } else {
    // UNE LIGNE QUI NE PRÉCÈDE PAS la plus ancienne lue serait un doublon.
    const std::uint64_t oldest = oldest_cursor();
    for (ArmoryLogLine& line : lines) {
      if (oldest == 0 || line.cursor < oldest) {
        lines_.push_back(std::move(line));
      }
    }
  }
  ++revision_;
}

void ArmoryJournal::ReceiveVerdict(bool done, std::uint16_t remaining) {
  if (!asking_) {
    return;
  }
  asking_ = false;
  if (done) {
    read_ = true;
    more_ = remaining != 0;
  }
  ++revision_;
}

void ArmoryJournal::Forget() {
  lines_.clear();
  asked_before_ = 0;
  asking_ = false;
  read_ = false;
  more_ = false;
  ++revision_;
}

std::uint64_t ArmoryJournal::oldest_cursor() const noexcept {
  return lines_.empty() ? 0 : lines_.back().cursor;
}

}  // namespace ro::sim
