#include "ro/vfs/mounted_archive.h"

#include <memory>
#include <utility>

#include "ro/core/byte_source.h"
#include "ro/core/utf8_path.h"

namespace ro::vfs {
namespace {

using core::ErrorCode;
using core::Fail;
using core::Result;

// Dans l'état d'une entrée `.moon`, le bloc occupe les bits au-dessus de la
// place dans le bloc, qui tient sur 32 bits.
constexpr unsigned kMoonStampBlockShift = 32;

}  // namespace

MountedArchive::MountedArchive(std::filesystem::path path,
                               std::variant<formats::GrfArchive, formats::MoonArchive> archive)
    : path_(std::move(path)), archive_(std::move(archive)) {}

Result<MountedArchive> MountedArchive::OpenFile(const std::filesystem::path& path) {
  auto source = core::FileByteSource::Open(path);
  if (!source) {
    return std::unexpected(source.error());
  }
  if (formats::HasMoonSignature(**source)) {
    auto moon = formats::MoonArchive::Open(std::move(*source));
    if (!moon) {
      return std::unexpected(moon.error());
    }
    return MountedArchive(path, std::move(*moon));
  }
  auto grf = formats::GrfArchive::Open(std::move(*source));
  if (!grf) {
    return std::unexpected(grf.error());
  }
  return MountedArchive(path, std::move(*grf));
}

MountedArchive::Kind MountedArchive::kind() const noexcept {
  return std::holds_alternative<formats::MoonArchive>(archive_) ? Kind::kMoon : Kind::kGrf;
}

std::uint32_t MountedArchive::version() const noexcept {
  return std::visit([](const auto& archive) { return archive.version(); }, archive_);
}

std::size_t MountedArchive::entry_count() const noexcept {
  return std::visit([](const auto& archive) { return archive.entry_count(); }, archive_);
}

const std::vector<std::string>& MountedArchive::names() const {
  return std::visit(
      [](const auto& archive) -> const std::vector<std::string>& { return archive.names(); },
      archive_);
}

std::vector<std::string_view> MountedArchive::NamesStartingWith(std::string_view prefix) const {
  return std::visit([prefix](const auto& archive) { return archive.NamesStartingWith(prefix); },
                    archive_);
}

bool MountedArchive::Contains(std::string_view key) const {
  return std::visit([key](const auto& archive) { return archive.Contains(key); }, archive_);
}

Result<std::vector<std::uint8_t>> MountedArchive::Read(std::string_view key) {
  return std::visit(
      [key](auto& archive) -> Result<std::vector<std::uint8_t>> {
        const auto* entry = archive.Find(key);
        if (entry == nullptr) {
          return Fail(ErrorCode::kNotFound, std::string(key));
        }
        return archive.Read(*entry, key);
      },
      archive_);
}

std::optional<core::FileStamp> MountedArchive::Stamp(std::string_view key) const {
  core::FileStamp stamp{.origin = core::FileStamp::Origin::kArchive,
                        .container = core::Utf8FromPath(path_.filename())};
  if (const auto* grf = std::get_if<formats::GrfArchive>(&archive_)) {
    const formats::GrfEntry* entry = grf->Find(key);
    if (entry == nullptr) {
      return std::nullopt;
    }
    stamp.offset = entry->data_offset;
    stamp.stored_size = entry->compressed_size;
    stamp.size = entry->real_size;
    return stamp;
  }
  const auto& moon = std::get<formats::MoonArchive>(archive_);
  const formats::MoonEntry* entry = moon.Find(key);
  if (entry == nullptr) {
    return std::nullopt;
  }
  stamp.offset = (std::uint64_t{entry->block} << kMoonStampBlockShift) | entry->offset;
  stamp.stored_size = moon.blocks()[entry->block].stored_size;
  stamp.size = entry->size;
  return stamp;
}

}  // namespace ro::vfs
