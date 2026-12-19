// SPDX-License-Identifier: GPL-2.0-or-later

#include "Scorelist.h"
#include "field.h"
#include "i18n.h"
#include "objects.h"

#include <FL/Fl_Preferences.H>

#include <cstdio>
#include <cstring>
#include <string>

namespace {

Fl_Preferences app_prefs()
{
    return Fl_Preferences(Fl_Preferences::USER, "EDE Team", "exbill");
}

} // namespace

void Scorelist::read()
{
    Fl_Preferences prefs = app_prefs();
    for (int i = 0; i < kEntries; ++i) {
        Fl_Preferences entry(prefs, std::to_string(i).c_str());
        entry.get("Name", name[i], "me", kNameLength + 1);
        entry.get("Level", level[i], 0);
        entry.get("Score", score[i], 0);
    }
}

void Scorelist::write()
{
    Fl_Preferences prefs = app_prefs();
    for (int i = 0; i < kEntries; ++i) {
        Fl_Preferences entry(prefs, std::to_string(i).c_str());
        entry.set("Name", name[i]);
        entry.set("Level", level[i]);
        entry.set("Score", score[i]);
    }
    prefs.flush();
}

// Adds the finished game to the list when it makes the top ten.
void Scorelist::recalc(const char *str)
{
    if (score[kEntries - 1] >= static_cast<int>(game.score))
        return;
    int i = kEntries - 1;
    for (; i > 0; --i) {
        if (score[i - 1] < static_cast<int>(game.score)) {
            std::memcpy(name[i], name[i - 1], sizeof name[i]);
            level[i] = level[i - 1];
            score[i] = score[i - 1];
        } else {
            break;
        }
    }
    if (str != nullptr)
        std::snprintf(name[i], sizeof name[i], "%s", str);
    else
        std::snprintf(name[i], sizeof name[i], "%s", _("Anonymous"));
    level[i] = static_cast<int>(game.level);
    score[i] = static_cast<int>(game.score);
}

void Scorelist::update()
{
    std::string text = _("High Scores:\n\n");
    text += _("Name                 Level    Score\n");
    for (int i = 0; i < kEntries; ++i) {
        std::string nm = name[i];
        nm.resize(21, ' ');
        char row[32];
        std::snprintf(row, sizeof row, "%5d  %7d\n", level[i], score[i]);
        text += nm;
        text += row;
    }
    field->update_hsbox(text.c_str());
}
