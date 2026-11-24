// `readbook` : le livre qu'un script ouvre, lu tel que le fil le porte.

#include "ro/net/book_open.h"

#include <cstdint>
#include <optional>

#include <catch2/catch_test_macros.hpp>

#include "ro/proto/book_packets.h"

#include "support/net_frames.h"

using ro::test_support::FrameOf;

TEST_CASE("Livre de script : la trame donne le livre et la page", "[net][book]") {
  const std::optional<ro::net::BookOpening> book = ro::net::ReadBookOpening(
      FrameOf(ro::proto::Encode(ro::proto::ZcReadBook{.book_id = 11019, .page = 3})));
  REQUIRE(book.has_value());
  CHECK(book->book_id == 11019);
  CHECK(book->page == 3);
}

TEST_CASE("Livre de script : une page nulle ouvre la première", "[net][book]") {
  const std::optional<ro::net::BookOpening> book = ro::net::ReadBookOpening(
      FrameOf(ro::proto::Encode(ro::proto::ZcReadBook{.book_id = 11019, .page = 0})));
  REQUIRE(book.has_value());
  CHECK(book->page == 1);
}

TEST_CASE("Livre de script : une autre trame n'en est pas une", "[net][book]") {
  CHECK_FALSE(ro::net::ReadBookOpening(ro::net::Frame{.opcode = 0x0001, .bytes = {}}).has_value());
  ro::net::Frame cut = FrameOf(ro::proto::Encode(ro::proto::ZcReadBook{.book_id = 11019}));
  cut.bytes.pop_back();
  CHECK_FALSE(ro::net::ReadBookOpening(cut).has_value());
}
