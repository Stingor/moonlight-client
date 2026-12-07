// L'armurerie sur le fil. Voir l'en-tête pour la forme des trames.

#include "ro/net/armory.h"

#include <algorithm>
#include <string_view>
#include <tuple>
#include <utility>

#include "ro/core/byte_reader.h"
#include "ro/core/text.h"
#include "ro/proto/map_packets.h"

#include "equip_item.h"

namespace ro::net {

static_assert(proto::ZcMoonlightArmoryEntry::kWireSize == kArmoryEntrySize);
static_assert(proto::ZcMoonlightArmoryListStartHolder::kWireSize == kArmoryHolderNameSize);
static_assert(proto::ZcMoonlightArmorySetEntry::kWireSize == kArmorySetEntrySize);
static_assert(proto::ZcMoonlightArmoryLookEntry::kWireSize == kArmoryLookEntrySize);
static_assert(proto::CzMoonlightArmoryCmdName::kWireSize ==
              proto::CzMoonlightArmoryCmd::kWireSize + kArmorySetNameSize);
static_assert(proto::CzMoonlightArmoryCmdPiece::kWireSize ==
              proto::CzMoonlightArmoryCmd::kWireSize + sizeof(std::uint32_t));
static_assert(std::tuple_size_v<decltype(proto::ZcMoonlightArmorySetEntry::pieces)> ==
              sim::kArmorySetSlotCount);
static_assert(proto::ZcMoonlightArmorySetStyleEntry::kWireSize == kArmorySetStyleSize);
static_assert(proto::CzMoonlightArmoryCmdOpen::kWireSize ==
              proto::CzMoonlightArmoryCmd::kWireSize + sizeof(std::uint32_t));
static_assert(proto::CzMoonlightArmoryCmdLog::kWireSize ==
              proto::CzMoonlightArmoryCmd::kWireSize + sizeof(std::uint64_t));
static_assert(proto::CzMoonlightArmoryCmdMany::kWireSize == proto::CzMoonlightArmoryCmd::kWireSize);

namespace {

// [op:2][len:2] : ce que toutes les trames de l'armurerie ont en tête.
constexpr std::size_t kHeadSize = 4;
// Où la longueur s'écrit dans cet en-tête.
constexpr std::size_t kLengthOffset = 2;
constexpr unsigned kBitsPerByte = 8;

constexpr auto kLastWhere = static_cast<std::uint8_t>(sim::ArmoryWhere::kAway);
constexpr auto kLastCommand = static_cast<std::uint8_t>(sim::ArmoryCommand::kLog);
// La première commande de l'organisation : elle et les suivantes attendent la
// règle `kArmoryOrganize`.
constexpr auto kFirstOrganizeCommand = static_cast<std::uint8_t>(sim::ArmoryCommand::kWithdrawMany);
// Les drapeaux qu'un style connaît. Une marque qui porte un autre bit ne part
// pas ; reçu du serveur, cet autre bit s'ignore.
constexpr std::uint8_t kKnownSetStyleFlags = sim::kArmorySetLockedFlag;
// L'argument d'une étoile : 1 la pose, 0 la retire.
constexpr std::uint32_t kFavoriteLastArg = 1;
constexpr auto kLastSetKind = static_cast<std::uint8_t>(sim::ArmorySetLayer::kCostume);
// Les drapeaux qu'un look connaît ; tout autre bit dit une trame mal lue.
constexpr std::uint8_t kKnownLookFlags = sim::kArmoryLookAcquiredFlag | sim::kArmoryLookGarmentFlag;

// LES PLACES DE L'ÉTAGE COSTUME : coiffe basse, cape, coiffe haute, coiffe du
// milieu. Les autres n'existent pas à cet étage.
constexpr std::uint16_t kCostumePlaces = (1U << 0U) | (1U << 2U) | (1U << 8U) | (1U << 9U);

// Ce que la commande porte à la suite de `arg`.
enum class Tail : std::uint8_t { kNone, kName, kPiece, kFeatures, kEntries, kCursor };

[[nodiscard]] Tail TailOf(sim::ArmoryCommand command) noexcept {
  switch (command) {
    case sim::ArmoryCommand::kSetCreate:
    case sim::ArmoryCommand::kSetRename:
    case sim::ArmoryCommand::kSetCopy:
      return Tail::kName;
    case sim::ArmoryCommand::kSetPlace:
    case sim::ArmoryCommand::kFavorite:
      return Tail::kPiece;
    case sim::ArmoryCommand::kWithdrawMany:
    case sim::ArmoryCommand::kDepositMany:
      return Tail::kEntries;
    case sim::ArmoryCommand::kLog:
      return Tail::kCursor;
    default:
      return Tail::kNone;
  }
}

// La fermeture, le lot et la demande des looks n'ont pas d'argument : il
// part nul, le serveur l'ignore, et zéro est ce qui retrouve la commande.
// L'ouverture ne prend pas non plus celui de la demande : elle part avec
// son numéro (voir `RequestArmory`), et sa commande en vol se désigne par
// zéro.
[[nodiscard]] bool TakesArg(sim::ArmoryCommand command) noexcept {
  return command != sim::ArmoryCommand::kOpen && command != sim::ArmoryCommand::kClose &&
         command != sim::ArmoryCommand::kDepositUnworn && command != sim::ArmoryCommand::kLooks;
}

// UN NOM QUI PEUT PARTIR : de l'UTF-8, sans octet nul, de un à vingt-quatre
// octets. Le serveur juge le reste — blancs seuls, caractères invisibles.
[[nodiscard]] bool SendableSetName(std::string_view name) {
  if (name.empty() || name.size() > kArmorySetNameSize || name.find('\0') != name.npos) {
    return false;
  }
  const bool ascii = std::ranges::all_of(
      name, [](char letter) { return static_cast<std::uint8_t>(letter) < 0x80U; });
  return ascii || core::LooksLikeUtf8(name);
}

// UNE COMMANDE DE L'ORGANISATION QUI PEUT PARTIR : un geste groupé de 1 à 16
// entrées non nulles, une marque sans drapeau inconnu, un journal de 1 à 50
// lignes. Le serveur juge le reste.
[[nodiscard]] core::Result<void> CheckOrganizeRequest(const ArmoryRequest& request) {
  switch (request.command) {
    case sim::ArmoryCommand::kWithdrawMany:
    case sim::ArmoryCommand::kDepositMany:
      if (request.entries.empty() || request.entries.size() > sim::kArmoryManyMost ||
          std::ranges::find(request.entries, 0U) != request.entries.end()) {
        return core::Fail(core::ErrorCode::kInvalidArgument, "geste groupé impossible à envoyer");
      }
      return {};
    case sim::ArmoryCommand::kSetStyle:
      if (((request.arg >> sim::kArmorySetFlagsShift) & ~std::uint32_t{kKnownSetStyleFlags}) != 0) {
        return core::Fail(core::ErrorCode::kInvalidArgument, "drapeau de marque inconnu");
      }
      return {};
    case sim::ArmoryCommand::kLog:
      if (request.arg == 0 || request.arg > static_cast<std::uint32_t>(sim::kArmoryLogPage)) {
        return core::Fail(core::ErrorCode::kInvalidArgument, "page de journal hors bornes");
      }
      return {};
    default:
      return {};
  }
}

// L'opcode attendu, et une longueur écrite égale à celle de la trame.
[[nodiscard]] core::Result<void> CheckHead(std::span<const std::uint8_t> frame,
                                           std::uint16_t opcode) {
  if (frame.size() < kHeadSize) {
    return core::Fail(core::ErrorCode::kUnexpectedEnd, "en-tête d'armurerie tronqué");
  }
  core::ByteReader reader(frame);
  if (reader.U16() != opcode) {
    return core::Fail(core::ErrorCode::kBadSignature, "trame d'armurerie d'un autre opcode");
  }
  if (reader.U16() != frame.size()) {
    return core::Fail(core::ErrorCode::kCorruptData, "longueur d'armurerie contredite");
  }
  return {};
}

// Décode par la structure engendrée, après l'en-tête.
template <typename Packet>
[[nodiscard]] core::Result<Packet> DecodePacket(std::span<const std::uint8_t> frame) {
  if (auto head = CheckHead(frame, Packet::kOpcode); !head) {
    return std::unexpected(head.error());
  }
  Packet packet;
  if (!proto::Decode(frame, packet)) {
    return core::Fail(core::ErrorCode::kUnexpectedEnd, "trame d'armurerie tronquée");
  }
  return packet;
}

[[nodiscard]] core::Result<sim::ArmoryPiece> PieceFromEntry(
    const proto::ZcMoonlightArmoryEntry& entry, std::size_t holder_count) {
  if (entry.piece_no == 0) {
    return core::Fail(core::ErrorCode::kCorruptData, "pièce d'armurerie sans numéro");
  }
  if (entry.where > kLastWhere) {
    return core::Fail(core::ErrorCode::kCorruptData, "endroit de pièce inconnu");
  }
  if (entry.holder > holder_count) {
    return core::Fail(core::ErrorCode::kCorruptData, "porteur hors de la table des noms");
  }
  sim::ArmoryPiece piece;
  piece.piece_no = entry.piece_no;
  piece.where = static_cast<sim::ArmoryWhere>(entry.where);
  piece.holder_rank = piece.where == sim::ArmoryWhere::kAway ? entry.holder : 0;
  piece.wearable_here = (entry.flags & kArmoryWearableFlag) != 0;
  piece.costume = (entry.flags & kArmoryCostumeFlag) != 0;
  piece.item = ItemFromEquip(entry.item);
  return piece;
}

[[nodiscard]] core::Result<sim::ArmorySet> SetFromEntry(
    const proto::ZcMoonlightArmorySetEntry& entry) {
  if (entry.set_no == 0) {
    return core::Fail(core::ErrorCode::kCorruptData, "set d'armurerie sans numéro");
  }
  if (entry.kind > kLastSetKind) {
    return core::Fail(core::ErrorCode::kCorruptData, "genre de set inconnu");
  }
  sim::ArmorySet set;
  set.set_no = entry.set_no;
  // Le nom vient de NOTRE saisie, en UTF-8 ; un autre client l'aurait écrit
  // dans la page de codes du jeu.
  set.name = core::Utf8FromWire(entry.name);
  set.kind = static_cast<sim::ArmorySetLayer>(entry.kind);
  set.order = entry.order;
  set.job = entry.job;
  for (std::size_t slot = 0; slot < entry.pieces.size(); ++slot) {
    if (entry.pieces[slot] == 0) {
      continue;
    }
    const auto layer = static_cast<sim::ArmorySetLayer>(slot / sim::kArmorySetPlaceCount);
    const auto place = static_cast<std::uint8_t>(slot % sim::kArmorySetPlaceCount);
    if (layer == sim::ArmorySetLayer::kCostume && ((kCostumePlaces >> place) & 1U) == 0) {
      return core::Fail(core::ErrorCode::kCorruptData, "place de costume inexistante");
    }
    set.places.push_back({.layer = layer, .place = place, .piece_no = entry.pieces[slot]});
  }
  return set;
}

// `width` octets de `value`, en petit-boutiste.
void PutLittle(std::vector<std::uint8_t>& bytes, std::uint64_t value, std::size_t width) {
  for (std::size_t rank = 0; rank < width; ++rank) {
    bytes.push_back(static_cast<std::uint8_t>(value >> (rank * kBitsPerByte)));
  }
}

// La commande sur le fil : ses neuf octets, puis sa suite. `tail` : celle de
// sa commande, sauf l'ouverture qui annonce ce qu'elle sait lire.
[[nodiscard]] std::vector<std::uint8_t> EncodeRequest(const ArmoryRequest& request,
                                                      std::uint32_t arg, Tail tail) {
  proto::CzMoonlightArmoryCmd head;
  head.cmd = static_cast<std::uint8_t>(request.command);
  head.arg = arg;
  std::vector<std::uint8_t> bytes = proto::Encode(head);
  if (bytes.empty()) {
    return bytes;
  }
  switch (tail) {
    case Tail::kNone:
      return bytes;
    case Tail::kName:
      bytes.insert(bytes.end(), request.set_name.begin(), request.set_name.end());
      bytes.resize(proto::CzMoonlightArmoryCmdName::kWireSize, 0);
      break;
    case Tail::kPiece:
      PutLittle(bytes, request.piece_no, sizeof(std::uint32_t));
      break;
    case Tail::kFeatures:
      PutLittle(bytes, kArmoryFeatureSetStyle, sizeof(std::uint32_t));
      break;
    case Tail::kEntries:
      for (const std::uint32_t entry : request.entries) {
        PutLittle(bytes, entry, sizeof(std::uint32_t));
      }
      break;
    case Tail::kCursor:
      PutLittle(bytes, request.log_before, sizeof(std::uint64_t));
      break;
  }
  bytes[kLengthOffset] = static_cast<std::uint8_t>(bytes.size());
  bytes[kLengthOffset + 1] = static_cast<std::uint8_t>(bytes.size() >> kBitsPerByte);
  return bytes;
}

[[nodiscard]] core::Result<void> SendCommand(Connection& link, sim::Armory& armory,
                                             const ArmoryRequest& request, std::uint32_t arg,
                                             std::uint32_t now_ms, Tail tail) {
  const std::vector<std::uint8_t> bytes = EncodeRequest(request, arg, tail);
  if (bytes.empty()) {
    return core::Fail(core::ErrorCode::kInvalidArgument, "commande d'armurerie non encodable");
  }
  link.Send(bytes);
  armory.NoteSent(request.command, sim::ArmoryOrderKey(request.command, arg, request.piece_no),
                  now_ms);
  return {};
}

}  // namespace

core::Result<ArmoryListStart> DecodeArmoryListStart(std::span<const std::uint8_t> frame) {
  auto packet = DecodePacket<proto::ZcMoonlightArmoryListStart>(frame);
  if (!packet) {
    return std::unexpected(packet.error());
  }
  if (packet->holders.size() != packet->holder_count) {
    return core::Fail(core::ErrorCode::kCorruptData, "nombre de porteurs contredit");
  }
  ArmoryListStart start;
  start.total = packet->total;
  start.max_pieces = packet->max_pieces;
  start.max_costumes = packet->max_costumes;
  start.holder_names.reserve(packet->holders.size());
  for (const proto::ZcMoonlightArmoryListStartHolder& holder : packet->holders) {
    // Un nom de personnage vient du JEU, donc de sa page de codes.
    start.holder_names.push_back(core::Utf8FromCp1252(holder.name));
  }
  return start;
}

core::Result<std::vector<sim::ArmoryPiece>> DecodeArmoryList(std::span<const std::uint8_t> frame,
                                                             std::size_t holder_count) {
  auto packet = DecodePacket<proto::ZcMoonlightArmoryList>(frame);
  if (!packet) {
    return std::unexpected(packet.error());
  }
  if (packet->entries.size() != packet->count) {
    return core::Fail(core::ErrorCode::kCorruptData, "nombre d'entrées contredit");
  }
  std::vector<sim::ArmoryPiece> pieces;
  pieces.reserve(packet->entries.size());
  for (const proto::ZcMoonlightArmoryEntry& entry : packet->entries) {
    auto piece = PieceFromEntry(entry, holder_count);
    if (!piece) {
      return std::unexpected(piece.error());
    }
    pieces.push_back(std::move(*piece));
  }
  return pieces;
}

core::Result<std::uint16_t> DecodeArmoryListEnd(std::span<const std::uint8_t> frame) {
  auto packet = DecodePacket<proto::ZcMoonlightArmoryListEnd>(frame);
  if (!packet) {
    return std::unexpected(packet.error());
  }
  return packet->total;
}

core::Result<sim::ArmoryPiece> DecodeArmoryPiece(std::span<const std::uint8_t> frame,
                                                 std::size_t holder_count) {
  auto packet = DecodePacket<proto::ZcMoonlightArmoryPiece>(frame);
  if (!packet) {
    return std::unexpected(packet.error());
  }
  return PieceFromEntry(packet->entry, holder_count);
}

core::Result<std::uint32_t> DecodeArmoryPieceGone(std::span<const std::uint8_t> frame) {
  auto packet = DecodePacket<proto::ZcMoonlightArmoryPieceGone>(frame);
  if (!packet) {
    return std::unexpected(packet.error());
  }
  if (packet->piece_no == 0) {
    return core::Fail(core::ErrorCode::kCorruptData, "pièce partie sans numéro");
  }
  return packet->piece_no;
}

core::Result<sim::ArmoryVerdict> DecodeArmoryVerdict(std::span<const std::uint8_t> frame) {
  auto packet = DecodePacket<proto::ZcMoonlightArmoryVerdict>(frame);
  if (!packet) {
    return std::unexpected(packet.error());
  }
  sim::ArmoryVerdict verdict{
      .command = static_cast<sim::ArmoryCommand>(packet->cmd),
      .result = static_cast<sim::ArmoryResult>(packet->result),
      .arg = packet->arg,
      .piece_no = packet->piece_no,
      .count = packet->count,
      .remaining = packet->remaining,
  };
  // PORTER UN SET dit, au-dessus du numéro du set, ce qu'il n'a pas pu ranger.
  if (verdict.command == sim::ArmoryCommand::kSetWear) {
    verdict.wear_kept = static_cast<std::uint8_t>((packet->piece_no >> sim::kArmoryWearKeptShift) &
                                                  sim::kArmoryWearByteMask);
    verdict.wear_kept_result = static_cast<sim::ArmoryResult>(
        (packet->piece_no >> sim::kArmoryWearKeptResultShift) & sim::kArmoryWearByteMask);
    verdict.piece_no = packet->piece_no & sim::kArmorySetNoMask;
  }
  return verdict;
}

core::Result<ArmorySetList> DecodeArmorySetList(std::span<const std::uint8_t> frame) {
  auto packet = DecodePacket<proto::ZcMoonlightArmorySetList>(frame);
  if (!packet) {
    return std::unexpected(packet.error());
  }
  if (packet->sets.size() != packet->count) {
    return core::Fail(core::ErrorCode::kCorruptData, "nombre de sets contredit");
  }
  ArmorySetList list;
  list.max_sets = packet->max_sets;
  list.sets.reserve(packet->sets.size());
  for (const proto::ZcMoonlightArmorySetEntry& entry : packet->sets) {
    auto set = SetFromEntry(entry);
    if (!set) {
      return std::unexpected(set.error());
    }
    list.sets.push_back(std::move(*set));
  }
  return list;
}

core::Result<sim::ArmorySet> DecodeArmorySet(std::span<const std::uint8_t> frame) {
  auto packet = DecodePacket<proto::ZcMoonlightArmorySet>(frame);
  if (!packet) {
    return std::unexpected(packet.error());
  }
  return SetFromEntry(packet->set);
}

core::Result<std::uint16_t> DecodeArmorySetGone(std::span<const std::uint8_t> frame) {
  auto packet = DecodePacket<proto::ZcMoonlightArmorySetGone>(frame);
  if (!packet) {
    return std::unexpected(packet.error());
  }
  if (packet->set_no == 0) {
    return core::Fail(core::ErrorCode::kCorruptData, "set parti sans numéro");
  }
  return packet->set_no;
}

core::Result<std::vector<sim::ArmorySetStyle>> DecodeArmorySetStyles(
    std::span<const std::uint8_t> frame) {
  auto packet = DecodePacket<proto::ZcMoonlightArmorySetStyle>(frame);
  if (!packet) {
    return std::unexpected(packet.error());
  }
  if (packet->styles.size() != packet->count) {
    return core::Fail(core::ErrorCode::kCorruptData, "nombre de styles contredit");
  }
  std::vector<sim::ArmorySetStyle> styles;
  styles.reserve(packet->styles.size());
  for (const proto::ZcMoonlightArmorySetStyleEntry& entry : packet->styles) {
    if (entry.set_no == 0) {
      return core::Fail(core::ErrorCode::kCorruptData, "style de set sans numéro");
    }
    // UN DRAPEAU INCONNU S'IGNORE : un serveur plus récent peut en ajouter, et
    // le verrou se lit quand même.
    styles.push_back(sim::ArmorySetStyle{.set_no = entry.set_no,
                                         .color = entry.color,
                                         .locked = (entry.flags & sim::kArmorySetLockedFlag) != 0});
  }
  return styles;
}

core::Result<sim::ArmoryLookChunk> DecodeArmoryLookList(std::span<const std::uint8_t> frame) {
  auto packet = DecodePacket<proto::ZcMoonlightArmoryLookList>(frame);
  if (!packet) {
    return std::unexpected(packet.error());
  }
  if (packet->looks.size() != packet->count) {
    return core::Fail(core::ErrorCode::kCorruptData, "nombre de looks contredit");
  }
  if (std::size_t{packet->first} + packet->count > packet->total) {
    return core::Fail(core::ErrorCode::kCorruptData, "morceau de looks au-delà du total");
  }
  sim::ArmoryLookChunk chunk{
      .total = packet->total, .acquired = packet->acquired, .first = packet->first};
  chunk.looks.reserve(packet->looks.size());
  for (const proto::ZcMoonlightArmoryLookEntry& entry : packet->looks) {
    if (entry.nameid == 0) {
      return core::Fail(core::ErrorCode::kCorruptData, "look sans objet");
    }
    if ((entry.flags & ~kKnownLookFlags) != 0) {
      return core::Fail(core::ErrorCode::kCorruptData, "drapeau de look inconnu");
    }
    chunk.looks.push_back(
        sim::ArmoryLook{.item_id = entry.nameid,
                        .sprite = entry.look,
                        .acquired = (entry.flags & sim::kArmoryLookAcquiredFlag) != 0,
                        .garment = (entry.flags & sim::kArmoryLookGarmentFlag) != 0});
  }
  return chunk;
}

core::Result<std::vector<sim::ArmoryLogLine>> DecodeArmoryLog(std::span<const std::uint8_t> frame) {
  auto packet = DecodePacket<proto::ZcMoonlightArmoryLog>(frame);
  if (!packet) {
    return std::unexpected(packet.error());
  }
  if (packet->lines.size() != packet->count) {
    return core::Fail(core::ErrorCode::kCorruptData, "nombre de lignes du journal contredit");
  }
  std::vector<sim::ArmoryLogLine> lines;
  lines.reserve(packet->lines.size());
  for (const proto::ZcMoonlightArmoryLogEntry& entry : packet->lines) {
    if (entry.cursor == 0) {
      return core::Fail(core::ErrorCode::kCorruptData, "ligne du journal sans curseur");
    }
    if (!lines.empty() && entry.cursor >= lines.back().cursor) {
      return core::Fail(core::ErrorCode::kCorruptData, "journal hors de son ordre");
    }
    sim::ArmoryLogLine line;
    line.cursor = entry.cursor;
    line.time_unix_s = entry.time;
    line.action = entry.action;
    line.cause = entry.cause;
    line.piece_no = entry.piece_no;
    line.set_no = entry.set_no;
    line.slot = entry.slot;
    line.detail = entry.detail;
    line.amount = entry.amount;
    line.amount_left = entry.amount_left;
    line.item.item_id = entry.nameid;
    line.item.refine_level = entry.refine;
    line.item.grade = entry.enchantgrade;
    line.item.identified = true;
    line.item.amount = 1;
    line.item.cards = entry.cards;
    for (std::size_t rank = 0; rank < line.item.options.size(); ++rank) {
      const proto::Itemoptions& option = entry.options[rank];
      line.item.options[rank] = sim::ItemOption{.id = static_cast<std::uint16_t>(option.index),
                                                .value = option.value,
                                                .param = option.param};
    }
    // Le personnage est nommé par le jeu, dans sa page de codes ; les sets, par
    // notre saisie (voir `SetFromEntry`).
    line.char_name = core::Utf8FromCp1252(entry.char_name);
    line.set_name = core::Utf8FromWire(entry.set_name);
    line.set_name_was = core::Utf8FromWire(entry.set_name_was);
    lines.push_back(std::move(line));
  }
  return lines;
}

core::Result<sim::ArmoryLooksOpened> DecodeArmoryLooksOpened(std::span<const std::uint8_t> frame) {
  auto packet = DecodePacket<proto::ZcMoonlightArmoryLook>(frame);
  if (!packet) {
    return std::unexpected(packet.error());
  }
  if (packet->nameids.size() != packet->count) {
    return core::Fail(core::ErrorCode::kCorruptData, "nombre de looks ouverts contredit");
  }
  if (std::ranges::find(packet->nameids, 0U) != packet->nameids.end()) {
    return core::Fail(core::ErrorCode::kCorruptData, "look ouvert sans objet");
  }
  return sim::ArmoryLooksOpened{.acquired = packet->acquired,
                                .item_ids = std::move(packet->nameids)};
}

FrameOutcome ApplyArmoryFrame(const Frame& frame, sim::Armory& armory) {
  // UNE PIÈCE SE LIT CONTRE LES NOMS DE LA LISTE QUI LA PORTE. Une trame qui
  // n'a pas de liste où se poser — liste écartée, armurerie fermée — ne se
  // lit pas : ses rangs de porteurs ne visent aucun nom connu.
  const std::size_t holder_count = armory.holder_names().size();
  switch (frame.opcode) {
    case proto::ZcMoonlightArmoryListStart::kOpcode: {
      auto start = DecodeArmoryListStart(frame.bytes);
      if (!start) {
        return FrameOutcome::kUndecodable;
      }
      armory.BeginList(start->total, start->max_pieces, start->max_costumes,
                       std::move(start->holder_names));
      return FrameOutcome::kApplied;
    }
    case proto::ZcMoonlightArmoryList::kOpcode: {
      if (!armory.receiving()) {
        return FrameOutcome::kIgnored;
      }
      auto pieces = DecodeArmoryList(frame.bytes, holder_count);
      if (!pieces) {
        return FrameOutcome::kUndecodable;
      }
      armory.ReceiveListChunk(*pieces);
      return FrameOutcome::kApplied;
    }
    case proto::ZcMoonlightArmoryListEnd::kOpcode: {
      auto total = DecodeArmoryListEnd(frame.bytes);
      if (!total) {
        return FrameOutcome::kUndecodable;
      }
      armory.EndList(*total);
      return FrameOutcome::kApplied;
    }
    case proto::ZcMoonlightArmoryPiece::kOpcode: {
      if (!armory.open()) {
        return FrameOutcome::kIgnored;
      }
      auto piece = DecodeArmoryPiece(frame.bytes, holder_count);
      if (!piece) {
        return FrameOutcome::kUndecodable;
      }
      armory.ReceivePiece(*piece);
      return FrameOutcome::kApplied;
    }
    case proto::ZcMoonlightArmoryPieceGone::kOpcode: {
      auto piece_no = DecodeArmoryPieceGone(frame.bytes);
      if (!piece_no) {
        return FrameOutcome::kUndecodable;
      }
      if (!armory.open()) {
        return FrameOutcome::kIgnored;
      }
      armory.ReceivePieceGone(*piece_no);
      return FrameOutcome::kApplied;
    }
    case proto::ZcMoonlightArmoryVerdict::kOpcode: {
      auto verdict = DecodeArmoryVerdict(frame.bytes);
      if (!verdict) {
        return FrameOutcome::kUndecodable;
      }
      armory.ReceiveVerdict(*verdict);
      return FrameOutcome::kApplied;
    }
    case proto::ZcMoonlightArmorySetList::kOpcode: {
      auto list = DecodeArmorySetList(frame.bytes);
      if (!list) {
        return FrameOutcome::kUndecodable;
      }
      if (!armory.open()) {
        return FrameOutcome::kIgnored;
      }
      armory.ReceiveSetList(list->max_sets, std::move(list->sets));
      return FrameOutcome::kApplied;
    }
    case proto::ZcMoonlightArmorySet::kOpcode: {
      auto set = DecodeArmorySet(frame.bytes);
      if (!set) {
        return FrameOutcome::kUndecodable;
      }
      if (!armory.open()) {
        return FrameOutcome::kIgnored;
      }
      armory.ReceiveSet(std::move(*set));
      return FrameOutcome::kApplied;
    }
    case proto::ZcMoonlightArmorySetGone::kOpcode: {
      auto set_no = DecodeArmorySetGone(frame.bytes);
      if (!set_no) {
        return FrameOutcome::kUndecodable;
      }
      if (!armory.open()) {
        return FrameOutcome::kIgnored;
      }
      armory.ReceiveSetGone(*set_no);
      return FrameOutcome::kApplied;
    }
    case proto::ZcMoonlightArmorySetStyle::kOpcode: {
      auto styles = DecodeArmorySetStyles(frame.bytes);
      if (!styles) {
        return FrameOutcome::kUndecodable;
      }
      if (!armory.open()) {
        return FrameOutcome::kIgnored;
      }
      armory.ReceiveSetStyles(*styles);
      return FrameOutcome::kApplied;
    }
    case proto::ZcMoonlightArmoryLog::kOpcode: {
      auto lines = DecodeArmoryLog(frame.bytes);
      if (!lines) {
        return FrameOutcome::kUndecodable;
      }
      if (!armory.open()) {
        return FrameOutcome::kIgnored;
      }
      armory.ReceiveLogPage(std::move(*lines));
      return FrameOutcome::kApplied;
    }
    case proto::ZcMoonlightArmoryLookList::kOpcode: {
      auto chunk = DecodeArmoryLookList(frame.bytes);
      if (!chunk) {
        return FrameOutcome::kUndecodable;
      }
      if (!armory.open()) {
        return FrameOutcome::kIgnored;
      }
      armory.ReceiveLookChunk(*chunk);
      return FrameOutcome::kApplied;
    }
    case proto::ZcMoonlightArmoryLook::kOpcode: {
      auto opened = DecodeArmoryLooksOpened(frame.bytes);
      if (!opened) {
        return FrameOutcome::kUndecodable;
      }
      if (!armory.open()) {
        return FrameOutcome::kIgnored;
      }
      armory.ReceiveLooksOpened(*opened);
      return FrameOutcome::kApplied;
    }
    default:
      return FrameOutcome::kUnhandled;
  }
}

core::Result<void> RequestArmory(Connection& link, const sim::SessionSettings& session,
                                 sim::Armory& armory, const ArmoryRequest& request,
                                 std::uint32_t now_ms) {
  const sim::ArmoryCommand command = request.command;
  if (session.armory_protocol < kArmoryProtocolPieces) {
    return core::Fail(core::ErrorCode::kUnsupportedVersion, "le serveur ne sert pas l'armurerie");
  }
  if (static_cast<std::uint8_t>(command) > kLastCommand) {
    return core::Fail(core::ErrorCode::kInvalidArgument, "commande d'armurerie inconnue");
  }
  if (static_cast<std::uint8_t>(command) >= kFirstOrganizeCommand) {
    if (!session.armory_organize_served) {
      return core::Fail(core::ErrorCode::kUnsupportedVersion,
                        "le serveur ne sert pas l'organisation de l'armurerie");
    }
    if (auto shaped = CheckOrganizeRequest(request); !shaped) {
      return shaped;
    }
  }
  // LA COLLECTION a sa propre règle, et le serveur ne la sert qu'à la
  // session qui tient l'armurerie.
  if (command == sim::ArmoryCommand::kLooks) {
    if (!session.armory_looks_served) {
      return core::Fail(core::ErrorCode::kUnsupportedVersion,
                        "le serveur ne sert pas la collection de looks");
    }
    if (!armory.open()) {
      return core::Fail(core::ErrorCode::kInvalidArgument,
                        "la collection se demande armurerie tenue");
    }
  }
  if (TailOf(command) == Tail::kName && !SendableSetName(request.set_name)) {
    return core::Fail(core::ErrorCode::kInvalidArgument, "nom de set impossible à envoyer");
  }
  if (TailOf(command) == Tail::kPiece && request.piece_no == 0) {
    return core::Fail(core::ErrorCode::kInvalidArgument, "commande d'armurerie sans pièce");
  }
  if (command == sim::ArmoryCommand::kFavorite && request.arg > kFavoriteLastArg) {
    return core::Fail(core::ErrorCode::kInvalidArgument, "étoile ni posée ni retirée");
  }
  const std::uint32_t sent_arg = TakesArg(command) ? request.arg : 0;

  if (command == sim::ArmoryCommand::kClose) {
    auto sent = SendCommand(link, armory, request, sent_arg, now_ms, Tail::kNone);
    if (sent) {
      armory.Close();
    }
    return sent;
  }
  if (command == sim::ArmoryCommand::kDepositUnworn && armory.unworn_running()) {
    return core::Fail(core::ErrorCode::kInvalidArgument, "le rangement par lots court déjà");
  }
  if (armory.InFlight(command, sim::ArmoryOrderKey(command, sent_arg, request.piece_no))) {
    return core::Fail(core::ErrorCode::kInvalidArgument, "commande d'armurerie déjà en vol");
  }
  // UNE OUVERTURE PORTE SON NUMÉRO : le serveur l'ignore et le renvoie dans
  // son verdict, qui dit ainsi à laquelle il répond.
  const std::uint32_t wire_arg =
      command == sim::ArmoryCommand::kOpen ? armory.NextOpenSerial() : sent_arg;
  // L'OUVERTURE DIT SAVOIR LIRE LA MARQUE ET LE VERROU, et seulement à un
  // serveur qui sert l'organisation : un autre la refuserait à 13 octets.
  const Tail tail = command == sim::ArmoryCommand::kOpen && session.armory_organize_served
                        ? Tail::kFeatures
                        : TailOf(command);
  auto sent = SendCommand(link, armory, request, wire_arg, now_ms, tail);
  // LA PAGE PARTIE DIT D'OÙ ELLE LIT : la plus récente remplacera le journal.
  if (sent && command == sim::ArmoryCommand::kLog) {
    armory.NoteLogAsked(request.log_before, sent_arg);
  }
  return sent;
}

core::Result<void> RequestArmory(Connection& link, const sim::SessionSettings& session,
                                 sim::Armory& armory, sim::ArmoryCommand command, std::uint32_t arg,
                                 std::uint32_t now_ms) {
  return RequestArmory(link, session, armory, ArmoryRequest{.command = command, .arg = arg},
                       now_ms);
}

core::Result<bool> PumpArmoryUnworn(Connection& link, const sim::SessionSettings& session,
                                    sim::Armory& armory, std::uint32_t now_ms) {
  if (!armory.UnwornBatchDue(now_ms)) {
    return false;
  }
  if (session.armory_protocol < kArmoryProtocolPieces) {
    armory.StopUnworn();
    return core::Fail(core::ErrorCode::kUnsupportedVersion, "le serveur ne sert pas l'armurerie");
  }
  if (auto sent =
          SendCommand(link, armory, ArmoryRequest{.command = sim::ArmoryCommand::kDepositUnworn}, 0,
                      now_ms, Tail::kNone);
      !sent) {
    armory.StopUnworn();
    return std::unexpected(sent.error());
  }
  return true;
}

}  // namespace ro::net
