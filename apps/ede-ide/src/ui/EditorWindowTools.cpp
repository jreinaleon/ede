// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// EditorWindow: Insert, Build and Scripts menus, external commands.

#include "Tr.h"
#include "ede-ide-config.h"
#include "App.h"
#include "Ask.h"
#include "InsertText.h"
#include "BuildCommand.h"
#include "Dialogs.h"
#include "EditorWindow.h"
#include "OutputPanel.h"
#include "Paths.h"
#include "Process.h"
#include "Scripts.h"
#include "WindowPage.h"

#include <FL/Fl.H>
#include <FL/Fl_Color_Chooser.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_Text_Buffer.H>
#include <FL/fl_ask.H>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <unistd.h>

namespace fs = std::filesystem;

namespace glimmer {

namespace {

// Temporary file holding text for a command's standard input.
std::string write_temp(const std::string &text) {
    char name[] = "/tmp/ede-ide-XXXXXX";
    int fd = ::mkstemp(name);
    if (fd < 0)
        return {};
    size_t done = 0;
    while (done < text.size()) {
        ssize_t n = ::write(fd, text.data() + done, text.size() - done);
        if (n <= 0)
            break;
        done += size_t(n);
    }
    ::close(fd);
    return name;
}

// True if the first word of command is a program that can be run.
bool program_exists(const std::string &command) {
    std::string prog = command.substr(0, command.find_first_of(" \t"));
    if (prog.empty())
        return false;
    if (prog.find('/') != std::string::npos)
        return ::access(prog.c_str(), X_OK) == 0;
    const char *path = std::getenv("PATH");
    std::string p = path ? path : "/usr/bin:/bin";
    size_t a = 0;
    while (a <= p.size()) {
        size_t e = p.find(':', a);
        std::string dir = p.substr(a, e == std::string::npos ? std::string::npos : e - a);
        if (!dir.empty() && ::access((dir + "/" + prog).c_str(), X_OK) == 0)
            return true;
        if (e == std::string::npos)
            break;
        a = e + 1;
    }
    return false;
}

bool parse_hex_color(const std::string &s, uchar &r, uchar &g, uchar &b) {
    std::string t = s;
    if (!t.empty() && t[0] == '#')
        t.erase(0, 1);
    if (t.size() != 6 && t.size() != 3)
        return false;
    for (char c : t)
        if (!std::isxdigit((unsigned char)c))
            return false;
    if (t.size() == 3)
        t = {t[0], t[0], t[1], t[1], t[2], t[2]};
    unsigned v = unsigned(std::stoul(t, nullptr, 16));
    r = uchar(v >> 16);
    g = uchar(v >> 8);
    b = uchar(v);
    return true;
}

}  // namespace

void EditorWindow::insert_text(const std::string &text) {
    EditorWidget *e = current_editor();
    if (!e)
        return;
    Fl_Text_Buffer *b = e->buffer();
    if (b->selected())
        b->remove_selection();
    int pos = e->insert_position();
    b->insert(pos, text.c_str());
    e->insert_position(pos + int(text.size()));
    e->show_insert_position();
    e->update_cursor_state(true);
    e->take_focus();
}

void EditorWindow::cmd_insert_file() {
    if (!current_editor())
        return;
    Fl_Native_File_Chooser fc;
    fc.title(_("Insert File"));
    fc.type(Fl_Native_File_Chooser::BROWSE_FILE);
    std::string dir = document_dir(current_document());
    fc.directory(dir.c_str());
    if (fc.show() != 0)
        return;
    std::string bytes, err;
    if (!read_file(fc.filename(), bytes, err)) {
        ask_alert(_("Could not read \"%s\":\n%s"), fc.filename(), err.c_str());
        return;
    }
    FileText ft = decode_file(bytes);
    insert_text(ft.text);
}

void EditorWindow::cmd_insert_color() {
    EditorWidget *e = current_editor();
    if (!e)
        return;
    // Start from the selected color, if any ("#rrggbb" or "#rgb").
    uchar r = 255, g = 255, b = 255;
    int s, en;
    bool replace = false;
    if (e->buffer()->selection_position(&s, &en) && en - s <= 7) {
        replace = parse_hex_color(buffer_text(e->buffer(), s, en), r, g, b);
    }
    if (!fl_color_chooser(_("Insert Color"), r, g, b, 2))
        return;
    std::string text = text_color(r, g, b);
    if (!replace)
        e->buffer()->unselect();
    insert_text(text);
}

void EditorWindow::run_tool(const std::string &command, const std::string &stdin_text,
                            std::function<void(int, const std::string &, const std::string &)> done,
                            const std::string &label) {
    if (tool_process_ && tool_process_->running()) {
        flash(_("Another command is still running"), true);
        return;
    }
    std::string input_file;
    if (!stdin_text.empty()) {
        input_file = write_temp(stdin_text);
        if (input_file.empty()) {
            ask_alert(_("Could not create a temporary file."));
            return;
        }
    }
    tool_process_ = std::make_unique<Process>();
    tool_output_.clear();
    tool_errors_.clear();
    tool_process_->on_stdout = [this](const std::string &s) { tool_output_ += s; };
    tool_process_->on_stderr = [this](const std::string &s) { tool_errors_ += s; };
    tool_process_->on_exit = [this, input_file, done](int status) {
        if (!input_file.empty())
            std::remove(input_file.c_str());
        std::string out = std::move(tool_output_), err = std::move(tool_errors_);
        // Free the process later: we are inside its callback.
        Fl::add_timeout(0.0, [](void *d) {
            auto *w = static_cast<EditorWindow *>(d);
            if (w->tool_process_ && !w->tool_process_->running())
                w->tool_process_.reset();
        }, this);
        done(status, out, err);
    };
    std::string dir = document_dir(current_document());
    if (!tool_process_->start(command, dir, input_file, false)) {
        if (!input_file.empty())
            std::remove(input_file.c_str());
        tool_process_.reset();
        ask_alert(_("Could not run the command."));
        return;
    }
    flash(_("Running: ") + (label.empty() ? command : label));
}

void EditorWindow::cmd_filter(bool shell_output) {
    Page *p = current_page();
    if (!p)
        return;
    static std::string last_filter = "sort", last_shell = "date";
    std::string &last = shell_output ? last_shell : last_filter;
    const char *title = shell_output ? _("Insert the output of this command:")
                                     : _("Filter the selection (or the whole document)\n"
                                       "through this command, e.g. \"indent -kr\" or \"sort\":");
    const char *r = ask_input("%s", last.c_str(), title);
    if (!r || !*r)
        return;
    last = r;
    Fl_Text_Buffer *b = p->doc->buffer();
    Document *doc = p->doc.get();
    int s = 0, en = 0;
    std::string input;
    if (!shell_output) {
        if (!b->selection_position(&s, &en) || en <= s) {
            s = 0;
            en = b->length();
        }
        input = buffer_text(b, s, en);
        if (input.empty())
            input = "\n";  // still give the command something to read
    }
    std::string before = buffer_text(b, 0, b->length());
    int cursor = p->editor->insert_position();
    run_tool(last, input, [this, doc, s, en, before, cursor, shell_output](
                              int status, const std::string &out, const std::string &err) {
        Page *pg = page_for(doc);
        if (!pg) {
            return;
        }
        if (status != 0) {
            std::string msg = _("The command failed (exit status ") + std::to_string(status) + ")";
            if (!err.empty())
                msg += ":\n\n" + err.substr(0, 2000);
            ask_alert("%s", msg.c_str());
            return;
        }
        if (!err.empty())
            flash(err.substr(0, err.find('\n')), true);
        Fl_Text_Buffer *b = doc->buffer();
        // The text must still be the one the command was given.
        if (buffer_text(b, 0, b->length()) != before) {
            ask_alert(_("The document changed while the command was running;\n"
                     "its output was not inserted."));
            return;
        }
        FileText ft = decode_file(out);
        if (shell_output) {
            b->insert(cursor, ft.text.c_str());
            pg->editor->insert_position(cursor + int(ft.text.size()));
        } else {
            b->replace(s, en, ft.text.c_str());
            b->select(s, s + int(ft.text.size()));
            pg->editor->insert_position(s + int(ft.text.size()));
        }
        pg->editor->show_insert_position();
        pg->editor->update_cursor_state(true);
        flash(_("Done"));
    });
}

void EditorWindow::cmd_man_page() {
    static std::string last;
    EditorWidget *e = current_editor();
    std::string initial = last;
    if (e) {
        int a, b;
        word_at(e->buffer(), e->insert_position(), a, b);
        if (b > a)
            initial = buffer_text(e->buffer(), a, b);
    }
    const char *r = ask_input(_("Show the manual page of (e.g. \"printf\" or \"3 printf\"):"),
                             initial.c_str());
    if (!r || !*r)
        return;
    last = r;
    std::string topic = r;
    std::string cmd = "MANWIDTH=80 MAN_KEEP_FORMATTING=0 man " + topic + " | col -bx";
    run_tool(cmd, {}, [this, topic](int status, const std::string &out, const std::string &err) {
        if (out.empty()) {
            ask_alert(_("No manual entry for \"%s\".%s%s"), topic.c_str(), err.empty() ? "" : "\n\n",
                     err.c_str());
            return;
        }
        (void)status;
        Document *d = new_document();
        Page *p = page_for(d);
        d->buffer()->text(decode_file(out).text.c_str());
        d->set_modified(false);
        d->set_untitled_number(0);
        d->set_title("man " + topic);
        update_tab_label(p);
        update_title();
        p->editor->go_to(0);
    }, "man " + topic);
}

// ---------------------------------------------------------------------
// Build

void EditorWindow::cmd_build(const std::string &which) {
    Page *p = current_page();
    if (!p) {
        flash(_("Open a file first"), true);
        return;
    }
    if ((build_process_ && build_process_->running()) || output_->terminal_running()) {
        flash(_("A command is already running; stop it first"), true);
        return;
    }
    // The command works on the file on disk: save it first.
    if (p->doc->modified() || p->doc->path().empty()) {
        if (!cmd_save(p))
            return;
    }
    Document *d = p->doc.get();
    App &app = App::instance();
    std::string tmpl = app.build_command(d->language(), which);
    if (tmpl.empty()) {
        int r = ask_choice(_("There is no %s command for %s.\nSet one now?"), _("Cancel"), _("Set Command"),
                          nullptr, which.c_str(), d->language() ? d->language()->name.c_str()
                                                                : _("plain text"));
        if (r == 1)
            cmd_build_settings();
        return;
    }
    bool in_terminal = false;
    std::string cmd = expand_command(tmpl, d->path(), in_terminal);
    std::string dir = fs::path(d->path()).parent_path().string();
#if HAVE_EDETERM
    // In the bottom panel, unless a terminal of its own was asked for in Preferences.
    if (in_terminal && app.settings().terminal.empty()) {
        show_output(true);
        if (output_->run_in_terminal(cmd, dir))
            flash(_("Running: ") + cmd);
        return;
    }
#endif
    if (in_terminal) {
        std::string targs;
        std::string term = app.terminal_command(targs);
        if (term.empty()) {
            ask_alert(_("No terminal was found.\nInstall foot (or set a terminal in "
                      "Settings > Preferences)."));
            return;
        }
        std::string prog = term.substr(0, term.find_first_of(" \t"));
        if (App::on_wayland() && (prog == "xterm" || prog.ends_with("/xterm")))
            flash(_("xterm needs XWayland; set a Wayland terminal such as foot"), true);
        std::string full = wrap_in_terminal(term, targs, cmd);
        if (!program_exists(term) || !Process::spawn_detached(full, dir))
            ask_alert(_("Could not start the terminal \"%s\".\n"
                      "Set the terminal in Settings > Preferences."),
                      term.c_str());
        else
            flash(_("Started in ") + prog + ": " + cmd);
        return;
    }
    show_output(true);
    output_->begin_run(cmd, dir);
    build_process_ = std::make_unique<Process>();
    build_process_->on_stdout = [this](const std::string &s) { output_->append(s); };
    build_process_->on_exit = [this](int status) {
        output_->end_run(status);
        flash(status == 0 ? _("Finished") : _("Finished with errors"), status != 0);
    };
    if (!build_process_->start(cmd, dir, {}, true)) {
        output_->end_run(127);
        build_process_.reset();
    }
}

void EditorWindow::cmd_stop() {
    if (output_->terminal_running()) {
        output_->stop_terminal();
        flash(_("Stopped"));
    } else if (build_process_ && build_process_->running()) {
        build_process_->stop();
        flash(_("Stopping..."));
    } else if (tool_process_ && tool_process_->running()) {
        tool_process_->stop();
        flash(_("Stopping..."));
    } else {
        flash(_("Nothing is running"));
    }
}

void EditorWindow::cmd_build_settings() {
    Document *d = current_document();
    show_build_commands_dialog(d ? d->language() : nullptr);
}

void EditorWindow::goto_output_location(const std::string &file, int line, int column,
                                        const std::string &dir) {
    fs::path p(file);
    if (p.is_relative())
        p = fs::path(dir) / p;
    std::error_code ec;
    if (!fs::exists(p, ec)) {
        flash(_("File not found: ") + p.string(), true);
        return;
    }
    open_file(p.lexically_normal().string(), line, column);
    if (EditorWidget *e = current_editor()) {
        Fl_Text_Buffer *b = e->buffer();
        int pos = e->insert_position();
        // Select the line so it stands out.
        b->select(b->line_start(pos), b->line_end(pos));
        e->take_focus();
    }
}

// ---------------------------------------------------------------------
// Scripts

void EditorWindow::cmd_run_script(const std::string &path) {
    Page *p = current_page();
    if (!p)
        return;
    ScriptInfo info = script_info(path);
    Fl_Text_Buffer *b = p->doc->buffer();
    int s = 0, en = 0;
    bool sel = b->selection_position(&s, &en) && en > s;
    if (!sel) {
        s = 0;
        en = b->length();
    }
    std::string input = buffer_text(b, s, en);
    std::string env = script_environment(*p->doc, p->editor->cursor_line(),
                                         p->editor->cursor_column(), sel);
    std::string cmd = env + " " + shell_quote(path);
    if (::access(path.c_str(), X_OK) != 0)
        cmd = env + " sh " + shell_quote(path);
    Document *doc = p->doc.get();
    std::string before = buffer_text(b, 0, b->length());
    int cursor = p->editor->insert_position();
    run_tool(cmd, input.empty() ? "\n" : input,
             [this, doc, info, s, en, before, cursor, sel](int status, const std::string &out,
                                                          const std::string &err) {
        Page *pg = page_for(doc);
        if (!pg)
            return;
        if (status != 0) {
            ask_alert(_("The script \"%s\" failed (exit status %d).%s%s"), info.title.c_str(), status,
                     err.empty() ? "" : "\n\n", err.substr(0, 2000).c_str());
            return;
        }
        std::string text = decode_file(out).text;
        Fl_Text_Buffer *b = doc->buffer();
        if (info.output != ScriptOutput::Message && info.output != ScriptOutput::NewDocument &&
            info.output != ScriptOutput::None && buffer_text(b, 0, b->length()) != before) {
            ask_alert(_("The document changed while the script was running;\n"
                     "its output was not used."));
            return;
        }
        switch (info.output) {
        case ScriptOutput::Replace:
            b->replace(s, en, text.c_str());
            if (sel)
                b->select(s, s + int(text.size()));
            pg->editor->insert_position(std::min(cursor, b->length()));
            break;
        case ScriptOutput::Insert:
            b->insert(cursor, text.c_str());
            pg->editor->insert_position(cursor + int(text.size()));
            break;
        case ScriptOutput::NewDocument: {
            Document *nd = new_document();
            nd->buffer()->text(text.c_str());
            break;
        }
        case ScriptOutput::Message:
            fl_message_title(info.title.c_str());
            ask_message("%s", text.c_str());
            break;
        case ScriptOutput::None:
            break;
        }
        if (Page *cur = current_page()) {
            cur->editor->show_insert_position();
            cur->editor->update_cursor_state(true);
        }
        flash(_("Done: ") + info.title);
    }, "script " + info.title);
}

void EditorWindow::cmd_open_scripts_folder() {
    std::string dir = user_scripts_dir();
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (!Process::spawn_detached("xdg-open " + shell_quote(dir), dir))
        ask_alert(_("Your scripts folder is:\n%s"), dir.c_str());
    flash(_("Scripts folder: ") + tilde_path(dir));
}

void EditorWindow::cmd_preferences() {
    if (show_preferences_dialog())
        App::instance().settings_changed();
}

}  // namespace glimmer
