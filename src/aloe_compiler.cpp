#include "aloe_compiler.h"

#include <algorithm>
#include <format>

#include "aloe_codegen.h"
#include "aloe_parser.h"
#include "aloe_utils.h"
#include "aloe_value.h"
#include "aloe_vm.h"

namespace aloe::internal {

namespace {

class Message {
 public:
  enum class Color : U8 {
    Red = 31,
    Blu = 36,
    Wht = 37,
  };

  [[nodiscard]] static auto ansi(Color color, Str str) -> String;

  Message(const Source& source, U32 margin, String bar);

  [[nodiscard]] auto single_line(Position s, Position e) const -> String;
  [[nodiscard]] auto multiple_line(Position s, Position e) const -> String;

 private:
  [[nodiscard]] static auto skip_whitespace(Str str) -> U32;

  [[nodiscard]] auto format(U32 lno) const -> String;
  [[nodiscard]] auto mark(char c, U32 lno, U32 cno, U32 len) const -> String;

  const Source& source;
  U32           margin;
  String        bar;
};

Message::Message(const Source& source, U32 margin, String bar) : source(source), margin(margin), bar(std::move(bar)) {}

auto Message::ansi(Color color, Str str) -> String {
  return std::format("\x1b[1;{}m{}\x1b[0m", std::to_underlying(color), str);
}

auto Message::skip_whitespace(Str str) -> U32 {
  Usize idx = 0;
  while (idx < str.size() and (str[idx] == ' ' or str[idx] == '\t')) {
    idx++;
  }
  return static_cast<U32>(idx);
}

auto Message::format(U32 lno) const -> String {
  return std::format("{:>{}}{}{}\n", lno, margin, ansi(Color::Blu, " | "), source.line(lno));
}

auto Message::mark(char c, U32 lno, U32 cno, U32 len) const -> String {
  auto line = source.line(lno);

  String indent;
  indent.reserve(cno - 1);
  for (U32 i = 0; i < cno - 1; i++) {
    indent.push_back(i < line.size() and line[i] == '\t' ? '\t' : ' ');
  }

  String marker(1, c);
  marker.append(len - 1, '~');

  return bar + indent + ansi(Color::Red, marker) + "\n";
}

auto Message::single_line(Position s, Position e) const -> String {
  return format(s.lno) + mark('^', s.lno, s.cno, e.cno - s.cno + 1);
}

auto Message::multiple_line(Position s, Position e) const -> String {
  String out;

  auto sline = source.line(s.lno);
  auto eline = source.line(e.lno);

  auto slen = static_cast<U32>(sline.size()) - s.cno + 1;
  auto elen = e.cno - skip_whitespace(eline);

  out += format(s.lno);
  out += mark('^', s.lno, s.cno, slen);

  switch (e.lno - s.lno) {
    case 1:
      break;
    case 2:
      out += format(s.lno + 1);
      break;
    default:
      out += bar + "...\n";
      break;
  }

  // shifts e.cno so the ~~~ starts after whitespace
  auto shifted_ecno = std::min(e.cno, skip_whitespace(eline) + 1);
  out += format(e.lno);
  out += mark('~', e.lno, shifted_ecno, elen);

  return out;
}

auto report(const Source& source, Str message, Span span) -> String {
  auto [s, e]    = source.position(span);
  auto    margin = std::max(4U, static_cast<U32>(std::format("{}", e.lno).size()));
  Message formatted_message{ source, margin, String(margin, ' ') + Message::ansi(Message::Color::Blu, " | ") };

  auto path = source.path().empty() ? Str{ "<stdin>" } : Str{ source.path() };
  auto head = std::format(
    "{} {}: {}\n",
    Message::ansi(Message::Color::Wht, std::format("[{} {} {}]", path, s.lno, s.cno)),
    Message::ansi(Message::Color::Red, "error"),
    Message::ansi(Message::Color::Wht, message)
  );

  return head + (s.lno == e.lno ? formatted_message.single_line(s, e) : formatted_message.multiple_line(s, e));
}

}  // namespace

auto compile(Vm* vm, Source source) -> RuntimeResult<Crate> {
  auto const_handle = Overload{
    [&](Str str) {
      //>
      return vm->gc.intern(str);
    },
    [&](const Proto* proto) {
      //>
      return vm->gc.create<ObjectClosure>(proto);
    },
  };

  return Parser::init(source)
    .and_then([](Parser&& parser) { return parser.parse(); })
    .and_then([&](const Syntax& pool) { return CodeGenerator{ pool, source }.generate(); })
    .transform([&](CrateBuilder&& crate) { return crate.finalize(&vm->gc.mem, std::move(source), const_handle); })
    .transform_error([&](const auto& err) {
      const auto& [message, span] = err;
      return report(source, message, span);
    });
}

}  // namespace aloe::internal
