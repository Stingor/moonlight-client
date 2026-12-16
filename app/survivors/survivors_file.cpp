#include "survivors/survivors_file.h"

#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "ro/core/byte_reader.h"
#include "ro/core/byte_writer.h"
#include "ro/core/file_write.h"
#include "ro/core/log.h"
#include "ro/core/utf8_path.h"

#include "game/save_folder.h"

namespace moonclient {
namespace {

constexpr std::string_view kEndingSignature = "MSVE";
// La version 1 s'arrête aux Zeny ; elle se lit encore, en partie libre, sans
// carte tombée ni glaçage. La version 2 s'arrête aux glaçages ; elle se lit
// encore, hors coop.
constexpr std::uint16_t kFirstEndingVersion = 1;
constexpr std::uint16_t kBoardEndingVersion = 2;
constexpr std::uint16_t kCoopEndingVersion = 3;
constexpr std::uint16_t kEndingVersion = 4;
// La taille écrite d'une entrée de récapitulatif (id u16, valeur u64), d'une
// carte portée (id u16, niveau u8) et d'une carte tombée (id u16) : une liste
// annoncée plus longue que les octets restants est refusée, sans rien
// réserver.
constexpr std::size_t kCountBytes = sizeof(std::uint16_t) + sizeof(std::uint64_t);
constexpr std::size_t kCardBytes = sizeof(std::uint16_t) + sizeof(std::uint8_t);
constexpr std::size_t kFoundCardBytes = sizeof(std::uint16_t);

void WriteCounts(ro::core::ByteWriter& out, const std::vector<ro::sim::SurvivorsCount>& counts) {
  out.U16(static_cast<std::uint16_t>(counts.size()));
  for (const ro::sim::SurvivorsCount& count : counts) {
    out.U16(count.id);
    out.U64(count.value);
  }
}

[[nodiscard]] bool ReadCounts(ro::core::ByteReader& in,
                              std::vector<ro::sim::SurvivorsCount>& counts) {
  const std::size_t announced = in.U16();
  if (announced * kCountBytes > in.remaining()) return false;
  counts.reserve(announced);
  for (std::size_t index = 0; index < announced; ++index) {
    const std::uint16_t id = in.U16();
    counts.push_back(ro::sim::SurvivorsCount{.id = id, .value = in.U64()});
  }
  return in.ok();
}

[[nodiscard]] ro::core::Result<std::vector<std::uint8_t>> ReadBytes(
    const std::filesystem::path& path) {
  std::error_code missing;
  if (!std::filesystem::exists(path, missing)) {
    return ro::core::Fail(ro::core::ErrorCode::kNotFound, ro::core::Utf8FromPath(path));
  }
  // Le flux s'ouvre par le chemin large : un dossier hors de la page ANSI
  // resterait introuvable par un nom étroit.
  std::ifstream stream(path, std::ios::binary);
  if (!stream) return ro::core::Fail(ro::core::ErrorCode::kIoFailure, ro::core::Utf8FromPath(path));
  return std::vector<std::uint8_t>{std::istreambuf_iterator<char>(stream),
                                   std::istreambuf_iterator<char>()};
}

[[nodiscard]] ro::core::Result<void> WriteBytes(const std::filesystem::path& path,
                                                const std::vector<std::uint8_t>& bytes) {
  return ro::core::WriteFileAtomically(
      path, std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
}

// Le nom d'un journal en attente : trois nombres décimaux séparés par ce signe.
constexpr char kPendingNameSeparator = '_';
constexpr std::size_t kPendingNameParts = 3;
constexpr int kDecimal = 10;

[[nodiscard]] bool IsUnsignedDecimal(std::string_view part) noexcept {
  return !part.empty() && part.find_first_not_of("0123456789") == std::string_view::npos;
}

// L'heure du jeton que dit le nom `<personnage>_<jeton>_<heure du jeton>` ;
// rien pour un nom d'une autre forme.
[[nodiscard]] std::optional<std::int64_t> IssuedAtOfPendingName(std::string_view stem) {
  std::array<std::string_view, kPendingNameParts> parts;
  std::size_t from = 0;
  for (std::size_t index = 0; index < kPendingNameParts; ++index) {
    const bool last = index + 1 == kPendingNameParts;
    const std::size_t at = last ? std::string_view::npos : stem.find(kPendingNameSeparator, from);
    if (!last && at == std::string_view::npos) return std::nullopt;
    parts[index] = stem.substr(from, last ? at : at - from);
    from = at + 1;
  }
  if (!IsUnsignedDecimal(parts[0]) || !IsUnsignedDecimal(parts[1])) return std::nullopt;
  std::int64_t issued_at = 0;
  const std::string_view last = parts[2];
  const std::from_chars_result read =
      std::from_chars(last.data(), last.data() + last.size(), issued_at, kDecimal);
  if (read.ec != std::errc{} || read.ptr != last.data() + last.size()) return std::nullopt;
  return issued_at;
}

}  // namespace

std::filesystem::path SurvivorsSavePath(const std::filesystem::path& client_root,
                                        std::string_view file_name) {
  return client_root / ro::core::PathFromUtf8(kSaveFolder) /
         ro::core::PathFromUtf8(kSurvivorsSaveFolder) / ro::core::PathFromUtf8(file_name);
}

std::vector<std::uint8_t> EncodeSurvivorsEnding(const SurvivorsEnding& ending) {
  std::vector<std::uint8_t> bytes;
  ro::core::ByteWriter out(bytes);
  out.Text(kEndingSignature);
  out.U16(kEndingVersion);
  out.U16(ending.class_id);
  const ro::sim::SurvivorsTally& tally = ending.tally;
  out.U32(tally.survived_steps);
  out.U32(tally.kills);
  out.U16(tally.boss_kills);
  out.U32(tally.kill_points);
  out.U16(tally.level);
  out.U32(tally.exp_total);
  out.I32(tally.hp_left);
  out.U64(tally.damage_dealt);
  out.U32(tally.gems_gathered);
  out.U16(tally.foes_alive);
  out.U8(static_cast<std::uint8_t>(tally.outcome));
  out.U16(tally.elite_kills);
  out.U16(tally.chests_opened);
  out.U16(tally.evolutions);
  WriteCounts(out, ending.recap.kills_by_foe);
  WriteCounts(out, ending.recap.damage_by_skill);
  out.U8(static_cast<std::uint8_t>(ending.cards.size()));
  for (const ro::sim::OwnedCard& card : ending.cards) {
    out.U16(card.card_item_id);
    out.U8(card.level);
  }
  out.U32(ending.zeny);
  out.U8(static_cast<std::uint8_t>(ending.board.kind));
  out.I32(ending.board.week.year);
  out.U8(ending.board.week.week);
  out.U16(static_cast<std::uint16_t>(ending.recap.cards_found.size()));
  for (const std::uint16_t card_item_id : ending.recap.cards_found) out.U16(card_item_id);
  out.U64(ending.recap.chills);
  out.U8(ending.board.coop ? 1 : 0);
  out.U8(ending.own_evolved ? 1 : 0);
  out.U32(tally.night_from_step);
  return bytes;
}

ro::core::Result<SurvivorsEnding> DecodeSurvivorsEnding(std::span<const std::uint8_t> bytes) {
  using ro::core::ErrorCode;
  using ro::core::Fail;
  ro::core::ByteReader in(bytes);
  if (in.FixedString(kEndingSignature.size()) != kEndingSignature) {
    return in.ok() ? Fail(ErrorCode::kBadSignature, "fin de partie : signature")
                   : Fail(ErrorCode::kUnexpectedEnd, "fin de partie : en-tête");
  }
  const std::uint16_t version = in.U16();
  if (version < kFirstEndingVersion || version > kEndingVersion) {
    return in.ok() ? Fail(ErrorCode::kUnsupportedVersion, "fin de partie : version")
                   : Fail(ErrorCode::kUnexpectedEnd, "fin de partie : version");
  }
  SurvivorsEnding ending;
  ending.class_id = in.U16();
  ro::sim::SurvivorsTally& tally = ending.tally;
  tally.survived_steps = in.U32();
  tally.kills = in.U32();
  tally.boss_kills = in.U16();
  tally.kill_points = in.U32();
  tally.level = in.U16();
  tally.exp_total = in.U32();
  tally.hp_left = in.I32();
  tally.damage_dealt = in.U64();
  tally.gems_gathered = in.U32();
  tally.foes_alive = in.U16();
  const std::uint8_t outcome = in.U8();
  tally.elite_kills = in.U16();
  tally.chests_opened = in.U16();
  tally.evolutions = in.U16();
  if (!ReadCounts(in, ending.recap.kills_by_foe) || !ReadCounts(in, ending.recap.damage_by_skill)) {
    return Fail(ErrorCode::kUnexpectedEnd, "fin de partie : récapitulatif");
  }
  const std::size_t card_count = in.U8();
  if (card_count * kCardBytes > in.remaining()) {
    return Fail(ErrorCode::kUnexpectedEnd, "fin de partie : cartes");
  }
  for (std::size_t index = 0; index < card_count; ++index) {
    const std::uint16_t card_item_id = in.U16();
    ending.cards.push_back(ro::sim::OwnedCard{.card_item_id = card_item_id, .level = in.U8()});
  }
  ending.zeny = in.U32();
  std::uint8_t board_kind = 0;
  if (version >= kBoardEndingVersion) {
    board_kind = in.U8();
    ending.board.week.year = in.I32();
    ending.board.week.week = in.U8();
    const std::size_t found_count = in.U16();
    if (found_count * kFoundCardBytes > in.remaining()) {
      return Fail(ErrorCode::kUnexpectedEnd, "fin de partie : cartes tombées");
    }
    ending.recap.cards_found.reserve(found_count);
    for (std::size_t index = 0; index < found_count; ++index) {
      ending.recap.cards_found.push_back(in.U16());
    }
    ending.recap.chills = in.U64();
  }
  if (version >= kCoopEndingVersion) {
    ending.board.coop = in.U8() != 0;
    ending.own_evolved = in.U8() != 0;
  }
  if (version >= kEndingVersion) tally.night_from_step = in.U32();
  if (!in.ok()) return Fail(ErrorCode::kUnexpectedEnd, "fin de partie : tronquée");
  if (board_kind > static_cast<std::uint8_t>(SurvivorsBoardKind::kRanked)) {
    return Fail(ErrorCode::kCorruptData, "fin de partie : tableau inconnu");
  }
  ending.board.kind = static_cast<SurvivorsBoardKind>(board_kind);
  if (outcome > static_cast<std::uint8_t>(ro::sim::SurvivorsOutcome::kAbandoned)) {
    return Fail(ErrorCode::kCorruptData, "fin de partie : issue inconnue");
  }
  tally.outcome = static_cast<ro::sim::SurvivorsOutcome>(outcome);
  if (tally.night_from_step > tally.survived_steps) {
    return Fail(ErrorCode::kCorruptData, "fin de partie : une Nuit d'après la fin");
  }
  if (in.remaining() != 0) return Fail(ErrorCode::kCorruptData, "fin de partie : octets en trop");
  return ending;
}

ro::core::Result<void> SaveLastRun(const std::filesystem::path& client_root,
                                   const ro::sim::SurvivorsJournal& journal) {
  return WriteBytes(SurvivorsSavePath(client_root, kLastRunFileName),
                    ro::sim::EncodeSurvivorsJournal(journal));
}

ro::core::Result<void> SaveInterruptedRun(const std::filesystem::path& client_root,
                                          const ro::sim::SurvivorsJournal& journal,
                                          const SurvivorsEnding& ending) {
  if (auto saved = SaveLastRun(client_root, journal); !saved) return saved;
  return SaveInterruptedEnding(client_root, ending);
}

ro::core::Result<void> SaveInterruptedEnding(const std::filesystem::path& client_root,
                                             const SurvivorsEnding& ending) {
  return WriteBytes(SurvivorsSavePath(client_root, kInterruptedEndingFileName),
                    EncodeSurvivorsEnding(ending));
}

std::optional<SurvivorsEnding> TakeInterruptedEnding(const std::filesystem::path& client_root) {
  const std::filesystem::path path = SurvivorsSavePath(client_root, kInterruptedEndingFileName);
  ro::core::Result<std::vector<std::uint8_t>> bytes = ReadBytes(path);
  if (!bytes) {
    if (bytes.error().code != ro::core::ErrorCode::kNotFound) {
      ro::core::LogWarning("partie interrompue : {}", ro::core::Describe(bytes.error()));
    }
    return std::nullopt;
  }
  std::error_code removed;
  std::filesystem::remove(path, removed);
  ro::core::Result<SurvivorsEnding> ending = DecodeSurvivorsEnding(*bytes);
  if (!ending) {
    ro::core::LogWarning("partie interrompue : {} illisible ({})", ro::core::Utf8FromPath(path),
                         ro::core::Describe(ending.error()));
    return std::nullopt;
  }
  return std::move(*ending);
}

ro::core::Result<ro::sim::SurvivorsJournal> ReadJournalFile(const std::filesystem::path& path) {
  ro::core::Result<std::vector<std::uint8_t>> bytes = ReadBytes(path);
  if (!bytes) return std::unexpected(std::move(bytes.error()));
  return ro::sim::DecodeSurvivorsJournal(*bytes);
}

std::filesystem::path PendingJournalPath(const std::filesystem::path& client_root,
                                         const SurvivorsPendingResult& entry) {
  std::string name = std::to_string(entry.character_id);
  name += kPendingNameSeparator;
  name += std::to_string(entry.ticket);
  name += kPendingNameSeparator;
  name += std::to_string(entry.issued_at_utc_s);
  name += kPendingJournalExtension;
  return SurvivorsSavePath(client_root, kPendingJournalFolder) / ro::core::PathFromUtf8(name);
}

ro::core::Result<void> KeepPendingJournal(const std::filesystem::path& client_root,
                                          const SurvivorsPendingResult& entry,
                                          const std::vector<std::uint8_t>& journal) {
  const std::filesystem::path path = PendingJournalPath(client_root, entry);
  std::error_code missing;
  if (std::filesystem::exists(path, missing)) return {};
  return WriteBytes(path, journal);
}

std::optional<std::vector<std::uint8_t>> LoadPendingJournal(
    const std::filesystem::path& client_root, const SurvivorsPendingResult& entry) {
  const std::filesystem::path path = PendingJournalPath(client_root, entry);
  ro::core::Result<std::vector<std::uint8_t>> bytes = ReadBytes(path);
  if (!bytes) {
    if (bytes.error().code != ro::core::ErrorCode::kNotFound) {
      ro::core::LogWarning("journal en attente : {}", ro::core::Describe(bytes.error()));
    }
    return std::nullopt;
  }
  // Le nom ne dit pas le serveur : le journal n'est celui de l'entrée que s'il
  // en a la taille, la graine et la version de règles.
  const ro::core::Result<ro::sim::SurvivorsJournal> journal =
      ro::sim::DecodeSurvivorsJournal(*bytes);
  if (bytes->size() != entry.components.journal_bytes || !journal ||
      journal->start.seed != entry.seed || journal->ruleset_version != entry.ruleset) {
    ro::core::LogWarning("journal en attente : {} n'est pas celui de sa partie",
                         ro::core::Utf8FromPath(path));
    return std::nullopt;
  }
  return std::move(*bytes);
}

void DropPendingJournal(const std::filesystem::path& client_root,
                        const SurvivorsPendingResult& entry) {
  std::error_code removed;
  std::filesystem::remove(PendingJournalPath(client_root, entry), removed);
}

std::size_t PrunePendingJournals(const std::filesystem::path& client_root, std::int64_t now_utc_s) {
  const std::filesystem::path folder = SurvivorsSavePath(client_root, kPendingJournalFolder);
  std::error_code failed;
  std::vector<std::filesystem::path> dead;
  for (std::filesystem::directory_iterator it(folder, failed), end; !failed && it != end;
       it.increment(failed)) {
    const std::filesystem::path& path = it->path();
    if (ro::core::Utf8FromPath(path.extension()) != kPendingJournalExtension) continue;
    const std::optional<std::int64_t> issued_at =
        IssuedAtOfPendingName(ro::core::Utf8FromPath(path.stem()));
    if (issued_at && now_utc_s - *issued_at > kPendingJournalKeptS) dead.push_back(path);
  }
  std::size_t pruned = 0;
  for (const std::filesystem::path& path : dead) {
    std::error_code removed;
    if (std::filesystem::remove(path, removed)) ++pruned;
  }
  return pruned;
}

}  // namespace moonclient
