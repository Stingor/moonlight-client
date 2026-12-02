// UN COFFRE DE PLUSIEURS MILLIERS DE CASES, reçu comme le serveur l'envoie.
//
// 🔴 LE SERVEUR DÉCOUPE SA LISTE en trames de 32 767 octets au plus : 910
// entrées ordinaires (36 octets) ou 481 équipements (68 octets) par trame. Un
// coffre de dix mille cases en prend une quinzaine, toutes entre l'ouverture
// et la fermeture du contenant. Ce banc vérifie que rien ne se perd entre deux
// trames, qu'aucune case n'est posée deux fois et que la capacité annoncée
// n'est pas tronquée.

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/inventory.h"
#include "ro/proto/map_packets.h"
#include "ro/sim/inventory.h"
#include "ro/sim/world.h"

#include "support/net_frames.h"
#include "support/wire_bytes.h"

using ro::net::ApplyInventoryFrame;
using ro::net::FrameOutcome;
using ro::net::kItemListEquipOpcode;
using ro::net::kItemListNormalOpcode;
using ro::sim::World;
using ro::test_support::FrameOf;
using ro::test_support::PutU16;
using ro::test_support::PutU32;

namespace {

constexpr std::uint32_t kNowMs = 1000;
constexpr std::uint8_t kStorage = 2;
constexpr std::uint16_t kInventoryStartOpcode = 0x0B08;
constexpr std::uint16_t kInventoryEndOpcode = 0x0B0B;

// La plus longue trame que le serveur émet, et ce qu'elle porte.
constexpr std::size_t kLongestFrameBytes = 32767;
constexpr std::size_t kListHeaderBytes = 5;  // opcode, longueur, contenant
constexpr std::size_t kNormalEntryBytes = 36;
constexpr std::size_t kEquipEntryBytes = 68;
constexpr std::size_t kNormalPerFrame = (kLongestFrameBytes - kListHeaderBytes) / kNormalEntryBytes;
constexpr std::size_t kEquipPerFrame = (kLongestFrameBytes - kListHeaderBytes) / kEquipEntryBytes;

// Les places du coffre commencent à 1 sur le fil.
constexpr std::uint16_t kFirstSlot = 1;
constexpr std::uint32_t kFirstItemId = 501;
constexpr std::uint32_t kFirstEquipId = 2301;

void Seal(std::vector<std::uint8_t>& bytes) {
  const auto length = static_cast<std::uint16_t>(bytes.size());
  bytes[2] = static_cast<std::uint8_t>(length & 0xFFU);
  bytes[3] = static_cast<std::uint8_t>(length >> 8U);
}

[[nodiscard]] std::vector<std::uint8_t> StartFrame(std::string_view name) {
  std::vector<std::uint8_t> bytes;
  PutU16(bytes, kInventoryStartOpcode);
  PutU16(bytes, 0);
  bytes.push_back(kStorage);
  bytes.insert(bytes.end(), name.begin(), name.end());
  bytes.push_back(0);
  Seal(bytes);
  return bytes;
}

[[nodiscard]] std::vector<std::uint8_t> EndFrame() {
  std::vector<std::uint8_t> bytes;
  PutU16(bytes, kInventoryEndOpcode);
  bytes.push_back(kStorage);
  bytes.push_back(0);
  return bytes;
}

void PutNormal(std::vector<std::uint8_t>& bytes, std::uint16_t slot, std::uint32_t item_id,
               std::int32_t amount) {
  PutU16(bytes, slot);
  PutU32(bytes, item_id);
  bytes.push_back(0);  // type : soin
  PutU32(bytes, static_cast<std::uint32_t>(amount));
  PutU32(bytes, 0);                  // emplacement possible
  bytes.insert(bytes.end(), 16, 0);  // quatre cartes
  PutU32(bytes, 0);                  // fin de location
  bytes.push_back(0x01);             // identifié
}

void PutEquip(std::vector<std::uint8_t>& bytes, std::uint16_t slot, std::uint32_t item_id) {
  constexpr std::size_t kOptionBytes = 25;  // cinq options de cinq octets
  PutU16(bytes, slot);
  PutU32(bytes, item_id);
  bytes.push_back(4);                // type : armure
  PutU32(bytes, 2);                  // où elle peut se porter
  PutU32(bytes, 0);                  // où elle est portée
  bytes.insert(bytes.end(), 16, 0);  // quatre cartes
  PutU32(bytes, 0);                  // fin de location
  PutU16(bytes, 0);                  // liaison
  PutU16(bytes, 0);                  // apparence
  bytes.push_back(0);                // options couchées
  bytes.insert(bytes.end(), kOptionBytes, 0);
  bytes.push_back(0);     // raffinement
  bytes.push_back(0);     // grade
  bytes.push_back(0x01);  // identifié
}

// Le coffre tel que le serveur l'envoie : d'abord les piles, puis les
// équipements, chaque liste découpée à la plus longue trame permise.
struct StorageWire {
  std::vector<std::vector<std::uint8_t>> frames;
};

[[nodiscard]] StorageWire StorageOf(std::size_t normal_count, std::size_t equip_count) {
  StorageWire wire;
  wire.frames.push_back(StartFrame("Storage"));
  std::uint16_t slot = kFirstSlot;

  for (std::size_t done = 0; done < normal_count;) {
    std::vector<std::uint8_t> bytes;
    PutU16(bytes, kItemListNormalOpcode);
    PutU16(bytes, 0);
    bytes.push_back(kStorage);
    for (std::size_t in_frame = 0; in_frame < kNormalPerFrame && done < normal_count;
         ++in_frame, ++done) {
      // La quantité porte la place : une entrée posée deux fois, ou dans la
      // mauvaise case, se verrait.
      PutNormal(bytes, slot, kFirstItemId + static_cast<std::uint32_t>(done % 7),
                static_cast<std::int32_t>(slot));
      ++slot;
    }
    Seal(bytes);
    REQUIRE(bytes.size() <= kLongestFrameBytes);
    wire.frames.push_back(std::move(bytes));
  }

  for (std::size_t done = 0; done < equip_count;) {
    std::vector<std::uint8_t> bytes;
    PutU16(bytes, kItemListEquipOpcode);
    PutU16(bytes, 0);
    bytes.push_back(kStorage);
    for (std::size_t in_frame = 0; in_frame < kEquipPerFrame && done < equip_count;
         ++in_frame, ++done) {
      PutEquip(bytes, slot, kFirstEquipId + static_cast<std::uint32_t>(done % 5));
      ++slot;
    }
    Seal(bytes);
    REQUIRE(bytes.size() <= kLongestFrameBytes);
    wire.frames.push_back(std::move(bytes));
  }

  wire.frames.push_back(EndFrame());
  return wire;
}

[[nodiscard]] std::vector<std::uint8_t> CountInfo(std::uint16_t amount, std::uint16_t max_amount) {
  std::vector<std::uint8_t> bytes;
  PutU16(bytes, ro::proto::ZcNotifyStoreitemCountinfo::kOpcode);
  PutU16(bytes, amount);
  PutU16(bytes, max_amount);
  return bytes;
}

void CheckFilled(std::size_t normal_count, std::size_t equip_count, std::size_t expected_frames) {
  World world;
  const StorageWire wire = StorageOf(normal_count, equip_count);
  CHECK(wire.frames.size() == expected_frames);
  for (const std::vector<std::uint8_t>& frame : wire.frames) {
    REQUIRE(ApplyInventoryFrame(FrameOf(frame), world, kNowMs) == FrameOutcome::kApplied);
  }

  const std::size_t total = normal_count + equip_count;
  const auto capacity = static_cast<std::uint16_t>(total);
  REQUIRE(ApplyInventoryFrame(FrameOf(CountInfo(capacity, capacity)), world, kNowMs) ==
          FrameOutcome::kApplied);

  REQUIRE(world.storage_open());
  CHECK_FALSE(world.storage().filling());
  CHECK(world.storage().size() == total);
  CHECK(world.storage().capacity() == static_cast<int>(total));

  // Chaque place est là, une seule fois, avec ce que sa trame portait.
  for (std::size_t rank = 0; rank < total; ++rank) {
    const auto slot = static_cast<std::uint16_t>(kFirstSlot + rank);
    const ro::sim::InventoryItem* const item = world.storage().Find(slot);
    REQUIRE(item != nullptr);
    if (rank < normal_count) {
      CHECK(item->amount == static_cast<std::int32_t>(slot));
    } else {
      CHECK(item->amount == 1);
      CHECK(item->item_id >= kFirstEquipId);
    }
  }
  CHECK(world.storage().Find(static_cast<std::uint16_t>(kFirstSlot + total)) == nullptr);
}

}  // namespace

TEST_CASE("Coffre : 600 cases tiennent dans une trame par liste", "[net][coffre][grand]") {
  // 420 piles et 180 équipements : une trame de chaque, plus l'ouverture et la
  // fermeture.
  CheckFilled(420, 180, 4);
}

TEST_CASE("Coffre : 3 600 cases arrivent sur plusieurs trames", "[net][coffre][grand]") {
  // 2 520 piles : 3 trames ; 1 080 équipements : 3 trames.
  CheckFilled(2520, 1080, 8);
}

TEST_CASE("Coffre : 5 000 équipements prennent onze trames", "[net][coffre][grand]") {
  // Le cas le plus lourd par case : 481 équipements par trame.
  CheckFilled(0, 5000, 13);
}

TEST_CASE("Coffre : 10 000 cases, et la capacité n'est pas tronquée", "[net][coffre][grand]") {
  // 7 000 piles : 8 trames ; 3 000 équipements : 7 trames.
  CheckFilled(7000, 3000, 17);
}

TEST_CASE("Coffre : relister remplace, sans rien garder de l'ancienne liste",
          "[net][coffre][grand]") {
  // ⚠ UNE RÉOUVERTURE RELISTE TOUT : le coffre d'avant ne doit pas survivre
  // dans les places que la nouvelle liste ne reprend pas.
  World world;
  for (const std::vector<std::uint8_t>& frame : StorageOf(3000, 600).frames) {
    REQUIRE(ApplyInventoryFrame(FrameOf(frame), world, kNowMs) == FrameOutcome::kApplied);
  }
  REQUIRE(world.storage().size() == 3600);
  for (const std::vector<std::uint8_t>& frame : StorageOf(100, 0).frames) {
    REQUIRE(ApplyInventoryFrame(FrameOf(frame), world, kNowMs) == FrameOutcome::kApplied);
  }
  CHECK(world.storage().size() == 100);
}
