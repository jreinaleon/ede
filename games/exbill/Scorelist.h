// SPDX-License-Identifier: GPL-2.0-or-later
// The ten best scores, stored with Fl_Preferences.

#ifndef EXBILL_SCORELIST_H
#define EXBILL_SCORELIST_H

class Scorelist {
public:
    static constexpr int kEntries = 10;
    static constexpr int kNameLength = 20;

    char name[kEntries][kNameLength + 1];
    int level[kEntries];
    int score[kEntries];

    void read();
    void write();
    void recalc(const char *str);
    void update();
};

#endif
