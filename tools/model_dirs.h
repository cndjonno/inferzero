// The .gguf files an added model folder holds, for the catalog and its fingerprint (tools/server_catalog.h).
// One walk for both, so the files they see cannot differ.
#pragma once
#include <filesystem>
#include <string>
#include <utility>
#include <vector>
#include "../src/log.h"

struct ExtraModelFile {
  std::filesystem::path path;
  std::string name;  // the catalog's name prefix: "local/..." or, under a models-- folder, "org/repo"
};

// An added folder is searched up to 4 levels below it: a file at <added>/<org>/<repo>/<quant>/file.gguf is found,
// one at a 5th level is not. A Hugging Face repository folder (models--org--repo) seen on the way keeps its usual
// org/repo name, and its snapshots tree is walked all the way as in the Hugging Face cache. An unreadable folder is
// skipped by itself. After max_entries visited entries the walk stops with one log line.
static std::vector<ExtraModelFile> extra_model_files(const std::filesystem::path& root,
                                                     std::size_t max_entries = 20000) {
  namespace fs = std::filesystem;
  constexpr int kMaxFileLevel = 4;  // (a file's path parts below the added folder)
  struct Work {
    fs::path dir;
    int depth = 0;        // (folder levels below root; root itself is 0)
    std::string hf_name;  // (non-empty: a Hugging Face snapshots tree, with its usual name)
  };
  std::vector<ExtraModelFile> out;
  std::vector<Work> stack{{root, 0, ""}};
  std::size_t seen = 0;
  bool capped = false;
  auto add = [&](const fs::path& p, const std::string& name) {
    if (p.extension() != ".gguf") return;
    out.push_back({p, name});
  };
  while (!stack.empty() && !capped) {
    Work w = std::move(stack.back());
    stack.pop_back();
    std::error_code ec;
    fs::directory_iterator it(w.dir, fs::directory_options::skip_permission_denied, ec), end;
    if (ec) continue;  // (this folder unreadable: skip it only, the others are still walked)
    for (; !ec && it != end; it.increment(ec)) {
      if (++seen > max_entries) { capped = true; break; }
      const fs::directory_entry& de = *it;
      const fs::path p = de.path();
      std::string fn;
      try {
        (void)p.string();
        fn = p.filename().string();
      } catch (const std::exception&) {
        continue;  // (a name the ANSI code page cannot spell, as in dir_list)
      }
      std::error_code e;
      const bool is_dir = de.is_directory(e);
      const bool is_link = de.is_symlink(e);
      if (!e && is_dir && !is_link) {
        const int child_depth = w.depth + 1;
        if (!w.hf_name.empty()) {
          stack.push_back({p, 0, w.hf_name});
        } else if (fn.rfind("models--", 0) == 0 && child_depth < kMaxFileLevel) {
          // (models--org--repo keeps the usual org/repo name, not local/...; one below the 4-level limit is left out)
          std::string hf = fn.substr(8);
          const std::size_t sep = hf.find("--");
          if (sep != std::string::npos) hf.replace(sep, 2, "/");
          stack.push_back({p / "snapshots", 0, std::move(hf)});
        } else if (child_depth < kMaxFileLevel) {
          stack.push_back({p, child_depth, ""});
        }
        continue;
      }
      const bool is_file = de.is_regular_file(e);
      if (e || !is_file) continue;
      if (!w.hf_name.empty()) {
        add(p, w.hf_name);
      } else {
        const std::string rel = p.parent_path().lexically_relative(root).generic_string();
        add(p, "local/" + (rel.empty() || rel == "." ? p.stem().string() : rel));
      }
    }
  }
  if (capped) {
    zlog::eprintf("model folder %s: stopped after %zu entries\n", root.string().c_str(), max_entries);
  }
  return out;
}
