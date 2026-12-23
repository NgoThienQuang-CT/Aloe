#pragma once

#include <filesystem>
#include <system_error>

#include "aloe_utils.h"

namespace aloe::internal {

struct Span {
  [[nodiscard]] static auto join(Span fst, Span snd) -> Span;

  [[nodiscard]] auto size() const -> Usize;

  U32 pos = 0;
  U32 end = 0;
};

struct Position {
  U32 lno = 1;
  U32 cno = 1;
};

class Source {
 public:
  static constexpr auto max_file_size = std::numeric_limits<U32>::max() - 1;

  [[nodiscard]] static auto open(const std::filesystem::path& path) -> std::expected<Source, std::error_code>;

  explicit Source(String path, String text);

  Source(Source&&)      = default;
  Source(const Source&) = delete;

  auto operator=(Source&&) -> Source&      = default;
  auto operator=(const Source&) -> Source& = delete;

  ~Source() = default;

  [[nodiscard]] auto path() const -> const String&;
  [[nodiscard]] auto text() const -> const String&;
  [[nodiscard]] auto line(U32 nth) const -> Str;
  [[nodiscard]] auto position(Span span) const -> std::pair<Position, Position>;
  [[nodiscard]] auto position(U32 offset) const -> Position;
  [[nodiscard]] auto operator[](Span span) const -> Str;

 private:
  String   path_;
  String   text_;
  Vec<U32> lines_;
};

}  // namespace aloe::internal
