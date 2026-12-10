#include "gma2/show_file.hpp"
#include "gma2/tree.hpp"
#include "gma2/cue.hpp"
#include "gma2/class_catalog.hpp"
#include <exception>
#include <functional>
#include <iostream>
#include <string>
#include <string_view>

namespace {

void print_usage() {
  std::cout <<
      "gma2-show — read a grandMA2 show file on Linux (read-only)\n"
      "\n"
      "Usage:\n"
      "  gma2-show <show file>                 summary of the show\n"
      "  gma2-show --objects <show file>       list top-level objects\n"
      "  gma2-show --strings <show file>       list text found in objects\n"
      "  gma2-show --class <id> <show file>    only objects of one class\n"
      "\n"
      "This is a show-file reader. It does not run the console, render the UI,\n"
      "or write show files.\n";
}

bool repack(const std::filesystem::path& in, const std::filesystem::path& out) {
  // Reads a show container and writes it back. There is no other transformation: the point
  // is to prove the envelope is lossless on a real file, and a repack that also changed
  // records would not prove that.
  const auto container = gma2::read_container(in);
  gma2::write_container(out, container);
  const auto back = gma2::read_container(out);
  if (back.bytes != container.bytes) {
    std::cerr << "repack: body changed, refusing to report success\n";
    return false;
  }
  // Left in place on purpose when it fails: the caller needs the bytes to compare.
  std::cout << "repack: ok  version=" << back.version.text()
            << "  gzip=" << (back.gzip ? 1 : 0) << "  bytes=" << back.bytes.size()
            << "\n";
  return true;
}

std::string class_name(std::uint32_t id) {
  const auto* c = gma2::lookup_class(id);
  return c ? std::string(c->name) : std::string("<unknown>");
}

} // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    print_usage();
    return 2;
  }

  enum class Mode { Summary, Objects, Strings, Tree, Cues } mode = Mode::Summary;
  std::uint32_t only_class = 0;
  bool filter_class = false;
  std::string path;

  for (int i = 1; i < argc; ++i) {
    const std::string_view arg = argv[i];
    if (arg == "--help" || arg == "-h") {
      print_usage();
      return 0;
    } else if (arg == "--objects") {
      mode = Mode::Objects;
    } else if (arg == "--strings") {
      mode = Mode::Strings;
    } else if (arg == "--tree") {
      mode = Mode::Tree;
    } else if (arg == "--cues") {
      mode = Mode::Cues;
    } else if (arg == "--repack") {
      if (i + 2 >= argc) {
        std::cerr << "--repack needs an input and an output file\n";
        return 2;
      }
      // Only ever writes to the path the user names, and only after checking the body came
      // back identical. A writer that reported success on a changed body would be worse
      // than no writer at all.
      //
      // The paths are taken into locals first: argv[++i] twice in one expression increments
      // i twice with no sequencing between the two, which is undefined behaviour.
      const std::filesystem::path in = argv[++i];
      const std::filesystem::path out = argv[++i];
      return repack(in, out) ? 0 : 1;
    } else if (arg == "--class") {
      if (i + 1 >= argc) {
        std::cerr << "--class needs a numeric class id\n";
        return 2;
      }
      only_class = static_cast<std::uint32_t>(std::stoul(argv[++i]));
      filter_class = true;
    } else if (!arg.empty() && arg.front() == '-') {
      std::cerr << "Unknown option: " << arg << "\n";
      return 2;
    } else {
      path = arg;
    }
  }

  if (path.empty()) {
    print_usage();
    return 2;
  }

  try {
    if (mode == Mode::Cues) {
      const auto container = gma2::read_container(path);
      const auto sequences = gma2::collect_named(container, 93); // DB_SEQUENCE
      const auto cues = gma2::collect_named(container, 95);      // DB_CUE
      std::cout << "sequences: " << sequences.size() << "\n";
      for (const auto& seq : sequences)
        std::cout << "  @" << seq.header_offset << "  "
                  << (seq.name ? *seq.name : std::string("<no name>")) << "\n";
      std::cout << "cues: " << cues.size() << "\n";
      for (const auto& c : cues)
        std::cout << "  @" << c.header_offset << "  "
                  << (c.name ? *c.name : std::string("<no name>")) << "\n";
      return 0;
    }

    if (mode == Mode::Tree) {
      const auto container = gma2::read_container(path);
      const auto roots = gma2::build_tree(container);
      const auto st = gma2::stats_of(roots);
      const auto* ver = &container.version;

      std::function<void(const gma2::TreeNode&, int)> dump =
          [&](const gma2::TreeNode& n, int depth) {
            std::cout << std::string(static_cast<std::size_t>(depth) * 2, ' ')
                      << n.record.class_id << ' ' << class_name(n.record.class_id)
                      << "  @" << n.record.header_offset << " ("
                      << (n.record.end_offset - n.record.payload_offset) << " B)";
            if (n.children_decoded)
              std::cout << "  children=" << n.children.size();
            std::cout << '\n';
            for (const auto& c : n.children)
              dump(c, depth + 1);
          };
      std::cout << "format: " << ver->text() << "\n";
      for (const auto& r : roots)
        dump(r, 0);
      std::cerr << "roots=" << st.roots << " nodes=" << st.nodes
                << " decoded=" << st.decoded_children << " max_depth=" << st.max_depth
                << '\n';
      return 0;
    }

    const auto show = gma2::open_show(path);

    std::size_t string_count = 0;
    for (const auto& o : show.objects)
      string_count += o.strings.size();

    if (mode == Mode::Summary) {
      std::cout << "file:        " << path << "\n"
                << "version:     " << show.version.text() << "\n"
                << "gzip:        " << (show.gzip ? "yes" : "no") << "\n"
                << "uncompressed:" << ' ' << show.uncompressed_bytes << " bytes\n"
                << "objects:     " << show.objects.size() << "\n"
                << "text runs:   " << string_count << "\n";
      return 0;
    }

    if (mode == Mode::Objects) {
      for (const auto& o : show.objects) {
        if (filter_class && o.class_id != only_class)
          continue;
        std::cout << o.header_offset << '\t' << o.class_id << '\t' << class_name(o.class_id)
                  << '\t' << (o.end_offset - o.payload_offset) << " bytes\t"
                  << o.strings.size() << " text\n";
      }
      return 0;
    }

    for (const auto& o : show.objects) {
      if (filter_class && o.class_id != only_class)
        continue;
      for (const auto& s : o.strings) {
        std::cout << o.class_id << '\t' << class_name(o.class_id) << '\t' << s.offset << '\t'
                  << (s.utf16le ? "utf16" : "ascii") << '\t' << s.text << '\n';
      }
    }
    return 0;
  } catch (const std::exception& e) {
    std::cerr << "error: " << e.what() << '\n';
    return 1;
  }
}
