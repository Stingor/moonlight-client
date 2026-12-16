#include "ro/vfs/item_table.h"

#include <charconv>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "ro/formats/rathena_db_text.h"
#include "ro/vfs/encoding.h"
#include "ro/vfs/item_info_text.h"
#include "ro/vfs/server_db.h"

namespace ro::vfs {
namespace {

core::Error Refused(std::string detail) {
  return core::Error{core::ErrorCode::kCorruptData, "table des objets : " + std::move(detail)};
}

// Les lignes de description, telles que le CLIENT les pose.
//
// 🔴 UN `#` EN FIN DE LIGNE N'EST PAS DU TEXTE : c'est la marque d'un trait de
// séparation, et le script de chargement du client la traite ainsi —
//
//     if string.find(v, '#', -1) then
//         AddItemIdentifiedDesc(ItemID, v:sub(1, -2))
//         AddItemIdentifiedDesc(ItemID, "________________________")
//     else
//         AddItemIdentifiedDesc(ItemID, v)
//     end
//
// La ligne perd donc son dernier caractère, et une ligne de soulignés la suit.
//
// ⚠ ICI ET NON AU RENDU : ce module rend les lignes que la fonction d'ajout du
// client aurait produites, et tout ce qui les affiche — fenêtre, aperçu,
// infobulle — les reçoit déjà justes. Laissé au rendu, chaque afficheur aurait
// sa version de la règle, et l'un d'eux l'oublierait.
void AppendLines(std::vector<std::string>&& told, std::vector<std::string>& lines) {
  for (std::string& shown : told) {
    // ⚠ EN DERNIÈRE POSITION SEULEMENT : un « # » au milieu d'une phrase est un
    // dièse, et le script du client ne regarde lui aussi que le dernier
    // caractère.
    const bool ruled = !shown.empty() && shown.back() == '#';
    if (ruled) {
      shown.pop_back();
    }
    lines.push_back(std::move(shown));
    if (ruled) {
      lines.emplace_back(kDescriptionRule);
    }
  }
}

// Ce qui ouvre la ligne d'apparence de l'en-tête.
constexpr std::string_view kViewLinePrefix = "ViewID : ";

// LES TROIS LIGNES QUE LE SCRIPT DE CHARGEMENT POSE EN TÊTE. Voir l'en-tête.
//
// ⚠ `ItemOwnLines` LES RETIRE, dans cet ordre : une ligne ajoutée ici s'y ajoute.
[[nodiscard]] std::vector<std::string> HeaderLines(std::uint32_t item_id, std::uint16_t view_id) {
  const std::string number = std::to_string(item_id);
  std::vector<std::string> lines;
  std::string link(kDatabaseLinkPrefix);
  link += number;
  link += kDatabaseLinkInfo;
  link += ItemDatabaseUrl(item_id);
  link += kDatabaseLinkSuffix;
  lines.push_back(std::move(link));
  // ⚠ SEULEMENT S'IL Y EN A UNE : le script teste `ViewID > 0`, et une apparence
  // nulle veut dire « rien à montrer » — l'écrire serait une ligne de bruit sur
  // la moitié des objets.
  if (view_id > 0) {
    lines.push_back(std::string(kViewLinePrefix) + std::to_string(view_id));
  }
  lines.emplace_back(kDescriptionGap);
  return lines;
}

constexpr std::string_view kItemDbType = "ITEM_DB";
constexpr std::string_view kDecimalDigits = "0123456789";

// LE NOM SANS SON « [N] » FINAL : le client compose ce suffixe lui-même, et il
// s'écrirait deux fois. Un crochet qui ne tient pas un nombre est du nom.
[[nodiscard]] std::string_view WithoutSlotCount(std::string_view name) {
  if (!name.ends_with(']')) {
    return name;
  }
  const std::size_t open = name.rfind('[');
  if (open == std::string_view::npos) {
    return name;
  }
  const std::string_view count = name.substr(open + 1, name.size() - open - 2);
  if (count.empty() || count.find_first_not_of(kDecimalDigits) != std::string_view::npos) {
    return name;
  }
  const std::string_view bare = name.substr(0, open);
  const std::size_t last = bare.find_last_not_of(' ');
  return last == std::string_view::npos ? name : bare.substr(0, last + 1);
}

// Pose sur chaque objet le nom que le serveur lui donne.
[[nodiscard]] core::Result<void> NameFromServer(std::string_view item_db_text, ItemTable& table) {
  if (item_db_text.empty()) {
    return {};
  }
  return formats::ReadRathenaDb(
      item_db_text, kItemDbType, kServerItemDbPath, [&table](const formats::RathenaEntry& entry) {
        std::uint32_t item_id = 0;
        std::string_view name;
        for (const formats::RathenaField& field : entry) {
          if (field.shape != formats::RathenaShape::kText) {
            continue;
          }
          if (field.key == "Id") {
            const char* const end = field.text.data() + field.text.size();
            if (const auto read = std::from_chars(field.text.data(), end, item_id);
                read.ec != std::errc() || read.ptr != end) {
              item_id = 0;
            }
          } else if (field.key == "Name") {
            name = field.text;
          }
        }
        if (item_id != 0) {
          table.SetName(item_id, WithoutSlotCount(name));
        }
      });
}

}  // namespace

core::Result<ItemEntry> DescribeItem(ItemInfoRecord record) {
  // ⚠ L'ALLER-RETOUR SE VÉRIFIE : un caractère que le CP949 n'a pas peut se
  // remplacer en silence par un caractère de repli, et la ressource désignerait
  // alors un autre fichier.
  auto archived = Utf8ToCp949(record.resource);
  const auto back = archived ? Cp949ToUtf8(*archived) : archived;
  if (!back || *back != record.resource) {
    return std::unexpected(
        Refused("objet " + std::to_string(record.item_id) + " : ressource intraduisible en CP949"));
  }
  const std::optional<formats::IconTint> tint = formats::IconTintFromWord(record.tint);
  if (!tint.has_value()) {
    return std::unexpected(Refused("objet " + std::to_string(record.item_id) +
                                   " : teinte inconnue « " + record.tint + " »"));
  }
  ItemEntry described;
  described.tint = *tint;
  described.resource = std::move(*archived);
  described.view_id = record.view;
  described.card_slots = record.slots;
  // ⚠ LES TROIS LIGNES DU SCRIPT AVANT CELLES DE LA TABLE : voir l'en-tête.
  described.description = HeaderLines(record.item_id, record.view);
  AppendLines(std::move(record.description), described.description);
  return described;
}

std::span<const std::string> ItemOwnLines(const ItemEntry& entry) {
  const std::span<const std::string> lines(entry.description);
  if (lines.empty() || !lines.front().starts_with(kDatabaseLinkPrefix)) {
    return lines;
  }
  // ⚠ LE BLANC CLÔT TOUJOURS L'EN-TÊTE : une première ligne de l'objet qui
  // commencerait comme celle de l'apparence vient après lui, et reste.
  std::span<const std::string> own = lines.subspan(1);
  if (!own.empty() && own.front().starts_with(kViewLinePrefix)) {
    own = own.subspan(1);
  }
  if (!own.empty() && own.front() == kDescriptionGap) {
    own = own.subspan(1);
  }
  return own;
}

void ItemTable::Put(std::uint32_t item_id, ItemEntry entry) { by_id_[item_id] = std::move(entry); }

void ItemTable::SetName(std::uint32_t item_id, std::string_view name) {
  const auto [entry, created] = by_id_.try_emplace(item_id);
  if (created) {
    entry->second.description = HeaderLines(item_id, 0);
  }
  entry->second.name = name;
}

const ItemEntry* ItemTable::Find(std::uint32_t item_id) const {
  const auto found = by_id_.find(item_id);
  return found != by_id_.end() ? &found->second : nullptr;
}

std::uint16_t ItemTable::ViewOf(std::uint32_t item_id) const {
  const ItemEntry* entry = Find(item_id);
  return entry != nullptr ? entry->view_id : 0;
}

std::string_view ItemTable::ResourceOf(std::uint32_t item_id) const {
  const ItemEntry* entry = Find(item_id);
  return entry != nullptr ? std::string_view(entry->resource) : std::string_view();
}

std::string ItemDatabaseUrl(std::uint32_t item_id) {
  return std::string(kDatabasePageUrl) + std::to_string(item_id);
}

core::Result<ItemTable> ParseItemTable(std::string_view item_info_text,
                                       std::string_view item_db_text) {
  ItemTable table;
  auto read =
      ReadItemInfoText(item_info_text, [&table](ItemInfoRecord&& record) -> core::Result<void> {
        const std::uint32_t item_id = record.item_id;
        auto described = DescribeItem(std::move(record));
        if (!described) {
          return std::unexpected(described.error());
        }
        table.Put(item_id, std::move(*described));
        return {};
      });
  if (!read) {
    return std::unexpected(read.error());
  }
  if (auto named = NameFromServer(item_db_text, table); !named) {
    return std::unexpected(named.error());
  }
  return table;
}

core::Result<ItemTable> ReadItemTable(Vfs& vfs) {
  auto bytes = vfs.Read(std::string(kItemInfoPath));
  if (!bytes) {
    if (bytes.error().code == core::ErrorCode::kNotFound) {
      return ItemTable{};
    }
    return std::unexpected(bytes.error());
  }
  auto named = vfs.Read(kServerItemDbPath);
  if (!named && named.error().code != core::ErrorCode::kNotFound) {
    return std::unexpected(named.error());
  }
  const auto text_of = [](const auto& read) {
    return std::string_view(reinterpret_cast<const char*>(read.data()), read.size());
  };
  return ParseItemTable(text_of(*bytes), named ? text_of(*named) : std::string_view());
}

}  // namespace ro::vfs
