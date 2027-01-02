// Added model folders (tools/model_dirs.h): a model 4 levels down is found, one at 5 is not, a models-- folder below
// keeps its usual org/repo name, an unreadable folder is skipped alone, and the entry cap stops the walk.
// No GPU needed.  .\build.ps1 tests\test_model_dirs.cpp; .\bin\test_model_dirs.exe   (test_model_dirs: ALL OK)
#include "../tools/model_dirs.h"
#include <chrono>
#include <cstdio>
#include <fstream>

namespace fs = std::filesystem;

static int fails = 0;
static void check(bool ok, const std::string& what) {
  if (!ok) {
    ++fails;
    printf("FAIL %s\n", what.c_str());
  }
}
static bool has(const std::vector<ExtraModelFile>& v, const fs::path& p, const std::string& name) {
  for (const auto& f : v)
    if (fs::equivalent(f.path, p) && f.name == name) return true;
  return false;
}
static void touch(const fs::path& p) {
  fs::create_directories(p.parent_path());
  std::ofstream(p) << "x";
}

int main() {
  const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
  const fs::path root = fs::temp_directory_path() / ("inferzero-test-model-dirs-" + std::to_string(stamp));
  const fs::path loose = root / "loose.gguf";
  const fs::path four = root / "org" / "repo" / "quant" / "four.gguf";
  const fs::path five = root / "a" / "b" / "c" / "d" / "five.gguf";
  const fs::path nested_hf = root / "hf" / "models--org--repo" / "snapshots" / "rev" / "hf.gguf";
  const fs::path top_hf = root / "models--top--repo" / "snapshots" / "rev" / "top.gguf";
  const fs::path after = root / "after" / "after.gguf";
  for (const fs::path& p : {loose, four, five, nested_hf, top_hf, after}) touch(p);
  const fs::path denied = root / "denied";
  fs::create_directories(denied);
  touch(denied / "hidden.gguf");
#ifndef _WIN32
  std::error_code pec;
  fs::permissions(denied, fs::perms::none, fs::perm_options::replace, pec);
#endif

  const auto got = extra_model_files(root);
  check(has(got, loose, "local/loose"), "4-level walk: loose root model");
  check(has(got, four, "local/org/repo/quant"), "4-level walk: model 4 levels down found");
  check(!has(got, five, "local/a/b/c/d"), "4-level walk: model 5 levels down left out");
  check(has(got, nested_hf, "org/repo"), "4-level walk: nested models-- keeps its usual name");
  check(has(got, top_hf, "top/repo"), "4-level walk: top-level models-- keeps its usual name");
  check(has(got, after, "local/after"), "4-level walk: unreadable folder skipped alone");

#ifndef _WIN32
  std::error_code rec;
  fs::permissions(denied, fs::perms::owner_all, fs::perm_options::replace, rec);
#endif
  fs::remove_all(root);

  const fs::path caproot = root.string() + "-cap";
  for (int i = 0; i < 8; ++i) touch(caproot / ("m" + std::to_string(i) + ".gguf"));
  const auto capped = extra_model_files(caproot, 3);
  check(capped.size() <= 3 && !capped.empty(), "entry cap: walk stops after max_entries");
  const auto all = extra_model_files(caproot);
  check(all.size() == 8, "entry cap: all 8 found without the cap");
  fs::remove_all(caproot);

  if (fails) {
    printf("%d failed\n", fails);
    return 1;
  }
  printf("test_model_dirs: ALL OK\n");
  return 0;
}
