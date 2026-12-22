// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// mdview file.md: the preview of Writer in a window of its own.
#include "markdown.h"

#include <FL/Fl.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Help_View.H>
#include <FL/Fl_Shared_Image.H>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <dirent.h>
#include <unistd.h>

static void remove_folder(const std::string &dir) {
  if (DIR *d = opendir(dir.c_str())) {
    while (struct dirent *e = readdir(d))
      unlink((dir + "/" + e->d_name).c_str());
    closedir(d);
    rmdir(dir.c_str());
  }
}

int main(int argc, char **argv) {
  if (argc != 2) {
    std::fprintf(stderr, "usage: %s file.md\n", argv[0]);
    return 2;
  }
  std::ifstream in(argv[1], std::ios::binary);
  if (!in) {
    std::perror(argv[1]);
    return 1;
  }
  std::ostringstream text;
  text << in.rdbuf();

  std::string path = argv[1];
  size_t slash = path.rfind('/');
  ede::MarkdownOptions options;
  options.document_dir = slash == std::string::npos ? "." : path.substr(0, slash + 1);
  const char *tmp = std::getenv("XDG_RUNTIME_DIR");
  std::string pattern = std::string(tmp ? tmp : "/tmp") + "/mdview-XXXXXX";
  if (mkdtemp(&pattern[0])) options.chart_dir = pattern;
  std::string html = ede::markdown_to_html(text.str(), options);
  // images of the document are relative to its folder
  if (chdir(options.document_dir.c_str()) != 0) std::perror("chdir");

  fl_register_images();
  Fl_Double_Window window(720, 640, "mdview");
  Fl_Help_View view(0, 0, 720, 640);
  view.value(html.c_str());
  window.resizable(view);
  window.end();
  window.show();
  int result = Fl::run();
  if (!options.chart_dir.empty()) remove_folder(options.chart_dir);
  return result;
}
