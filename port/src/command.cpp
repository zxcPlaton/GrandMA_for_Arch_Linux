#include "gma2port/command.hpp"
#include "gma2port/fixture_profile.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <set>

namespace gma2port {

namespace {

std::string lower(std::string_view s) {
  std::string out;
  out.reserve(s.size());
  for (const char c : s) {
    const auto u = static_cast<unsigned char>(c);
    out.push_back(u < 0x80 ? static_cast<char>(std::tolower(u)) : c);
  }
  return out;
}

struct Token {
    std::string text;
    bool is_number = false;
    bool is_quoted = false;
    long number = 0;
    // Exact value for decimal tokens (fade/delay seconds). `number` is the
    // truncated integer and stays the selector value.
    double real = 0.0;
};

bool tokenize(const std::string& line, std::vector<Token>& out, std::string& error) {
  std::size_t i = 0;
  while (i < line.size()) {
    const char c = line[i];
    if (c == ' ' || c == '\t') {
      ++i;
      continue;
    }
    if (c == '"') {
      // Quoted label: take everything up to the closing quote.
      const std::size_t start = ++i;
      while (i < line.size() && line[i] != '"')
        ++i;
      if (i >= line.size()) {
        error = "unterminated quote";
        return false;
      }
      Token t;
      t.text = line.substr(start, i - start);
      t.is_quoted = true;
      out.push_back(std::move(t));
      ++i;
      continue;
    }
    const std::size_t start = i;
    while (i < line.size() && line[i] != ' ' && line[i] != '\t' && line[i] != '"')
      ++i;
    Token t;
    t.text = line.substr(start, i - start);
    // A number may be a whole selector number or a decimal time such as 2.5.
    // Requiring all-digits would silently reject "Fade 2.5", which is exactly
    // the form a console user types for a fade time.
    const bool numeric = !t.text.empty() &&
                         std::any_of(t.text.begin(), t.text.end(), [](char ch) {
                           return std::isdigit(static_cast<unsigned char>(ch)) != 0;
                         }) &&
                         std::all_of(t.text.begin(), t.text.end(), [](char ch) {
                           return std::isdigit(static_cast<unsigned char>(ch)) != 0 || ch == '.';
                         }) &&
                         std::count(t.text.begin(), t.text.end(), '.') <= 1;
    if (numeric) {
      t.is_number = true;
      // `real` is the true value: selectors read `number`, timings read `real`.
      const double d = std::strtod(t.text.c_str(), nullptr);
      if (d >= 0.0 && d <= 1000000.0) {
        t.real = d;
        t.number = static_cast<long>(d);
      } else {
        t.is_number = false;
      }
    }
    out.push_back(std::move(t));
  }
  return true;
}

ObjectKind kind_from_word(const std::string& w) {
  if (w == "fixture" || w == "fixtures")
    return ObjectKind::Fixture;
  if (w == "channel" || w == "channels")
    return ObjectKind::Channel;
  if (w == "cue" || w == "cues")
    return ObjectKind::Cue;
  if (w == "sequence" || w == "sequences" || w == "seq")
    return ObjectKind::Sequence;
  if (w == "executor" || w == "executors" || w == "exec")
    return ObjectKind::Executor;
  if (w == "group" || w == "groups" || w == "g")
    return ObjectKind::Group;
  if (w == "preset" || w == "presets")
    return ObjectKind::Preset;
  if (w == "preview" || w == "prvw")
    return ObjectKind::Preview;
  if (w == "timer" || w == "timers")
    return ObjectKind::Timer;
  if(w=="effect"||w=="effects")return ObjectKind::Effect;
  if(w=="layout"||w=="layouts")return ObjectKind::Layout;
  if(w=="filter"||w=="filters")return ObjectKind::Filter;
  if(w=="mask"||w=="masks")return ObjectKind::Mask;
  if(w=="world"||w=="worlds")return ObjectKind::World;
  if(w=="matricks")return ObjectKind::Matricks;
  return ObjectKind::None;
}

// Parses `1 Thru 5 + 8` starting at index i. Stops at the first token that is
// not part of the list, so callers can continue with `At` etc.
// `cmd_addresses` receives one entry per numeric token as (whole, fraction), which is how a preset's
// "<type>.<slot>" address survives parsing. It is filled for every kind because the parser does not yet
// know which kind it is reading; callers that do not want it pass nullptr.
bool parse_number_list(const std::vector<Token>& toks, std::size_t& i,
                       std::vector<NumberRange>& ranges, std::string& error,
                       std::vector<std::pair<int, int>>* cmd_addresses,
                       bool allow_exclusion = false) {
  bool any = false;
  bool excluding = false;
  bool expect_number = true;
  while (i < toks.size()) {
    const Token& t = toks[i];
    const std::string w = lower(t.text);
    if (t.is_number) {
      if (!expect_number) {
        // Two numbers in a row: the second should have had `+` or `Thru`.
        error = "expected + or Thru before " + t.text;
        return false;
      }
      NumberRange r;
      r.from = static_cast<int>(t.number);
      r.to = r.from;
      // A preset address is "<type>.<slot>": two numbers separated by a dot, which `NumberRange`
      // cannot hold. Measured first: without this, `Preset 5.1` and `Preset 5.9` both arrived as 5.
      // The exact value lives in `t.real`, so the split is read from the token's own text rather than
      // recomputed from a truncated integer.
      {
        const std::string& raw = t.text;
        const auto dot = raw.find('.');
        // ONLY a token that actually carries a dot is a typed address. Filling this for flat numbers
        // too made `Store Preset 1` look like a typeless address and turned a working command into a
        // refusal -- caught by the existing programmer and console tests, which is what they are for.
        if (dot != std::string::npos) {
          if (cmd_addresses == nullptr) {
            error = "decimal object numbers are not supported here";
            return false;
          }
          int type = 0, slot = 0;
          const char* first = raw.data();
          const char* split = first + dot;
          const char* last = first + raw.size();
          const auto tr = std::from_chars(first, split, type);
          const auto sr = std::from_chars(split + 1, last, slot);
          if (tr.ec != std::errc{} || tr.ptr != split || sr.ec != std::errc{} || sr.ptr != last) {
            error = "invalid or out of range typed preset address " + raw;
            return false;
          }
          cmd_addresses->push_back({type, slot});
        }
      }
      // Look ahead for `Thru <n>`.
      if (i + 2 < toks.size() && (lower(toks[i + 1].text) == "thru" || lower(toks[i + 1].text) == "t") &&
          toks[i + 2].is_number) {
        if (t.text.find('.') != std::string::npos || toks[i + 2].text.find('.') != std::string::npos) {
          error = "typed/decimal Thru ranges are not implemented; name each exact address";
          return false;
        }
        r.to = static_cast<int>(toks[i + 2].number);
        if (r.to < r.from) {
          error = "Thru range runs backwards";
          return false;
        }
        i += 3;
      } else {
        ++i;
      }
      if (excluding) {
        if (r.from <= 0 || (cmd_addresses && !cmd_addresses->empty())) {
          error = "Exclusion needs positive flat object numbers";
          return false;
        }
        // Split intervals without expanding large object lists. Preserve
        // first-seen selection order and apply later additions left to right.
        std::vector<NumberRange> remaining;
        for (const auto& existing : ranges) {
          if (existing.to < r.from || existing.from > r.to) {
            remaining.push_back(existing);
          } else {
            if (existing.from < r.from) remaining.push_back({existing.from,r.from-1});
            if (existing.to > r.to) remaining.push_back({r.to+1,existing.to});
          }
        }
        ranges = std::move(remaining);
        excluding = false;
      } else {
        ranges.push_back(r);
      }
      any = true;
      expect_number = false;
      continue;
    }
    if (w == "thru") {
      error = "Thru needs a number on both sides";
      return false;
    }
    if (w == "+" || w == "and" || (w == "-" && allow_exclusion)) {
      if (expect_number) {
        error = "expected a number after +";
        return false;
      }
      expect_number = true;
      excluding = w == "-";
      ++i;
      continue;
    }
    break; // some other keyword: the list is finished
  }
  if (expect_number && any) {
    error = "trailing + or - with no number";
    return false;
  }
  if (any && ranges.empty()) {
    error = "selection excludes every object";
    return false;
  }
  if (cmd_addresses && !cmd_addresses->empty() && cmd_addresses->size() != ranges.size()) {
    error = "mixed typed and flat object addresses are not supported";
    return false;
  }
  return true;
}

// Quick-start's positional Time keys denote In Fade, Out Fade, In Delay,
// Out Delay; a repeated key with no value skips that position.
bool parse_store_times(const std::vector<Token>& toks,std::size_t i, FadeTiming& timing,std::string& error) {
  std::array<std::optional<double>*,4> fields{&timing.fade,&timing.out_fade,&timing.delay,&timing.out_delay};
  std::array<bool,4> seen{};
  int positional=0;
  bool any=false;
  while (i<toks.size()) {
    const std::string w=lower(toks[i++].text);
    int slot=-1;
    if (w=="time") slot=positional++;
    else if (w=="fade") slot=0;
    else if (w=="outfade" || w=="downfade") slot=1;
    else if (w=="delay") slot=2;
    else if (w=="outdelay" || w=="downdelay") slot=3;
    if (slot<0 || slot>3 || seen[static_cast<std::size_t>(slot)]) {
      error="Store: invalid or repeated timing field "+w; return false;
    }
    seen[static_cast<std::size_t>(slot)]=true;
    if (i<toks.size() && toks[i].is_number && !toks[i].is_quoted) {
      *fields[static_cast<std::size_t>(slot)]=toks[i++].real;
      any=true;
    } else if (w!="time" || i==toks.size() || lower(toks[i].text)!="time") {
      error="Store: timing needs a nonnegative number"; return false;
    }
  }
  if (!any) { error="Store: no timing value"; return false; }
  return true;
}

// Attribute names the command line accepts after a selector. Deliberately closed
// rather than "any word": a typo like `At 50 Colur` must be refused, not silently
// stored under a name nothing ever outputs. The closed set is the built-in ten plus
// whatever the loaded show declares, so it stays closed while still describing a rig
// this binary has never seen.
// The show's own attribute names, active for the duration of a parse. A function-
// local static rather than a global so it stays inside this translation unit, and a
// pointer rather than a vector so switching vocabulary never copies 233 strings.
const std::vector<std::string>*& active_vocabulary_slot() {
  static const std::vector<std::string>* slot = nullptr;
  return slot;
}

const std::vector<std::string>& active_attribute_names() {
  static const std::vector<std::string> kEmpty;
  const auto* p = active_vocabulary_slot();
  return p == nullptr ? kEmpty : *p;
}

// Installs a show's vocabulary and restores the previous one on destruction. The
// restore matters: without it a single parse with a show loaded would leave that
// show's names accepted forever, so a misspelled attribute would stop being an error
// long after the show it belonged to was gone.
class AttributeVocabularyScope {
public:
  explicit AttributeVocabularyScope(const std::vector<std::string>& names)
      : previous_(active_vocabulary_slot()) {
    active_vocabulary_slot() = names.empty() ? nullptr : &names;
  }
  ~AttributeVocabularyScope() { active_vocabulary_slot() = previous_; }
  AttributeVocabularyScope(const AttributeVocabularyScope&) = delete;
  AttributeVocabularyScope& operator=(const AttributeVocabularyScope&) = delete;

private:
  const std::vector<std::string>* previous_ = nullptr;
};

bool is_attribute_name(const std::string& word) {
  // The value vocabulary has precedence even if a native/custom vocabulary
  // happens to contain one of these words.
  if (word == "full" || word == "zero" || word == "normal" || word == "at" || word == "thru" || word == "please")
    return false;
  std::string possible_value = word;
  if (!possible_value.empty() && possible_value.back() == '%')
    possible_value.pop_back();
  char* end = nullptr;
  if (!possible_value.empty()) static_cast<void>(std::strtod(possible_value.c_str(), &end));
  if (end && end != possible_value.c_str() && *end == '\0')
    return false;

  // The built-in ten are the port's guess at one rig. A show brings its own names
  // (measured 233/210/238 across three real shows, each different), so the parser
  // consults the active vocabulary as well. Recognising a name only lets it parse;
  // whether any fixture has it is still the patch's decision.
  if (word == "dim" || word == "dimmer" || word == "red" || word == "green" ||
      word == "blue" || word == "white" || word == "colour" || word == "color" ||
      word == "pan" || word == "tilt")
    return true;
  const auto& names = active_attribute_names();
  // The show stores names upper-case (GOBO1, STROBEINTENSITY) while the command line
  // is compared in lower case, so the comparison must fold case. A plain find()
  // silently matched nothing, which made the whole vocabulary inert.
  for (const auto& n : names) {
    if (n.size() == word.size() && lower(n) == word)
      return true;
  }
  for (const auto& profile : all_profiles())
    if (profile.imported && profile.has(word))
      return true;
  return false;
}

// Parses an At value: `50`, `Full`, `Zero`, `+10`, `-10`, `50%`.
bool parse_at_value(const std::vector<Token>& toks, std::size_t& i, AtValue& at,
                    std::string& error) {
  if (i >= toks.size()) {
    error = "At needs a value";
    return false;
  }
  const std::string w = lower(toks[i].text);
  if (w == "full" || w == "at" || w == "normal") {
    // At At executes Normal. This port currently has no configurable
    // normal-value user setting, so use the documented default 100%.
    at.mode = AtMode::Full;
    at.percent = 100.0;
    ++i;
    return true;
  }
  if (w == "zero" || w == "0") {
    at.mode = AtMode::Zero;
    at.percent = 0.0;
    ++i;
    return true;
  }

  std::string text = toks[i].text;
  AtMode mode = AtMode::Absolute;
  if (!text.empty() && (text.front() == '+' || text.front() == '-')) {
    mode = text.front() == '+' ? AtMode::RelativeAdd : AtMode::RelativeSub;
    text.erase(text.begin());
  }
  if (text.empty() && mode != AtMode::Absolute) {
    // Separate virtual keys may insert spaces: At + 30 and At - 50.
    if (++i >= toks.size() || toks[i].is_quoted || toks[i].text.starts_with("+") ||
        toks[i].text.starts_with("-")) {
      error = "At relative value needs a number";
      return false;
    }
    text = toks[i].text;
  }
  if (!text.empty() && text.back() == '%')
    text.pop_back();
  if (text.empty()) {
    error = "At needs a value";
    return false;
  }
  char* end = nullptr;
  const double v = std::strtod(text.c_str(), &end);
  if (end == nullptr || end == text.c_str() || *end != '\0') {
    error = "At value is not a number: " + toks[i].text;
    return false;
  }
  if (!std::isfinite(v) || v < 0.0 || v > 100.0) {
    error = "At value out of range 0..100";
    return false;
  }
  at.mode = mode;
  at.percent = v;
  ++i;
  return true;
}

} // namespace

// Defined below; declared here so the error-kind invariant in parse_command()
// is applied in exactly one place.
Command parse_command_inner(const std::string& line, ObjectKind default_keyword);

std::vector<int> Selector::numbers() const {
  std::vector<int> out;
  for (const auto& r : ranges)
    for (int n = r.from; n <= r.to; ++n)
      out.push_back(n);
  std::sort(out.begin(), out.end());
  out.erase(std::unique(out.begin(), out.end()), out.end());
  return out;
}

std::vector<int> Selector::ordered_numbers() const {
  std::vector<int> out;
  std::set<int> seen;
  for (const auto& range : ranges) {
    if (range.from > range.to)
      continue;
    for (int n = range.from;; ++n) {
      if (seen.insert(n).second)
        out.push_back(n);
      if (n == range.to)
        break;
    }
  }
  return out;
}

const char* object_kind_name(ObjectKind kind) {
  switch (kind) {
  case ObjectKind::Fixture:
    return "Fixture";
  case ObjectKind::Channel:
    return "Channel";
  case ObjectKind::Cue:
    return "Cue";
  case ObjectKind::Sequence:
    return "Sequence";
  case ObjectKind::Executor:
    return "Executor";
  case ObjectKind::Group:
    return "Group";
  case ObjectKind::Preset:
    return "Preset";
  case ObjectKind::Macro:
    return "Macro";
  case ObjectKind::Preview:
    return "Preview";
  case ObjectKind::Timer:
    return "Timer";
  case ObjectKind::Effect:return "Effect";
  case ObjectKind::Layout:return "Layout";
  case ObjectKind::Filter:return "Filter";
  case ObjectKind::Mask:return "Mask";
  case ObjectKind::World:return "World";
  case ObjectKind::Matricks:return "MAtricks";
  case ObjectKind::None:
    break;
  }
  return "";
}

static Command parse_command_with_default(const std::string& line, ObjectKind default_keyword) {
  // §A2 #7: on the desk `Please` is the ENTER key and may also be typed as the final word of a
  // command line ("Fixture 1 At 50 Please"). It is a terminator, not an object: stripping a single
  // trailing word `Please` (case-insensitively, after spaces) before parsing makes the typed form
  // agree with pressing the key, which submits the buffer unchanged. A `Please` in the middle or
  // alone is NOT stripped -- `Please` alone has no command to submit and stays an error, as on the
  // desk where ENTER on an empty line does nothing.
  std::string stripped = line;
  {
    std::string trimmed = stripped;
    while (!trimmed.empty() && (trimmed.back() == ' ' || trimmed.back() == '\t'))
      trimmed.pop_back();
    std::string lower = trimmed;
    for (char& ch : lower)
      if (ch >= 'A' && ch <= 'Z')
        ch = static_cast<char>(ch - 'A' + 'a');
    const std::string suffix = " please";
    if (lower.size() > suffix.size() &&
        lower.compare(lower.size() - suffix.size(), suffix.size(), suffix) == 0) {
      stripped = trimmed.substr(0, trimmed.size() - suffix.size());
      while (!stripped.empty() && (stripped.back() == ' ' || stripped.back() == '\t'))
        stripped.pop_back();
    }
  }
  Command cmd = parse_command_inner(stripped, default_keyword);
  // Keep the raw text as the operator typed it (including the terminator) on the flattened command.
  cmd.raw = line;
  // §C8: "Store /?" and "Assign /?" ask for the OPTIONS of that command. The console takes
  // the trailing "?" as a help request on the named verb, not as an object called "/?".
  // Without this the parser answered "Store: unknown object type /?" -- it treated the help
  // request as a misspelled object, the opposite of what the operator asked.
  //
  // Handled before the invalid-kind flattening below on purpose: a help request is neither
  // broken nor waiting, so it must survive as Help with the verb kept for the printed options.
  {
    std::string trimmed = line;
    while (!trimmed.empty() && (trimmed.back() == ' ' || trimmed.back() == '\t'))
      trimmed.pop_back();
    if (trimmed.size() >= 2 && trimmed.compare(trimmed.size() - 2, 2, "/?") == 0) {
      std::string verb_text = trimmed.substr(0, trimmed.size() - 2);
      while (!verb_text.empty() && (verb_text.back() == ' ' || verb_text.back() == '\t'))
        verb_text.pop_back();
      // Only a bare verb becomes help. "Store Cue 1 /?" is not a documented form, and inventing
      // one would be guessing at the console's grammar.
      if (!verb_text.empty() && verb_text.find(' ') == std::string::npos &&
          verb_text.find('\t') == std::string::npos) {
        Command help_cmd;
        help_cmd.kind = CommandKind::Help;
        // The verb the options belong to. `label` is the existing free-text slot on Command, so
        // this costs no new field for a value the command line only echoes.
        help_cmd.label = verb_text;
        return help_cmd;
      }
    }
  }
  // Object addresses must be exact. The numeric tokenizer supports decimal timing and levels,
  // but an unimplemented fractional object cannot silently become the adjacent integer object.
  const auto validate_selector = [](const Selector& sel) -> std::string {
    if (!sel.preset_addresses.empty() && sel.kind != ObjectKind::Preset)
      return "fractional " + std::string(object_kind_name(sel.kind)) + " addresses are not supported";
    if (sel.kind != ObjectKind::Preset && sel.kind != ObjectKind::None)
      for (const auto& range : sel.ranges)
        if (range.from <= 0 || range.to < range.from)
          return std::string(object_kind_name(sel.kind)) + " numbers start at 1";
    return {};
  };
  if (cmd.error.empty() && cmd.kind != CommandKind::Incomplete) {
    for (const auto* sel : {&cmd.target, &cmd.container, &cmd.executor}) {
      const auto error = validate_selector(*sel);
      if (!error.empty()) { cmd.error = error; break; }
    }
    const auto one = [](const Selector& sel) {
      return sel.ranges.size() == 1 && sel.ranges.front().from == sel.ranges.front().to &&
             sel.preset_addresses.size() <= 1;
    };
    if (cmd.error.empty() && (cmd.kind == CommandKind::Copy || cmd.kind == CommandKind::Move) &&
        (!one(cmd.container) || !one(cmd.target)))
      cmd.error = "Copy/Move currently requires one exact source and one exact destination";
    if (cmd.error.empty() && cmd.kind == CommandKind::Label && !one(cmd.target))
      cmd.error = "Label requires one exact object";
    if (cmd.error.empty() && cmd.container.kind == ObjectKind::Sequence &&
        (cmd.kind == CommandKind::Store || cmd.kind == CommandKind::Update ||
         cmd.kind == CommandKind::Delete || cmd.kind == CommandKind::Go || cmd.kind == CommandKind::Goto) &&
        !one(cmd.container))
      cmd.error = "Specify one outer Sequence; no partial operation was performed";
    if (cmd.error.empty() && (cmd.kind == CommandKind::Go || cmd.kind == CommandKind::Goto) &&
        ((!cmd.target.empty() && !one(cmd.target)) || (!cmd.executor.empty() && !one(cmd.executor))))
      cmd.error = "Go/Goto requires one exact target";
  }
  // Invariant enforced in one place instead of at every early return: a command
  // that reports an error must never also present a success kind. Without this,
  // `Store` with no destination was reported as CommandKind::Store plus an
  // error, and a caller checking only the kind would treat it as done.
  //
  // Incomplete is the deliberate exception. A command waiting for its argument still carries a
  // helpful message, but it is NOT invalid: the key press was understood and the desk is waiting
  // for the next click. Flattening it to Invalid here is what made every bare Store/Copy/Delete
  // print a parser error, which spec C8 forbids.
  if (!cmd.error.empty() && cmd.kind != CommandKind::Incomplete)
    cmd.kind = CommandKind::Invalid;
  return cmd;
}

Command parse_command(const std::string& line) {
  return parse_command_with_default(line,ObjectKind::Channel);
}

ObjectKind default_object_keyword(const std::string& line) {
  std::vector<Token> toks;
  std::string error;
  if (!tokenize(line,toks,error) || toks.empty() || toks[0].is_quoted) return ObjectKind::None;
  if (toks.size()==2 && !toks[1].is_quoted && lower(toks[1].text)=="please") toks.pop_back();
  if (toks.size()!=1) return ObjectKind::None;
  const auto kind=kind_from_word(lower(toks[0].text));
  return kind==ObjectKind::Fixture || kind==ObjectKind::Channel ? kind : ObjectKind::None;
}

Command parse_command(const std::string& line,
                      const std::vector<std::string>& known_attributes) {
  return parse_command(line,known_attributes,ObjectKind::Channel);
}

Command parse_command(const std::string& line,
                      const std::vector<std::string>& known_attributes,
                      ObjectKind default_keyword) {
  // Installs the show's vocabulary for the duration of this parse, then restores the
  // previous one. A scoped swap rather than a parameter threaded through every rule:
  // the attribute check sits deep inside the At rules, and passing a list down 800
  // lines of parser would mean touching every signature for one lookup.
  AttributeVocabularyScope scope(known_attributes);
  return parse_command_with_default(line,default_keyword);
}

Command parse_command_inner(const std::string& line,ObjectKind default_keyword) {
  Command cmd;
  cmd.raw = line;

  std::vector<Token> toks;
  std::string error;
  if (!tokenize(line, toks, error)) {
    cmd.error = error;
    return cmd;
  }
  if (toks.empty()) {
    cmd.kind = CommandKind::Empty;
    return cmd;
  }

  // The physical dot key appends a character. A second dot at the end of
  // a flat numeric selector is Zero, not a decimal address. Restrict to
  // selection contexts; quoted labels and preset addresses are untouched.
  const auto first_kind=kind_from_word(lower(toks.front().text));
  if ((toks.front().is_number || first_kind==ObjectKind::Fixture ||
       first_kind==ObjectKind::Channel || toks.size()==1) && !toks.back().is_quoted) {
    const auto& text=toks.back().text;
    if (text.size()>2 && text.ends_with("..") &&
        std::all_of(text.begin(),text.end()-2,[](unsigned char c){return std::isdigit(c)!=0;})) {
      const auto number=text.substr(0,text.size()-2);
      std::vector<Token> split;
      if (tokenize(number+" ..",split,error) && split[0].is_number) {
        toks.pop_back();
        toks.insert(toks.end(),split.begin(),split.end());
      }
    }
  }
  const std::string head = lower(toks[0].text);
  std::size_t i = 0;
  if(!toks[0].is_quoted){
    auto matrix=parse_matricks_route(line);
    if(matrix.recognized){
      if(!matrix.command){cmd.error=matrix.diagnostic;return cmd;}
      cmd.kind=CommandKind::MatricksAction;cmd.matricks_action=matrix.command;
      cmd.matricks_default_keyword=default_keyword;return cmd;
    }
  }

  // Observed channel-page and group assignment syntax. Preserve the two
  // physical address components, never parse them as a decimal or raw DMX.
  const auto integer=[](const Token& token,unsigned max)->unsigned{if(token.is_quoted||token.text.empty())return 0;unsigned v=0;const char* start=token.text.data();const auto end=start+token.text.size();auto r=std::from_chars(start,end,v);return r.ec==std::errc{}&&r.ptr==end&&v>0&&v<=max?v:0u;};
  const auto address=[](const Token& token)->std::pair<unsigned,unsigned>{if(token.is_quoted)return {};const auto& text=token.text;const auto dot=text.find('.');unsigned p=1,v=0;const char* start=text.data(),*end=start+text.size();if(dot!=std::string::npos){auto r=std::from_chars(start,start+dot,p);if(r.ec!=std::errc{}||r.ptr!=start+dot||!p||p>999)return {};start+=dot+1;}auto r=std::from_chars(start,end,v);if(r.ec!=std::errc{}||r.ptr!=end||!v||v>30)return {};return {p,v};};
  if(!toks[0].is_quoted){
    auto object_at=[&](std::size_t at,std::string_view word){return at<toks.size()&&!toks[at].is_quoted&&lower(toks[at].text)==word;};
    std::optional<Stage6ObjectCommand> local;bool recognized=false;using V=Stage6ObjectVerb;
    if(head=="channelpage"){recognized=true;if(toks.size()==2)if(auto id=integer(toks[1],9999))local=Stage6ObjectCommand{V::ChannelPageSelect,id,0,0,{}};}
    else if((head=="store"||head=="label")&&object_at(1,"channelpage")){recognized=true;if(toks.size()==(head=="store"?3u:4u))if(auto id=integer(toks[2],9999))local=Stage6ObjectCommand{head=="store"?V::ChannelPageStore:V::ChannelPageLabel,id,0,0,head=="label"?toks[3].text:std::string{}};}
    else if((head=="lock"||head=="unlock")&&object_at(1,"image")){recognized=true;if(toks.size()==3)if(auto id=integer(toks[2],9999))local=Stage6ObjectCommand{head=="lock"?V::ImageLock:V::ImageUnlock,id,0,0,{}};}
    else if(head=="assign"&&object_at(1,"channel")&&object_at(3,"at")&&object_at(4,"channelfader")){recognized=true;if(toks.size()==6){const auto [p,v]=address(toks[5]);if(auto id=integer(toks[2],std::numeric_limits<int>::max());id&&p&&v)local=Stage6ObjectCommand{V::ChannelAssign,id,p,v,{}};}}
    else if(head=="assign"&&object_at(1,"group")&&object_at(3,"at")&&object_at(4,"executor")){recognized=true;if(toks.size()==6){const auto [p,v]=address(toks[5]);if(auto id=integer(toks[2],9999);id&&p&&v)local=Stage6ObjectCommand{V::GroupMasterAssign,id,p,v,{}};}}
    if(recognized){if(!local){cmd.error="Expected exact local object and physical slot (page.slot)";return cmd;}cmd.kind=CommandKind::Stage6ObjectAction;cmd.stage6_object=std::move(local);return cmd;}
  }

  if ((head==".." && toks.size()==1) ||
      (head=="." && toks.size()==2 && toks[1].text=="." && !toks[1].is_quoted)) {
    if (toks[0].is_quoted) { cmd.error="quoted command is not Zero"; return cmd; }
    cmd.kind=CommandKind::SetAt;
    cmd.target.kind=ObjectKind::Fixture; // current selection
    cmd.at={AtMode::Zero,0.0};
    return cmd;
  }
  if ((head=="ifoutput" || head=="if") && toks.size()==1 && !toks[0].is_quoted) {
    cmd.kind=CommandKind::Select;
    cmd.select_if_output=true;
    return cmd;
  }
  if (head == "clear" || head == "clr" || head=="clearall") {
    if(head=="clearall"&&toks.size()!=1){cmd.error="ClearAll takes no operand";return cmd;}
    cmd.kind = CommandKind::Clear;cmd.clear_all=head=="clearall";
    return cmd;
  }
  // A bare `At ...` acts on the CURRENT SELECTION, which is what the Full key and the
  // encoders do on a desk: you select fixtures, then move them, and nothing is re-named.
  //
  // This started as a special case for Full/Zero, which was already wrong: the encoders
  // send `At +5 PAN` and the parser answered "unknown command: At", so the wheel I had just
  // wired up did nothing but print an error. Going through parse_at_value handles Full,
  // Zero, absolute numbers and relative +/- in one place, and the attribute may lead or
  // trail exactly as it does after an explicit selector.
  if (head == "at" && toks.size() >= 2) {
    ++i;
    cmd.kind = CommandKind::SetAt;
    // An empty range means "the current selection"; see set_at() in programmer.cpp.
    cmd.target = Selector{};
    cmd.target.kind = ObjectKind::Fixture;
    if (i<toks.size()&&lower(toks[i].text)=="preset"){
      ++i;cmd.kind=CommandKind::SetAt;cmd.recall_preset.kind=ObjectKind::Preset;
      if(!parse_number_list(toks,i,cmd.recall_preset.ranges,cmd.error,&cmd.recall_preset.preset_addresses))return cmd;
      if(cmd.recall_preset.ranges.size()!=1||cmd.recall_preset.ranges[0].from!=cmd.recall_preset.ranges[0].to||
         cmd.recall_preset.preset_addresses.size()!=1||cmd.recall_preset.preset_addresses[0].second<=0||i!=toks.size())
        cmd.error="At Preset: name one typed preset address, e.g. 4.1";
      return cmd;
    }
    if (i < toks.size() && !toks[i].is_number && is_attribute_name(lower(toks[i].text))) {
      cmd.attribute = lower(toks[i].text);
      ++i;
    }
    if (!parse_at_value(toks, i, cmd.at, cmd.error))
      return cmd;
    if (cmd.attribute.empty() && i < toks.size() && !toks[i].is_number &&
        is_attribute_name(lower(toks[i].text))) {
      cmd.attribute = lower(toks[i].text);
      ++i;
    }
    if (i < toks.size()) {
      cmd.error = "unexpected trailing " + toks[i].text;
    }
    return cmd;
  }
  if (head == "help" || head == "?") {
    cmd.kind = CommandKind::Help;
    return cmd;
  }
  // Bare `Fade 2.5` / `Delay 1` set the timing the next Store records. The
  // console also accepts these with a selector (`Cue 3 Fade 2`), but acting on
  // an existing cue's timing is not implemented, so only the bare form is
  // accepted here rather than accepting and ignoring the selector.
  if (head == "fade" || head == "delay" || head=="outfade" || head=="outdelay") {
    ++i;
    if (i >= toks.size() || !toks[i].is_number) {
      cmd.error = toks[0].text + " needs a number of seconds";
      return cmd;
    }
    const double seconds = toks[i].real;
    if (seconds < 0.0) {
      cmd.error = toks[0].text + " cannot be negative";
      return cmd;
    }
    ++i;
    if (i < toks.size()) {
      cmd.error = "unexpected trailing " + toks[i].text;
      return cmd;
    }
    cmd.kind = CommandKind::Timing;
    cmd.timing_seconds = seconds;
    cmd.label = head;
    return cmd;
  }
  // Speed master: a rate multiplier for the effect layer. Requires an explicit
  // factor; a bare `Speed` would have to guess between "show me" and "reset to 1",
  // so it is refused instead of guessed.
  if (head == "macro") {
    cmd.kind = CommandKind::Macro;
    ++i;
    if (i >= toks.size() || !toks[i].is_number || toks[i].number < 1 || toks[i].text.find('.') != std::string::npos) {
      cmd.error = "Macro needs an exact integer number, e.g. Macro 1";
      return cmd;
    }
    cmd.target.kind = ObjectKind::Macro;
    cmd.target.ranges.clear();
    NumberRange r;
    r.from = static_cast<int>(toks[i].number);
    r.to = r.from;
    cmd.target.ranges.push_back(r);
    ++i;
    if (i < toks.size()) {
      if (!toks[i].is_quoted) {
        cmd.error = "Macro: the command to store must be quoted";
        return cmd;
      }
      cmd.label = toks[i].text;
      ++i;
    }
    if (i < toks.size()) {
      cmd.error = "unexpected trailing " + toks[i].text;
      return cmd;
    }
    return cmd;
  }
  // Art-Net discovery: `Nodes [host[:port]] [timeout_ms]`. The address form accepts a
  // port because a test -- and a rig with a forwarded port -- cannot answer on 6454.
  if (head == "nodes" || head == "discover") {
    cmd.kind = CommandKind::Nodes;
    ++i;
    if (i < toks.size() && !toks[i].is_number) {
      cmd.path = toks[i].text; // host, optionally host:port
      ++i;
    }
    if (i < toks.size()) {
      if (!toks[i].is_number) {
        cmd.error = "Nodes: expected a timeout in milliseconds, got " + toks[i].text;
        return cmd;
      }
      cmd.timing_seconds = toks[i].real;
      ++i;
    }
    if (i < toks.size()) {
      cmd.error = "unexpected trailing " + toks[i].text;
      return cmd;
    }
    return cmd;
  }
  if (head == "edit") {
    // §B2 `Edit Fixture N` opens the Edit Fixture pop-up. Only Fixture is accepted: the spec names
    // that one, and accepting `Edit Cue` here would claim a dialog this command path does not open.
    ++i;
    if (i >= toks.size()) {
      cmd.error = "Edit needs an object, e.g. Edit Fixture 1";
      return cmd;
    }
    const std::string what = lower(toks[i].text);
    if (what == "timer" || what == "timers") {
      // The desk's `Edit Timer N` opens the Edit Timer pop-up (official Timer Pool help). This
      // port has no pop-up, but the timer parameters are settable by command line, so name the
      // substitute instead of answering with the generic "only Edit Fixture" refusal.
      cmd.error = "Edit Timer: no Edit Timer pop-up in this port; use Assign Timer N /param = value";
      return cmd;
    }
    if (what != "fixture" && what != "fixtures") {
      cmd.error = "Edit: only Edit Fixture is implemented (got " + toks[i].text + ")";
      return cmd;
    }
    ++i;
    std::vector<NumberRange> ranges;
    if (!parse_number_list(toks, i, ranges, cmd.error, nullptr))
      return cmd;
    if (ranges.empty()) {
      cmd.error = "Edit Fixture needs a number";
      return cmd;
    }
    cmd.kind = CommandKind::Edit;
    cmd.target.kind = ObjectKind::Fixture;
    cmd.target.ranges = ranges;
    if (i < toks.size()) {
      cmd.error = "unexpected trailing " + toks[i].text;
      return cmd;
    }
    return cmd;
  }
  // Documented hard-key shortcuts (official Key Overview, evidence/key-overview-shortcuts.tsv).
  //
  // The panel's own keys SEND these words -- `Full `, `Zero `, `Fix ` -- so before this every press
  // typed a word the parser answered "unknown command" to. That is the same defect class as the
  // `Please` key, which was fixed earlier for exactly this reason.
  //
  // Full / Zero take an optional object selector: the documented examples are `Fixture 1 Full` and
  // `Fixture 5 Zero`, where the OBJECT comes first. So they are also accepted as a SUFFIX on an
  // object selector (see the object-selector branch), and here only the bare form is handled:
  // a bare `Full`/`Zero` acts on the current selection, which is what the key does from the desk.
  if (head == "full" || head == "normal" || head == "zero") {
    // `Fixture 1 Full` / `Fixture 5 Zero` are the DOCUMENTED examples, i.e. the object comes FIRST.
    // Those are handled by the object-selector branch below, which accepts these two words as a
    // value. Reaching here means the bare key was pressed, and its meaning is "apply to the current
    // selection" -- so it becomes exactly the At command the desk would run, rather than a second
    // implementation of "write 100%" that could drift from the first.
    ++i;
    if (i < toks.size()) {
      cmd.error = std::string(head == "full" ? "Full" : "Zero") +
                  " takes no argument here: name the object first (Fixture 1 " +
                  (head == "full" ? "Full" : "Zero") + ")";
      return cmd;
    }
    cmd.kind = CommandKind::SetAt;
    cmd.target.kind = ObjectKind::Fixture; // empty ranges = the current selection
    cmd.at.mode = head != "zero" ? AtMode::Full : AtMode::Zero;
    cmd.at.percent = head != "zero" ? 100.0 : 0.0;
    return cmd;
  }
  if (head == "fix") {
    // "Fixes and unfixes an executor for all pages" -- the documented example is
    // `Fix Executor 1.2`, so the executor number is REQUIRED. Without it there is nothing to fix, and
    // guessing which executor would fix the wrong one.
    ++i;
    cmd.kind = CommandKind::Fix;
    if (i >= toks.size()) {
      cmd.kind = CommandKind::Incomplete;
      cmd.error = "Fix needs an executor, e.g. Fix Executor 1";
      return cmd;
    }
    if (lower(toks[i].text) != "executor") {
      cmd.error = "Fix takes an executor, e.g. Fix Executor 1";
      return cmd;
    }
    ++i;
    cmd.target.kind = ObjectKind::Executor;
    if (!parse_number_list(toks, i, cmd.target.ranges, cmd.error, &cmd.target.preset_addresses))
      return cmd;
    if (cmd.target.ranges.empty()) {
      cmd.kind = CommandKind::Incomplete;
      cmd.error = "Fix needs an executor number, e.g. Fix Executor 1";
      return cmd;
    }
    if (i < toks.size()) {
      cmd.error = "Fix takes one executor list, not " + toks[i].text;
      return cmd;
    }
    return cmd;
  }
  if (head == "invert") {
    // Invert Pan|Tilt for the selected fixtures, or for named ones. The axis must be
    // named: guessing which one the user meant would silently mirror the wrong axis,
    // and a mirrored tilt on a mover is very hard to diagnose from the desk.
    ++i;
    if (i < toks.size()) {
      const std::string w = lower(toks[i].text);
      if (w == "pan")
        cmd.invert_pan = true;
      else if (w == "tilt")
        cmd.invert_tilt = true;
      else if (w == "both") {
        cmd.invert_pan = true;
        cmd.invert_tilt = true;
      }
    }
    if (!cmd.invert_pan && !cmd.invert_tilt) {
      cmd.error = "Invert takes Pan, Tilt or Both";
      return cmd;
    }
    ++i;
    // Optional explicit fixture list after the axis: `Invert Pan Fixture 1 Thru 4`.
    if (i < toks.size()) {
      const ObjectKind k = kind_from_word(lower(toks[i].text));
      if (k != ObjectKind::Fixture) {
        cmd.error = "Invert: expected Fixture <n> after the axis";
        return cmd;
      }
      ++i;
      cmd.target.kind = ObjectKind::Fixture;
      if (!parse_number_list(toks, i, cmd.target.ranges, cmd.error, &cmd.target.preset_addresses))
        return cmd;
      if (cmd.target.ranges.empty()) {
        cmd.error = "Invert: needs a fixture number";
        return cmd;
      }
    }
    if (i < toks.size()) {
      cmd.error = "unexpected trailing " + toks[i].text;
      return cmd;
    }
    cmd.kind = CommandKind::Invert;
    return cmd;
  }
  // `List` and `Black` are single-word commands, so they parse trivially -- but they must
  // PARSE, or the key that sends them is dead. That failure happened twice already (FULL, then
  // the encoders), so a test parses every string a control can send.
  if (head == "list") {
    cmd.kind = CommandKind::List;
    // `List [Sequence|Cue|Group|Preset|Fixture]` names WHAT to list. Parsing the word
    // and then ignoring it made `List Fixture` print the cue list -- a reply to a
    // different question than the one asked, which on a desk is worse than refusing.
    if (toks.size() >= 2) {
      const std::string what = lower(toks[1].text);
      if (what == "cue" || what == "cues")
        cmd.target.kind = ObjectKind::Cue;
      else if (what == "sequence" || what == "sequences" || what == "seq")
        cmd.target.kind = ObjectKind::Sequence;
      else if (what == "group" || what == "groups")
        cmd.target.kind = ObjectKind::Group;
      else if (what == "preset" || what == "presets")
        cmd.target.kind = ObjectKind::Preset;
      else if (what == "fixture" || what == "fixtures")
        cmd.target.kind = ObjectKind::Fixture;
      else if (what == "executor" || what == "executors")
        cmd.target.kind = ObjectKind::Executor;
      else {
        cmd.error = "List takes Sequence, Cue, Group, Preset, Fixture or Executor";
        return cmd;
      }
      if (toks.size() > 2) {
        cmd.error = "unexpected trailing " + toks[2].text;
        return cmd;
      }
    }
    return cmd;
  }
  // `Window n [type]`: the console's screen config. A cell's type is what makes the screen a
  // set of windows instead of one page, and it is the only way to put something other than a
  // 3D renderer in the cell the original uses for one.
  if (head == "window" || head == "windows") {
    cmd.kind = CommandKind::Window;
    if (toks.size() < 2) {
      cmd.error = "Window takes a cell number, e.g. Window 3 DMX";
      return cmd;
    }
    if (!toks[1].is_number || toks[1].number < 1 || toks[1].text.find('.') != std::string::npos) {
      cmd.error = "Window needs an exact integer cell number from 1";
      return cmd;
    }
    cmd.window_cell = static_cast<int>(toks[1].number);
    // Everything after the number is the type name, rejoined with spaces so `Cue Sheet` and
    // `CueSheet` both work: a user typing the name they read in the title bar must not be
    // forced to know the internal spelling.
    std::string type;
    for (std::size_t i = 2; i < toks.size(); ++i) {
      if (!type.empty())
        type += ' ';
      type += toks[i].text;
    }
    cmd.window_type = type;
    return cmd;
  }
  if (head == "black" || head == "blackout") {
    cmd.kind = CommandKind::Black;
    if (toks.size() != 1) cmd.error = "Black takes no extra argument";
    return cmd;
  }
  // `Page n`, `FaderPage n`, `ButtonPage n`. A real keyword, not an alias for an executor: the
  // page moves the whole show forward while the executor numbers stay put. `Page` alone reports the
  // current page instead of failing, because that is what an operator typing it alone wants to know.
  if (head == "page" || head == "faderpage" || head == "buttonpage" || head == "fdpage" ||
      head == "btpage") {
    cmd.kind = CommandKind::Page;
    if (head == "faderpage" || head == "fdpage")
      cmd.page_target = Command::PageTarget::Fader;
    else if (head == "buttonpage" || head == "btpage")
      cmd.page_target = Command::PageTarget::Button;
    if (toks.size() < 2)
      return cmd; // no number: report the current page, which is not an error
    if (toks.size() != 2 || !toks[1].is_number || toks[1].number < 1 ||
        toks[1].text.find('.') != std::string::npos) {
      cmd.kind = CommandKind::Invalid;
      cmd.error = "Page needs exactly one integer page number from 1";
      return cmd;
    }
    cmd.page_number = static_cast<int>(toks[1].number);
    return cmd;
  }
  // `Setup` switches the viewport to the patch page, and `Setup Off` (or `Cues`) back. On the
  // console these are separate screens, so the command names the page rather than toggling a
  // mode nobody can see.
  if (head == "setup" || head == "cues") {
    cmd.kind = CommandKind::View;
    const bool wants_setup = head == "setup";
    if (toks.size() > 2) {
      cmd.error = "Setup: unexpected trailing " + toks[2].text;
      return cmd;
    }
    if (toks.size() >= 2) {
      const std::string arg = lower(toks[1].text);
      if (arg == "off" || arg == "cues")
        cmd.view = Command::View::Cues;
      else if (arg == "on" || arg == "setup")
        cmd.view = Command::View::Setup;
      else {
        cmd.error = "Setup: expected On or Off, got " + toks[1].text;
        return cmd;
      }
    } else {
      cmd.view = wants_setup ? Command::View::Setup : Command::View::Cues;
    }
    return cmd;
  }
  if (head == "highlight" || head == "solo" || head == "so") {
    // `Highlight` toggles; `Highlight On` / `Highlight Off` are explicit. A bare
    // toggle is what the console's Highlight key does, so it must not require an
    // argument.
    ++i;
    cmd.kind = head == "highlight" ? CommandKind::Highlight : CommandKind::Solo;
    cmd.highlight_on = true;
    if (i < toks.size()) {
      const std::string w = lower(toks[i].text);
      if (w == "on") {
        cmd.highlight_on = true;
        cmd.highlight_explicit = true;
      } else if (w == "off") {
        cmd.highlight_on = false;
        cmd.highlight_explicit = true;
      } else {
        cmd.error = head + " takes On or Off, not " + toks[i].text;
        return cmd;
      }
      ++i;
    }
    if (i < toks.size()) {
      cmd.error = "unexpected trailing " + toks[i].text;
      return cmd;
    }
    return cmd;
  }
  if (head == "preview" || head == "prvw" || head == "previewedit") {
    // `Preview [Cue n|Executor n]` loads a cue into the Preview editor and enables it without
    // touching DMX output (official Preview help: Preview Cue 5 / Preview Executor 3; no cue means
    // the current cue of the selected executor). `PreviewEdit` (the `Prvw Prvw` toggle) turns the
    // editor on/off. Options the desk offers (add/autoupdate/keepselection/keepprogrammer) are named
    // and refused rather than silently ignored.
    cmd.kind = CommandKind::Preview;
    ++i;
    if (head == "previewedit") {
      cmd.kind = CommandKind::PreviewEdit;
      cmd.preview_edit_on = true;
      if (i < toks.size()) {
        const std::string w = lower(toks[i].text);
        if (w == "on") {
          cmd.preview_edit_on = true;
          cmd.preview_edit_explicit = true;
        } else if (w == "off") {
          cmd.preview_edit_on = false;
          cmd.preview_edit_explicit = true;
        } else {
          cmd.error = "PreviewEdit takes On or Off, not " + toks[i].text;
          return cmd;
        }
        ++i;
      }
      if (i < toks.size()) {
        cmd.error = "unexpected trailing " + toks[i].text;
        return cmd;
      }
      return cmd;
    }
    if (i < toks.size() && (lower(toks[i].text) == "edit" || lower(toks[i].text) == "prvw" ||
                            lower(toks[i].text) == "preview" || lower(toks[i].text) == "previewedit")) {
      // `Prvw Prvw` is the desk's second press of the Prvw key: the PreviewEdit toggle.
      // `Preview Edit` is its long spelling.
      ++i;
      cmd.kind = CommandKind::PreviewEdit;
      cmd.preview_edit_on = true;
      if (i < toks.size()) {
        const std::string w = lower(toks[i].text);
        if (w == "on") {
          cmd.preview_edit_on = true;
          cmd.preview_edit_explicit = true;
        } else if (w == "off") {
          cmd.preview_edit_on = false;
          cmd.preview_edit_explicit = true;
        } else {
          cmd.error = "Preview Edit takes On or Off, not " + toks[i].text;
          return cmd;
        }
        ++i;
      }
      if (i < toks.size()) {
        cmd.error = "unexpected trailing " + toks[i].text;
        return cmd;
      }
      return cmd;
    }
    if (i < toks.size()) {
      const std::string arg = lower(toks[i].text);
      if (arg == "add" || arg == "autoupdate" || arg == "keepselection" ||
          arg == "keepprogrammer") {
        cmd.error = "Preview: the " + toks[i].text + " option is not implemented in this port";
        return cmd;
      }
      const ObjectKind k = kind_from_word(arg);
      if (k == ObjectKind::Cue || k == ObjectKind::Executor) {
        cmd.target.kind = k;
        ++i;
        if (!parse_number_list(toks, i, cmd.target.ranges, cmd.error, &cmd.target.preset_addresses))
          return cmd;
        if (cmd.target.ranges.empty()) {
          cmd.error = std::string("Preview ") + object_kind_name(k) + " needs a number";
          return cmd;
        }
      } else if (toks[i].is_number) {
        // `Preview 5` means Cue 5, as `Goto 5` does.
        cmd.target.kind = ObjectKind::Cue;
        if (!parse_number_list(toks, i, cmd.target.ranges, cmd.error, &cmd.target.preset_addresses))
          return cmd;
      } else {
        cmd.error = "Preview: unknown target " + toks[i].text;
        return cmd;
      }
      if (i < toks.size()) {
        cmd.error = "unexpected trailing " + toks[i].text;
        return cmd;
      }
    }
    return cmd;
  }
  // Timer: object keyword. `Timer N` selects/reports timer N; `Go Timer N`, `Pause Timer N`,
  // `Off Timer N` and `Assign Timer N /param = value` are handled by their own verbs. Timer 1 is
  // the predefined, non-editable stopwatch (official Timer keyword help, 3.9).
  if (head == "timer" || head == "timers") {
    cmd.kind = CommandKind::Timer;
    ++i;
    if (i >= toks.size() || !toks[i].is_number) {
      cmd.error = "Timer needs a number, e.g. Timer 1";
      return cmd;
    }
    cmd.target.kind = ObjectKind::Timer;
    if (!parse_number_list(toks, i, cmd.target.ranges, cmd.error, nullptr))
      return cmd;
    if (cmd.target.ranges.empty()) {
      cmd.error = "Timer needs a number";
      return cmd;
    }
    if (i < toks.size()) {
      cmd.error = "unexpected trailing " + toks[i].text;
      return cmd;
    }
    return cmd;
  }
  if (head == "goback" || head == "gob" || head == "go-" ||
      (head == "go" && toks.size() > 1 && toks[1].text == "-") ||
      head == "flash" || head == "fla" || head == "toggle" || head == "tog" || head == "on") {
    cmd.kind = CommandKind::PlaybackFunction;
    ++i;
    if (head == "go") {
      ++i;
      cmd.playback_function = ButtonFunction::GoBack;
    } else if (head == "on") {
      cmd.playback_function = ButtonFunction::Toggle;
      cmd.playback_switch = 1;
    } else {
      cmd.playback_function = *parse_button_function(head);
    }
    if (cmd.playback_function == ButtonFunction::Flash && i < toks.size()) {
      const auto qualifier = lower(toks[i].text);
      if (qualifier == "on" || qualifier == "off") {
        cmd.playback_switch = qualifier == "on" ? 1 : 0;
        ++i;
      }
    }
    if (i >= toks.size() || kind_from_word(lower(toks[i].text)) != ObjectKind::Executor) {
      cmd.error = "Playback function: expected Executor N";
      return cmd;
    }
    ++i;
    cmd.target.kind = ObjectKind::Executor;
    if (!parse_number_list(toks, i, cmd.target.ranges, cmd.error, nullptr))
      return cmd;
    if (cmd.target.ranges.empty() || i != toks.size())
      cmd.error = "Playback function: expected an executor list without extra options";
    return cmd;
  }
  // Pause toggles a timer or sequence, directly or through an executor. On/Off
  // sets rather than toggles the pause state.
  if (head == "pause") {
    ++i;
    if (i < toks.size()) {
      const std::string w = lower(toks[i].text);
      if (w == "on" || w == "off") {
        cmd.pause_explicit = true;
        cmd.pause_on = w == "on";
        ++i;
      }
    }
    if (i < toks.size()) {
      const ObjectKind k = kind_from_word(lower(toks[i].text));
      if (k == ObjectKind::Timer) {
        cmd.kind = CommandKind::Pause;
        cmd.target.kind = k;
        ++i;
        if (!parse_number_list(toks, i, cmd.target.ranges, cmd.error, nullptr))
          return cmd;
        if (cmd.target.ranges.empty()) {
          cmd.error = "Pause Timer needs a number";
          return cmd;
        }
        if (i < toks.size()) {
          cmd.error = "unexpected trailing " + toks[i].text;
          return cmd;
        }
        return cmd;
      }
      if (k == ObjectKind::Executor || k == ObjectKind::Sequence) {
        cmd.kind = CommandKind::PlaybackFunction;
        cmd.playback_function = ButtonFunction::Pause;
        cmd.playback_switch = cmd.pause_explicit ? (cmd.pause_on ? 1 : 0) : -1;
        cmd.target.kind = k;
        ++i;
        if (!parse_number_list(toks, i, cmd.target.ranges, cmd.error, nullptr))
          return cmd;
        if (cmd.target.ranges.empty() || i != toks.size())
          cmd.error = "Pause: expected an executor or sequence list";
        return cmd;
      }
    }
    if (i == toks.size()) {
      cmd.kind = CommandKind::PlaybackFunction;
      cmd.playback_function = ButtonFunction::Pause;
      cmd.playback_switch = cmd.pause_explicit ? (cmd.pause_on ? 1 : 0) : -1;
      return cmd; // bare Pause addresses the selected sequence, as bare Go does
    }
    cmd.error = "Pause: expected Timer, Sequence or Executor";
    return cmd;
  }
  // Top: `Top Timer N` resets the timer to its start (the desk's Top keyword jumps to the top of
  // a list; on timers that is the beginning).
  if (head == "top") {
    ++i;
    if (i < toks.size() && kind_from_word(lower(toks[i].text)) == ObjectKind::Timer) {
      cmd.kind = CommandKind::Top;
      cmd.target.kind = ObjectKind::Timer;
      ++i;
      if (!parse_number_list(toks, i, cmd.target.ranges, cmd.error, nullptr))
        return cmd;
      if (cmd.target.ranges.empty()) {
        cmd.error = "Top Timer needs a number";
        return cmd;
      }
      if (i < toks.size()) {
        cmd.error = "unexpected trailing " + toks[i].text;
        return cmd;
      }
      return cmd;
    }
    if (i < toks.size() && kind_from_word(lower(toks[i].text)) == ObjectKind::Executor) {
      cmd.kind = CommandKind::Top;
      cmd.target.kind = ObjectKind::Executor;
      ++i;
      if (!parse_number_list(toks, i, cmd.target.ranges, cmd.error, nullptr))
        return cmd;
      if (cmd.target.ranges.empty() || i != toks.size())
        cmd.error = "Top Executor needs a number";
      return cmd;
    }
    cmd.error = "Top: expected Timer or Executor";
    return cmd;
  }
  // Restart: `Restart Timer N` restarts a timer. The bare keyword restarts the APPLICATION on the
  // desk, which this port does not do.
  if (head == "restart") {
    ++i;
    if (i < toks.size() && kind_from_word(lower(toks[i].text)) == ObjectKind::Timer) {
      cmd.kind = CommandKind::Restart;
      cmd.target.kind = ObjectKind::Timer;
      ++i;
      if (!parse_number_list(toks, i, cmd.target.ranges, cmd.error, nullptr))
        return cmd;
      if (cmd.target.ranges.empty()) {
        cmd.error = "Restart Timer needs a number";
        return cmd;
      }
      if (i < toks.size()) {
        cmd.error = "unexpected trailing " + toks[i].text;
        return cmd;
      }
      return cmd;
    }
    cmd.error = "Restart: only Restart Timer is implemented in this port (application restart is not)";
    return cmd;
  }
  if (head == "cmd") {
    // §E CMD (Scr) switches to the main Command Screen. This port has ONE screen row and the command
    // line is always present, so there is no second command screen to switch to. Name that instead of
    // letting the panel button answer "unknown command: Cmd".
    cmd.error = "CMD: this port has one command screen; the command line is always visible";
    return cmd;
  }
  if (head == "shortcut") {
    // §E lists Shortcut (Ins) as a screen switch, and the panel draws the button, but this port has no
    // hardware-shortcut MODE: every key already does one fixed thing. Refusing by NAME is the honest
    // answer -- a flag no behaviour reads would be the decorative stub the spec forbids, and
    // "unknown command" would be a lie because the button exists on screen.
    cmd.error =
        "Shortcut: this port has no hardware-shortcut mode to toggle (the key has a fixed meaning)";
    return cmd;
  }
  if (head == "speed") {
    ++i;
    if (i >= toks.size() || !toks[i].is_number) {
      cmd.error = "Speed needs a factor, e.g. Speed 2";
      return cmd;
    }
    const double factor = toks[i].real;
    if (factor <= 0.0) {
      cmd.error = "Speed must be positive";
      return cmd;
    }
    ++i;
    if (i < toks.size()) {
      cmd.error = "unexpected trailing " + toks[i].text;
      return cmd;
    }
    cmd.kind = CommandKind::Speed;
    cmd.speed_factor = factor;
    return cmd;
  }
  if (head == "select") {
    cmd.explicit_select=true;
    // `Select` had no parser branch at all, so `Select Executor 201` -- the documented way to choose
    // an executor, and what the Select key plus a cell means -- came back Invalid. Select chooses an
    // object to work on; it starts nothing, which is why it is not Go.
    cmd.kind = CommandKind::Select;
    ++i;
    if (i >= toks.size()) {
      // Pressing the key alone leaves the command WAITING for an object. The desk does not scold
      // the operator here; it waits for the next click. Spec C8: an incomplete command is not an
      // unknown command.
      cmd.kind = CommandKind::Incomplete;
      cmd.error = "Select needs an object, e.g. Select Executor 201";
      return cmd;
    }
    const ObjectKind k = kind_from_word(lower(toks[i].text));
    if (k == ObjectKind::None) {
      cmd.error = "Select: unknown object type " + toks[i].text;
      return cmd;
    }
    cmd.target.kind = k;
    ++i;
    if (!parse_number_list(toks, i, cmd.target.ranges, cmd.error, &cmd.target.preset_addresses))
      return cmd;
    if (cmd.target.ranges.empty()) {
      cmd.error = "Select needs an object number";
      return cmd;
    }
    if (i < toks.size()) cmd.error = "Select: unexpected trailing " + toks[i].text;
    return cmd;
  }
  if (head == "off") {
    cmd.kind = CommandKind::Off;
    ++i;
    if (i < toks.size()) {
      const ObjectKind k = kind_from_word(lower(toks[i].text));
      if (k == ObjectKind::None) {
        cmd.error = "Off: unknown object type " + toks[i].text;
        return cmd;
      }
      cmd.target.kind = k;
      ++i;
      // `Off Preview` / `Off Prvw` closes the preview and needs no object number: it is a single
      // state on the desk, not a pool entry.
      if (k == ObjectKind::Preview) {
        if (i < toks.size()) {
          cmd.error = "unexpected trailing " + toks[i].text;
          return cmd;
        }
        return cmd;
      }
      if (!parse_number_list(toks, i, cmd.target.ranges, cmd.error, &cmd.target.preset_addresses))
        return cmd;
      if (cmd.target.ranges.empty()) {
        cmd.error = "Off needs an object number";
        return cmd;
      }
    }
    if (i < toks.size()) cmd.error = "Off: unexpected trailing " + toks[i].text;
    return cmd;
  }
  if (head == "go" || head == "goto") {
    const bool is_goto = head == "goto";
    const auto consume_snap = [&] {
      if (is_goto && i+2==toks.size() && lower(toks[i].text)=="time" &&
          toks[i+1].is_number && toks[i+1].real==0.0) {
        i+=2; cmd.goto_snap=true;
      }
    };
    cmd.kind = is_goto ? CommandKind::Goto : CommandKind::Go;
    ++i;
    // `Go` with nothing after it acts on the current executor.
    if (i >= toks.size())
      return cmd;
    const ObjectKind k = kind_from_word(lower(toks[i].text));
    if (k == ObjectKind::Timer) {
      if (is_goto) {
        cmd.error = "Goto Timer: timers have no cue list; use Go Timer N, Top Timer N or Restart Timer N";
        return cmd;
      }
      cmd.target.kind = ObjectKind::Timer;
      ++i;
      if (!parse_number_list(toks, i, cmd.target.ranges, cmd.error, nullptr))
        return cmd;
      if (cmd.target.ranges.empty()) {
        cmd.error = "Go Timer needs a number";
        return cmd;
      }
      if (i < toks.size()) {
        cmd.error = "unexpected trailing " + toks[i].text;
        return cmd;
      }
      return cmd;
    }
    if (k == ObjectKind::None) {
      // `Goto 5` means Cue 5.
      if (is_goto && toks[i].is_number) {
        cmd.target.kind = ObjectKind::Cue;
        if (!parse_number_list(toks, i, cmd.target.ranges, cmd.error, &cmd.target.preset_addresses))
          return cmd;
        consume_snap();
        if (i < toks.size()) cmd.error = "Goto: unexpected trailing " + toks[i].text;
        return cmd;
      }
      cmd.error = std::string(is_goto ? "Goto" : "Go") + ": unknown object type " +
                  toks[i].text;
      return cmd;
    }
    cmd.target.kind = k;
    ++i;
    if (!parse_number_list(toks, i, cmd.target.ranges, cmd.error, &cmd.target.preset_addresses))
      return cmd;
    if (cmd.target.ranges.empty()) {
      cmd.error = std::string(is_goto ? "Goto" : "Go") + " needs a number";
      return cmd;
    }
    // `Go Sequence 2 Cue 1` names both. `Go Sequence 3` on its own is also valid
    // on the console and means "next cue of sequence 3", so a missing Cue is kept
    // as a sequence target rather than rejected.
    if (cmd.target.kind == ObjectKind::Sequence && i < toks.size()) {
      const ObjectKind k1 = kind_from_word(lower(toks[i].text));
      if (k1 != ObjectKind::Cue) {
        cmd.error = std::string(is_goto ? "Goto" : "Go") +
                    " Sequence must be followed by Cue, not " + toks[i].text;
        return cmd;
      }
      ++i;
      cmd.container.kind = ObjectKind::Sequence;
      cmd.container.ranges = cmd.target.ranges;
      cmd.container.preset_addresses = cmd.target.preset_addresses;
      cmd.target = Selector{};
      cmd.target.kind = ObjectKind::Cue;
      if (!parse_number_list(toks, i, cmd.target.ranges, cmd.error, &cmd.target.preset_addresses))
        return cmd;
      if (cmd.target.ranges.empty()) {
        cmd.error = std::string(is_goto ? "Goto" : "Go") + " Sequence needs a Cue number";
        return cmd;
      }
    }
    consume_snap();
    if (i < toks.size()) {
      // `Goto Cue 5 Executor 201` names the cue AND the executor playing it. Executor is an
      // OPTIONAL tail here, not a second object type for the verb, so it is parsed into the
      // container while the cue stays the target. Without this the whole command was Invalid and
      // the spec's own example silently did nothing.
      const ObjectKind k2 = kind_from_word(lower(toks[i].text));
      if (k2 == ObjectKind::Executor) {
        ++i;
        cmd.container.kind = cmd.container.kind == ObjectKind::None ? ObjectKind::Cue
                                                                    : cmd.container.kind;
        // The executor goes in its own selector; the cue number stays in target.
        Selector exec_sel;
        exec_sel.kind = ObjectKind::Executor;
        if (!parse_number_list(toks, i, exec_sel.ranges, cmd.error, nullptr))
          return cmd;
        if (exec_sel.ranges.empty()) {
          cmd.error = std::string(is_goto ? "Goto" : "Go") + " Executor needs a number";
          return cmd;
        }
        cmd.executor = exec_sel;
        consume_snap();
        if (i < toks.size()) {
          cmd.error = std::string(is_goto ? "Goto" : "Go") + ": unexpected trailing " +
                      toks[i].text;
          return cmd;
        }
        return cmd;
      }
      cmd.error = std::string(is_goto ? "Goto" : "Go") + ": unexpected trailing " +
                  toks[i].text;
      return cmd;
    }
    return cmd;
  }
  // Copy/Move use the console's `Copy Cue 1 At Cue 2` form: source first, then
  // `At`, then the destination. Without `At` the destination would be ambiguous,
  // so it is required rather than guessed.
  if (head == "copy" || head == "move") {
    cmd.kind = (head == "copy") ? CommandKind::Copy : CommandKind::Move;
    ++i;
    const ObjectKind k = (i < toks.size()) ? kind_from_word(lower(toks[i].text))
                                           : ObjectKind::None;
    if (k == ObjectKind::None) {
      // Copy / Move with no object: waiting for the source, not an invalid command.
      cmd.kind = CommandKind::Incomplete;
      cmd.error = toks[0].text + ": expected an object, e.g. " + toks[0].text +
                  " Cue 1 At Cue 2";
      return cmd;
    }
    cmd.container.kind = k;
    ++i;
    if (!parse_number_list(toks, i, cmd.container.ranges, cmd.error,
                           &cmd.container.preset_addresses))
      return cmd;
    if (cmd.container.ranges.empty()) {
      cmd.error = toks[0].text + " needs a source number";
      return cmd;
    }
    if (i >= toks.size() || lower(toks[i].text) != "at") {
      cmd.error = toks[0].text + " needs 'At' before the destination";
      return cmd;
    }
    ++i;
    const ObjectKind k2 = (i < toks.size()) ? kind_from_word(lower(toks[i].text))
                                            : ObjectKind::None;
    if (k2 == ObjectKind::None) {
      cmd.error = toks[0].text + ": expected a destination object";
      return cmd;
    }
    if (k2 != k) {
      cmd.error = toks[0].text + ": source and destination must be the same type";
      return cmd;
    }
    cmd.target.kind = k2;
    ++i;
    if (!parse_number_list(toks, i, cmd.target.ranges, cmd.error, &cmd.target.preset_addresses))
      return cmd;
    if (cmd.target.ranges.empty()) {
      cmd.error = toks[0].text + " needs a destination number";
      return cmd;
    }
    if (i < toks.size()) cmd.error = toks[0].text + ": unexpected trailing " + toks[i].text;
    return cmd;
  }
  if (head == "delete") {
    cmd.kind = CommandKind::Delete;
    ++i;
    if (i >= toks.size()) {
      cmd.kind = CommandKind::Incomplete;
      cmd.error = "Delete needs an object";
      return cmd;
    }
    // `Delete Sequence 95 Cue 1`: the sequence QUALIFIES a cue, so it goes in the
    // container and the cue in the target. Reading the first word as the object type made
    // this parse as "delete sequence 95", which the console then refused -- so naming a
    // sequence was accepted by the parser and impossible to act on.
    if (lower(toks[i].text) == "sequence" && i + 1 < toks.size()) {
      ++i;
      if (!parse_number_list(toks, i, cmd.container.ranges, cmd.error, nullptr))
        return cmd;
      cmd.container.kind = ObjectKind::Sequence;
      if (cmd.container.ranges.empty()) {
        cmd.error = "Delete Sequence needs a number";
        return cmd;
      }
      if (i < toks.size() && lower(toks[i].text) == "cue") {
        ++i;
        cmd.target.kind = ObjectKind::Cue;
        if (!parse_number_list(toks, i, cmd.target.ranges, cmd.error, &cmd.target.preset_addresses))
          return cmd;
        if (cmd.target.ranges.empty()) {
          cmd.error = "Delete needs a cue number";
          return cmd;
        }
        if (i < toks.size()) cmd.error = "Delete Cue: unexpected trailing " + toks[i].text;
        return cmd;
      }
      if (i < toks.size()) {
        cmd.error = "Delete Sequence: unexpected " + toks[i].text + "; expected Cue or end of command";
        return cmd;
      }
      cmd.target.kind = ObjectKind::Sequence;
      cmd.target.ranges = cmd.container.ranges;
      cmd.container = Selector{};
      return cmd;
    }
    const ObjectKind k = kind_from_word(lower(toks[i].text));
    if (k == ObjectKind::None) {
      cmd.error = "Delete: unknown object type " + toks[i].text;
      return cmd;
    }
    cmd.target.kind = k;
    ++i;
    if (!parse_number_list(toks, i, cmd.target.ranges, cmd.error, &cmd.target.preset_addresses))
      return cmd;
    if (cmd.target.ranges.empty()) {
      cmd.error = "Delete needs a number";
      return cmd;
    }
    if (i < toks.size()) cmd.error = "Delete: unexpected trailing " + toks[i].text;
    return cmd;
  }
  // Independent Stage 3D placement. Signed coordinates are parsed separately
  // from fixture IDs/timing, so a minus sign cannot modify selection grammar.
  if (head == "stageposition") {
    cmd.kind = CommandKind::StagePosition;
    if (toks.size() < 4 || toks[1].is_quoted || lower(toks[1].text) != "fixture" || toks[2].is_quoted) {
      cmd.error = "StagePosition: expected Fixture <ID> X <m> Y <m> Z <m> [Yaw <deg> Pitch <deg>] or Auto";
      return cmd;
    }
    const auto& id = toks[2].text;
    const auto id_result = std::from_chars(id.data(), id.data()+id.size(), cmd.stage_fixture);
    if (id_result.ec != std::errc{} || id_result.ptr != id.data()+id.size() ||
        cmd.stage_fixture < 1 || cmd.stage_fixture > 1000000) {
      cmd.error = "StagePosition requires one positive integer Fixture ID";
      return cmd;
    }
    cmd.target.kind = ObjectKind::Fixture;
    cmd.target.ranges.push_back({cmd.stage_fixture, cmd.stage_fixture});
    if (toks.size() == 4 && !toks[3].is_quoted && lower(toks[3].text) == "auto") {
      cmd.stage_auto = true;
      return cmd;
    }
    std::set<std::string> seen;
    for (i=3; i<toks.size(); i+=2) {
      const auto axis=lower(toks[i].text);
      if (toks[i].is_quoted || i+1>=toks.size() || toks[i+1].is_quoted || !seen.insert(axis).second) {
        cmd.error = "StagePosition: missing, quoted or duplicate axis field";
        return cmd;
      }
      double* dest = nullptr;
      double bound = 10000.0;
      if (axis=="x") dest=&cmd.stage_x;
      else if (axis=="y") dest=&cmd.stage_y;
      else if (axis=="z") dest=&cmd.stage_z;
      else if (axis=="yaw") {dest=&cmd.stage_yaw; bound=360.0;}
      else if (axis=="pitch") {dest=&cmd.stage_pitch; bound=180.0;}
      else {cmd.error="StagePosition: unknown axis " + axis; return cmd;}
      std::string_view raw=toks[i+1].text;
      if (!raw.empty() && raw.front()=='+') raw.remove_prefix(1);
      if (raw.empty()) {cmd.error="StagePosition: missing numeric value"; return cmd;}
      const auto value=std::from_chars(raw.data(),raw.data()+raw.size(),*dest);
      if (value.ec!=std::errc{} || value.ptr!=raw.data()+raw.size() || !std::isfinite(*dest) || std::abs(*dest)>bound) {
        cmd.error="StagePosition: invalid or out-of-range " + axis;
        return cmd;
      }
    }
    if (!seen.count("x") || !seen.count("y") || !seen.count("z"))
      cmd.error="StagePosition requires X, Y and Z in metres";
    return cmd;
  }
  // Save / Load take a path. Quoted or bare both work, because a console user
  // types a path without ceremony and a path may contain no spaces.
  // `Patch Fixture 1 At Universe 2 Address 10`. Every part is required: a patch
  // needs a fixture, a universe and an address, and guessing any of them would put
  // a fixture on channels nobody asked for.
  if (head == "patch") {
    cmd.kind = CommandKind::Patch;
    ++i;
    const ObjectKind k =
        (i < toks.size()) ? kind_from_word(lower(toks[i].text)) : ObjectKind::None;
    if (k != ObjectKind::Fixture) {
      cmd.error = "Patch: expected 'Patch Fixture <n> At Universe <u> Address <a>'";
      return cmd;
    }
    ++i;
    if (i >= toks.size() || !toks[i].is_number) {
      cmd.error = "Patch: expected a fixture number";
      return cmd;
    }
    if (toks[i].number < 1 || toks[i].real != static_cast<double>(toks[i].number)) {
      cmd.error = "Patch: fixture numbers start at 1";
      return cmd;
    }
    cmd.target.kind = ObjectKind::Fixture;
    cmd.target.ranges.push_back(
        NumberRange{static_cast<int>(toks[i].number), static_cast<int>(toks[i].number)});
    ++i;
    if (i >= toks.size() || lower(toks[i].text) != "at") {
      cmd.error = "Patch: expected 'At Universe <u> Address <a>'";
      return cmd;
    }
    ++i;
    if (i >= toks.size() || lower(toks[i].text) != "universe") {
      cmd.error = "Patch: expected 'Universe' after At";
      return cmd;
    }
    ++i;
    if (i >= toks.size() || !toks[i].is_number) {
      cmd.error = "Patch: expected a universe number";
      return cmd;
    }
    if (toks[i].number < 1 || toks[i].number > 65535 ||
        toks[i].real != static_cast<double>(toks[i].number)) {
      cmd.error = "Patch: universe must be 1..65535";
      return cmd;
    }
    cmd.patch_universe = static_cast<std::uint16_t>(toks[i].number);
    ++i;
    if (i >= toks.size() || lower(toks[i].text) != "address") {
      cmd.error = "Patch: expected 'Address <a>' after the universe";
      return cmd;
    }
    ++i;
    if (i >= toks.size() || !toks[i].is_number) {
      cmd.error = "Patch: expected an address";
      return cmd;
    }
    if (toks[i].number < 1 || toks[i].number > 512 ||
        toks[i].real != static_cast<double>(toks[i].number)) {
      cmd.error = "Patch: address must be 1..512";
      return cmd;
    }
    cmd.patch_address = static_cast<std::uint16_t>(toks[i].number);
    ++i;
    // Optional footprint: a real fixture occupies several channels, and assuming
    // one would let the next fixture be patched into the middle of it.
    if (i < toks.size() && lower(toks[i].text) == "footprint") {
      ++i;
      if (i >= toks.size() || !toks[i].is_number) {
        cmd.error = "Patch: expected a footprint";
        return cmd;
      }
      if (toks[i].number < 1 || toks[i].number > 512 ||
        toks[i].real != static_cast<double>(toks[i].number)) {
        cmd.error = "Patch: footprint must be 1..512";
        return cmd;
      }
      cmd.patch_footprint = static_cast<std::uint16_t>(toks[i].number);
      cmd.patch_has_footprint = true;
      ++i;
    }
    // Optional type: names the fixture's channel layout so attributes land on real
    // channels. Without it a multi-channel fixture can only light channel 1.
    if (i < toks.size() && lower(toks[i].text) == "type") {
      ++i;
      if (i >= toks.size()) {
        cmd.error = "Patch: expected a fixture type after Type";
        return cmd;
      }
      cmd.patch_type = toks[i].text;
      ++i;
    }
    if (i < toks.size()) {
      cmd.error = "Patch: unexpected trailing " + toks[i].text;
      return cmd;
    }
    return cmd;
  }
  if (head == "effect") {
    cmd.kind = CommandKind::Effect;
    ++i;
    if (i >= toks.size() || !toks[i].is_number || toks[i].number < 1 || toks[i].text.find('.') != std::string::npos) {
      cmd.error = "Effect needs an exact integer number, e.g. Effect 1 Period 2 Fixture 1 Thru 4";
      return cmd;
    }
    cmd.effect_number = static_cast<int>(toks[i].number);
    ++i;
    bool have_period = false, have_fixtures = false;
    bool have_param = false;
    while (i < toks.size()) {
      const std::string w = lower(toks[i].text);
      if (w == "period" || w == "width" || w == "base" || w == "phase" || w == "low" ||
          w == "high") {
        const std::string key = w;
        ++i;
        if (i >= toks.size() || !toks[i].is_number) {
          cmd.error = "Effect " + key + " needs a number";
          return cmd;
        }
        const double v = toks[i].real;
        ++i;
        if (key == "period") {
          // A zero or negative period has no meaning and would make the sampler
          // divide by zero, so it is rejected instead of clamped silently.
          if (v <= 0.0) {
            cmd.error = "Effect Period must be greater than 0";
            return cmd;
          }
          cmd.effect_period = v;
          cmd.effect_has_period = true;
          have_period = true;
          have_param = true;
        } else if (key == "width") {
          if (v < 0.0 || v > 100.0) {
            cmd.error = "Effect Width must be between 0 and 100";
            return cmd;
          }
          cmd.effect_width = v;
          cmd.effect_has_width = true;
          have_param = true;
        } else if (key == "base") {
          if (v < 0.0 || v > 100.0) {
            cmd.error = "Effect Base must be between 0 and 100";
            return cmd;
          }
          cmd.effect_base = v;
          cmd.effect_has_base = true;
          have_param = true;
        } else if (key == "phase") {
          if (v < 0.0 || v > 1.0) {
            cmd.error = "Effect Phase must be between 0 and 1 (one cycle)";
            return cmd;
          }
          cmd.effect_phase = v;
          cmd.effect_has_phase = true;
          have_param = true;
        } else if (key == "low") {
          if (v < 0.0 || v > 100.0) {
            cmd.error = "Effect Low must be between 0 and 100";
            return cmd;
          }
          cmd.effect_low = v;
          cmd.effect_has_low = true;
          have_param = true;
        } else if (key == "high") {
          if (v < 0.0 || v > 100.0) {
            cmd.error = "Effect High must be between 0 and 100";
            return cmd;
          }
          cmd.effect_high = v;
          cmd.effect_has_high = true;
          have_param = true;
        }
        continue;
      }
      if (w == "form") {
        // `Effect 1 Form Sin` -- the waveform name is a word, not a number.
        ++i;
        if (i >= toks.size()) {
          cmd.error = "Effect Form needs a name";
          return cmd;
        }
        // Advance past the name as well. Reading it without ++i made the word be
        // taken as the value and then re-read as the next token, so every
        // `Form Sin` failed with "unexpected sin".
        cmd.effect_form = toks[i].text;
        ++i;
        cmd.effect_has_form = true;
        have_param = true;
        continue;
      }
      if (w == "fixture" || w == "fixtures") {
        ++i;
        std::vector<NumberRange> ranges;
        if (!parse_number_list(toks, i, ranges, cmd.error, nullptr))
          return cmd;
        if (ranges.empty()) {
          cmd.error = "Effect Fixture needs a number";
          return cmd;
        }
        Selector s;
        s.kind = ObjectKind::Fixture;
        s.ranges = ranges;
        for (int n : s.numbers())
          cmd.effect_fixtures.push_back(n);
        have_fixtures = true;
        cmd.effect_has_fixtures = true;
        have_param = true;
        continue;
      }
      cmd.error = "Effect: unexpected " + toks[i].text;
      return cmd;
    }
    // An effect with no fixtures would have nothing to move and would still appear in the
    // effect list, which looks like it works. `Effect n Low 10 High 90` (Effect Layers, row 56)
    // edits an EXISTING effect's layer values, so parameter-only commands are parsed here and the
    // console decides whether effect n exists (refusal "Effect n does not exist" otherwise).
    if (!have_fixtures && !have_param) {
      cmd.error = "Effect needs at least one Fixture";
      return cmd;
    }
    if (!have_period)
      cmd.effect_period = 1.0; // a stated default, not a hidden one
    return cmd;
  }
  if (head == "save" || head == "load") {
    ++i;
    if (i >= toks.size()) {
      cmd.error = toks[0].text + " needs a file path";
      return cmd;
    }
    cmd.path = toks[i].text;
    ++i;
    if (i < toks.size()) {
      cmd.error = "unexpected trailing " + toks[i].text;
      return cmd;
    }
    cmd.kind = (head == "save") ? CommandKind::Save : CommandKind::Load;
    return cmd;
  }
  // Assign Executor N Sequence M. Both numbers are required: an assignment without
  // a target sequence has no meaning, and guessing one would move an executor the
  // operator did not ask about.
  if (head == "assign") {
    cmd.kind = CommandKind::Assign;
    ++i;
    if (i < toks.size()) {
      const auto what = lower(toks[i].text);
      const auto fn = parse_button_function(what);
      if (fn || what == "empty") {
        cmd.assign_button_function = fn;
        cmd.assign_empty = what == "empty";
        ++i;
        if (i < toks.size() && lower(toks[i].text) == "at")
          ++i;
        // This port exposes one assignable primary key per slot, not three physical buttons.
        if (i >= toks.size() || kind_from_word(lower(toks[i].text)) != ObjectKind::Executor) {
          cmd.error = "Assign function: expected Executor N (primary key)";
          return cmd;
        }
        ++i;
        cmd.target.kind = ObjectKind::Executor;
        if (!parse_number_list(toks, i, cmd.target.ranges, cmd.error, nullptr))
          return cmd;
        if (cmd.target.ranges.empty() || i != toks.size())
          cmd.error = "Assign function: expected an executor list";
        return cmd;
      }
    }
    const ObjectKind k = (i < toks.size()) ? kind_from_word(lower(toks[i].text))
                                          : ObjectKind::None;
    if (k == ObjectKind::Timer) {
      // `Assign Timer N /param = value` (official Timer keyword help). Parameters are kept as
      // typed pairs; the console validates each one so an unknown or unmodelled parameter is
      // refused by name instead of being accepted and ignored.
      ++i;
      cmd.target.kind = ObjectKind::Timer;
      if (!parse_number_list(toks, i, cmd.target.ranges, cmd.error, nullptr))
        return cmd;
      if (cmd.target.ranges.empty()) {
        cmd.error = "Assign Timer needs a number";
        return cmd;
      }
      while (i < toks.size()) {
        std::string param = toks[i].text;
        if (param.empty() || param.front() != '/') {
          cmd.error = "Assign Timer: expected /parameter = value, got " + toks[i].text;
          return cmd;
        }
        param.erase(param.begin());
        ++i;
        // `/param=value` in one token is accepted too.
        std::string value;
        const auto eq = param.find('=');
        if (eq != std::string::npos) {
          value = param.substr(eq + 1);
          param = param.substr(0, eq);
        } else {
          if (i < toks.size() && toks[i].text == "=")
            ++i;
          if (i >= toks.size()) {
            cmd.error = "Assign Timer: /" + param + " needs a value";
            return cmd;
          }
          value = toks[i].text;
          ++i;
        }
        if (param.empty()) {
          cmd.error = "Assign Timer: empty parameter name";
          return cmd;
        }
        cmd.timer_params.emplace_back(param, value);
      }
      if (cmd.timer_params.empty()) {
        cmd.error = "Assign Timer needs at least one /parameter = value";
        return cmd;
      }
      return cmd;
    }
    if (k != ObjectKind::Executor) {
      cmd.kind = CommandKind::Incomplete;
      cmd.error = "Assign: expected Executor, e.g. Assign Executor 1 Sequence 2";
      return cmd;
    }
    ++i;
    if (!parse_number_list(toks, i, cmd.target.ranges, cmd.error, &cmd.target.preset_addresses))
      return cmd;
    if (cmd.target.ranges.empty()) {
      cmd.error = "Assign: Executor needs a number";
      return cmd;
    }
    cmd.target.kind = ObjectKind::Executor;
    if(i<toks.size() && lower(toks[i].text).starts_with("/priority")) {
      std::string param=lower(toks[i++].text),value;
      if(param.starts_with("/priority=")) value=param.substr(10);
      else if(param=="/priority") {
        if(i<toks.size()&&toks[i].text=="=")++i;
        if(i<toks.size())value=toks[i++].text;
      }
      cmd.assign_priority=parse_executor_priority(value);
      if(!cmd.assign_priority || i!=toks.size())
        cmd.error="Assign Executor: implemented priorities are LTP and High (LegacyMax compatibility)";
      return cmd;
    }
    const ObjectKind k2 = (i < toks.size()) ? kind_from_word(lower(toks[i].text))
                                            : ObjectKind::None;
    if (k2 != ObjectKind::Sequence) {
      cmd.error = "Assign: Executor must be followed by Sequence";
      return cmd;
    }
    ++i;
    if (i >= toks.size() || !toks[i].is_number || toks[i].number < 1 || toks[i].text.find('.') != std::string::npos) {
      cmd.error = "Assign: Sequence needs an exact integer number from 1";
      return cmd;
    }
    cmd.assign_sequence = static_cast<int>(toks[i].number);
    ++i;
    if (i < toks.size()) {
      cmd.error = "Assign: unexpected trailing " + toks[i].text;
      return cmd;
    }
    return cmd;
  }
  if (head == "label") {
    cmd.kind = CommandKind::Label;
    ++i;
    if (i >= toks.size()) {
      cmd.kind = CommandKind::Incomplete;
      cmd.error = "Label needs an object";
      return cmd;
    }
    const ObjectKind k = kind_from_word(lower(toks[i].text));
    if (k == ObjectKind::None) {
      cmd.error = "Label: unknown object type " + toks[i].text;
      return cmd;
    }
    cmd.target.kind = k;
    ++i;
    if (!parse_number_list(toks, i, cmd.target.ranges, cmd.error, &cmd.target.preset_addresses))
      return cmd;
    if (cmd.target.ranges.empty()) {
      cmd.error = "Label needs a number";
      return cmd;
    }
    if (i >= toks.size() || !toks[i].is_quoted) {
      cmd.error = "Label needs a quoted name";
      return cmd;
    }
    cmd.label = toks[i].text;
    return cmd;
  }
  if (head == "store" || head == "update") {
    cmd.kind = head == "store" ? CommandKind::Store : CommandKind::Update;
    const std::string verb = head == "store" ? "Store" : "Update";
    ++i;
    if (head=="update" && toks.size() > i && !toks.back().is_quoted &&
        lower(toks.back().text) == "/cueonly") {
      cmd.cue_only = true;
      toks.pop_back();
    }
    if (head=="store") {
      for (std::size_t t=i;t<toks.size();++t) {
        const auto w=lower(toks[t].text);
        if (!toks[t].is_quoted && (w=="time" || w=="fade" || w=="outfade" ||
            w=="downfade" || w=="delay" || w=="outdelay" || w=="downdelay")) {
          if (!parse_store_times(toks,t,cmd.store_timing,cmd.error)) return cmd;
          toks.resize(t); break;
        }
      }
      if (i==toks.size() || (i+1==toks.size() && kind_from_word(lower(toks[i].text))==ObjectKind::Cue)) {
        cmd.container.kind=ObjectKind::Cue;
        cmd.store_next=true;
        return cmd;
      }
    }
    if (i >= toks.size()) {
      // Hyper-literal reading of the console: Store/Update with nothing named has no destination
      // to act on yet, so the command WAITS rather than reporting an invalid command.
      cmd.kind = CommandKind::Incomplete;
      cmd.error = verb + " needs a destination, e.g. " + verb + " Cue 1";
      return cmd;
    }
    const ObjectKind k0 = kind_from_word(lower(toks[i].text));
    if (k0 == ObjectKind::None) {
      cmd.error = "Store: unknown object type " + toks[i].text;
      return cmd;
    }
    ++i;
    if (!parse_number_list(toks, i, cmd.container.ranges, cmd.error, &cmd.container.preset_addresses))
      return cmd;
    if (cmd.container.ranges.empty()) {
      cmd.error = "Store needs a number";
      return cmd;
    }
    cmd.container.kind = k0;
    if (k0!=ObjectKind::Cue && k0!=ObjectKind::Sequence &&
        (cmd.store_timing.fade || cmd.store_timing.delay || cmd.store_timing.out_fade || cmd.store_timing.out_delay)) {
      cmd.error="Store: inline cue timing requires a cue destination";
      return cmd;
    }
    // Optional `Block` may appear right after the destination number, before any
    // nested object. It is checked first because `Block` is not an object kind, and
    // the nested-object branch would reject it as one.
    if (i < toks.size() && lower(toks[i].text) == "block") {
      cmd.block = true;
      ++i;
    }
    // Optional Store method. Checked BEFORE the nested-object branch, because the nested branch
    // treats any unrecognised word as a bad object type: `Store Cue 1 Merge` was read as a nested
    // object called "Merge" and refused with "Store: unexpected Merge". The method is a suffix on
    // the destination, not an object.
    //
    // Parsed from the command line as well as from any dialog, because every dialog choice on the
    // desk is a command first: if the parser cannot say it, a button that says it is decoration.
    const auto store_method_word = [](const std::string& w) {
      return w == "overwrite" || w == "merge" || w == "remove" || w == "release" ||
             w == "statusmerge" || w == "status";
    };
    if (cmd.kind == CommandKind::Store && i < toks.size() &&
        store_method_word(lower(toks[i].text))) {
      cmd.store_method_explicit=true;
      const std::string w = lower(toks[i].text);
      if (w == "overwrite")
        cmd.store_method = Command::StoreMethod::Overwrite;
      else if (w == "merge")
        cmd.store_method = Command::StoreMethod::Merge;
      else if (w == "remove")
        cmd.store_method = Command::StoreMethod::Remove;
      else if (w == "release")
        cmd.store_method = Command::StoreMethod::Release;
      else
        cmd.store_method = Command::StoreMethod::StatusMerge;
      ++i;
      // `Status Merge` is two words on the desk.
      if (w == "status" && i < toks.size() && lower(toks[i].text) == "merge") {
        cmd.store_method = Command::StoreMethod::StatusMerge;
        ++i;
      }
    }
    // Optional nested object: `Store Sequence 1 Cue 2`.
    if (i < toks.size()) {
      const ObjectKind k1 = kind_from_word(lower(toks[i].text));
      if (k1 == ObjectKind::None) {
        cmd.error = "Store: unexpected " + toks[i].text;
        return cmd;
      }
      ++i;
      if (!parse_number_list(toks, i, cmd.target.ranges, cmd.error, &cmd.target.preset_addresses))
        return cmd;
      if (cmd.target.ranges.empty()) {
        cmd.error = "Store: nested object needs a number";
        return cmd;
      }
      cmd.target.kind = k1;
    }
    // `Block` is also accepted after a nested destination, so `Store Sequence 1 Cue 2
    // Block` works as an operator would write it.
    if (i < toks.size() && lower(toks[i].text) == "block") {
      cmd.block = true;
      ++i;
    }
    // Optional Store method, as the Choose Store Method dialog offers. Parsed from the command
    // line too, because every dialog choice on the desk is a command first: if the parser cannot
    // say it, a button that says it is decoration.
    if (cmd.kind == CommandKind::Store && i < toks.size()) {
      const std::string w = lower(toks[i].text);
      if (w == "overwrite" || w == "merge" || w == "remove" || w == "release" ||
          w == "statusmerge" || w == "status") {
        cmd.store_method_explicit=true;
        if (w == "overwrite")
          cmd.store_method = Command::StoreMethod::Overwrite;
        else if (w == "merge")
          cmd.store_method = Command::StoreMethod::Merge;
        else if (w == "remove")
          cmd.store_method = Command::StoreMethod::Remove;
        else if (w == "release")
          cmd.store_method = Command::StoreMethod::Release;
        else
          cmd.store_method = Command::StoreMethod::StatusMerge;
        ++i;
      }
    }
    if (i < toks.size()) {
      cmd.error = "Store: unexpected trailing " + toks[i].text;
      return cmd;
    }
    return cmd;
  }

  // Object selector, possibly followed by At: `Fixture 1 Thru 5 At 50`.
  const bool implicit=toks[0].is_number && !toks[0].is_quoted;
  const ObjectKind kind = implicit ? default_keyword : kind_from_word(head);
  if (kind != ObjectKind::None) {
    if (implicit && kind!=ObjectKind::Fixture && kind!=ObjectKind::Channel) {
      cmd.error="numeric selection requires Fixture or Channel as default keyword";
      return cmd;
    }
    if (!implicit) ++i;
    if (!parse_number_list(toks, i, cmd.target.ranges, cmd.error, &cmd.target.preset_addresses,
                           kind==ObjectKind::Fixture || kind==ObjectKind::Channel))
      return cmd;
    if (cmd.target.ranges.empty()) {
      // §C8: pressing `Cue`, `Fixture`, `Group`, `Sequence`, `Executor`, `Preset`, `Channel`
      // alone must NOT be an instant parser error -- the desk is waiting for the number, which
      // the operator may well supply by CLICKING a cell. This is the same rule bare Store/Copy/
      // Move/Delete already follow, and the object words were the one family still punishing it.
      //
      // Measured before this: `Cue` gave "expected an object number after Cue" as CommandKind
      // ::Invalid, so the command line reported an error for a key that had done nothing wrong.
      cmd.kind = i==toks.size() ? CommandKind::Incomplete : CommandKind::Invalid;
      cmd.error = "expected an object number after " + toks[0].text;
      return cmd;
    }
    cmd.target.kind = kind;
    if (i < toks.size()) {
      const std::string w = lower(toks[i].text);
      if (w == "at") {
        ++i;
        if (i<toks.size()&&lower(toks[i].text)=="preset"){
      ++i;cmd.kind=CommandKind::SetAt;cmd.recall_preset.kind=ObjectKind::Preset;
      if(!parse_number_list(toks,i,cmd.recall_preset.ranges,cmd.error,&cmd.recall_preset.preset_addresses))return cmd;
      if(cmd.recall_preset.ranges.size()!=1||cmd.recall_preset.ranges[0].from!=cmd.recall_preset.ranges[0].to||
         cmd.recall_preset.preset_addresses.size()!=1||cmd.recall_preset.preset_addresses[0].second<=0||i!=toks.size())
        cmd.error="At Preset: name one typed preset address, e.g. 4.1";
      return cmd;
    }
        // The attribute may come before or after the value: `At Red Full` and
        // `At 50 Red` are both things a user types. The attribute is consumed first
        // when it leads, because `Red` is not a number and parsing it as a value
        // would reject the whole command.
        if (i < toks.size() && !toks[i].is_number &&
            is_attribute_name(lower(toks[i].text))) {
          cmd.attribute = lower(toks[i].text);
          ++i;
        }
        if (!parse_at_value(toks, i, cmd.at, cmd.error))
          return cmd;
        cmd.kind = CommandKind::SetAt;
        // `At 0 Thru 100`: align values across the selection. The `Thru` form is
        // distinct from a fixture range because it follows the value, and treating it
        // as a selector would silently change what is selected.
        if (i < toks.size() && lower(toks[i].text) == "thru") {
          ++i;
          AtValue hi;
          if (!parse_at_value(toks, i, hi, cmd.error))
            return cmd;
          if (hi.mode != AtMode::Absolute) {
            cmd.error = "Align: the upper value must be a plain number";
            return cmd;
          }
          cmd.align = true;
          cmd.align_to = hi.percent;
        }
        // `At 50 Red`: the attribute trails the dimmer level.
        if (cmd.attribute.empty() && i < toks.size() && !toks[i].is_number &&
            is_attribute_name(lower(toks[i].text))) {
          cmd.attribute = lower(toks[i].text);
          ++i;
          if (i < toks.size()) {
            if (!parse_at_value(toks, i, cmd.at, cmd.error))
              return cmd;
          }
        }
        if (i < toks.size()) {
          cmd.error = "unexpected trailing " + toks[i].text;
          return cmd;
        }
        return cmd;
      }
      // `<selector> Full` / `<selector> Zero` -- the DOCUMENTED forms in the official Key Overview
      // are exactly `Fixture 1 Full` and `Fixture 5 Zero`, so the value trails the selector. Before
      // this, `Fixture 1 Full` was rejected (measured: kind=Invalid) while the bare `Full` key
      // worked, i.e. the documented example was the one form that failed.
      //
      // Parsed as the At command it means, not as a new kind: one implementation of "write 100%".
      if (w == "full" || w == "normal" || w == "zero" || w == ".." ||
          (w=="." && i+1<toks.size() && toks[i+1].text=="." && !toks[i+1].is_quoted)) {
        if ((w==".." || w==".") && kind!=ObjectKind::Fixture && kind!=ObjectKind::Channel) {
          cmd.error="Zero shortcut requires Fixture or Channel"; return cmd;
        }
        i += w=="." ? 2 : 1;
        if (i < toks.size()) {
          cmd.error = "unexpected trailing " + toks[i].text;
          return cmd;
        }
        cmd.kind = CommandKind::SetAt;
        cmd.at.mode = (w=="full" || w=="normal") ? AtMode::Full : AtMode::Zero;
        cmd.at.percent = cmd.at.mode==AtMode::Full ? 100.0 : 0.0;
        return cmd;
      }
      // `<selector> Fade 2.5` / `<selector> Delay 1` set the timing a cue stores.
      if (w == "fade" || w == "delay" || w=="outfade" || w=="outdelay") {
        ++i;
        if (i >= toks.size() || !toks[i].is_number) {
          cmd.error = toks[i - 1].text + " needs a number of seconds";
          return cmd;
        }
        const double seconds = toks[i].real;
        if (seconds < 0.0) {
          cmd.error = toks[i - 1].text + " cannot be negative";
          return cmd;
        }
        ++i;
        cmd.kind = CommandKind::Timing;
        cmd.timing_seconds = seconds;
        // Which timing was given is carried in label, so the runtime can tell
        // Fade from Delay without adding a second field.
        cmd.label = w;
        if (i < toks.size()) {
          cmd.error = "unexpected trailing " + toks[i].text;
          return cmd;
        }
        return cmd;
      }
      // `Cue 3 Trigger Time 5` sets how the cue starts. Only for a cue selector: a
      // trigger on a bare selection would be a setting with nothing to attach to.
      if (w == "trigger") {
        if (cmd.target.kind != ObjectKind::Cue) {
          cmd.error = "Trigger needs a cue, e.g. Cue 3 Trigger Time 5";
          return cmd;
        }
        ++i;
        if (i >= toks.size()) {
          cmd.error = "Trigger takes Go, Time or Follow";
          return cmd;
        }
        const std::string mode = lower(toks[i].text);
        if (mode == "go")
          cmd.trigger = CueTrigger::Go;
        else if (mode == "time")
          cmd.trigger = CueTrigger::Time;
        else if (mode == "follow")
          cmd.trigger = CueTrigger::Follow;
        else {
          cmd.error = "Trigger takes Go, Time or Follow, not " + toks[i].text;
          return cmd;
        }
        ++i;
        // Go needs no interval; Time and Follow do, and a missing one is refused
        // rather than treated as zero, because a silent zero makes a chain fire all
        // at once -- which looks like every cue being skipped.
        if (cmd.trigger != CueTrigger::Go) {
          if (i >= toks.size() || !toks[i].is_number) {
            cmd.error = "Trigger " + toks[i - 1].text + " needs seconds";
            return cmd;
          }
          if (toks[i].real < 0.0) {
            cmd.error = "Trigger time cannot be negative";
            return cmd;
          }
          cmd.trigger_time = toks[i].real;
          ++i;
        }
        if (i < toks.size()) {
          cmd.error = "unexpected trailing " + toks[i].text;
          return cmd;
        }
        cmd.kind = CommandKind::Trigger;
        cmd.set_trigger = true;
        return cmd;
      }
      cmd.error = "unexpected " + toks[i].text;
      return cmd;
    }
    cmd.kind = CommandKind::Select;
    return cmd;
  }

  cmd.error = "unknown command: " + toks[0].text;
  return cmd;
}

} // namespace gma2port
