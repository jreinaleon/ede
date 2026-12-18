// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/* Client side of tests/run.sh: list, active workspace and activate through WaylandWorkspaces.cpp */
#include <FL/Fl.H>
#include <stdio.h>
#include "WaylandWorkspaces.h"
static int changes = 0;
static void print(void) { for(auto &w : wl_workspaces_list()) printf("%s%s ", w.name.c_str(), w.active ? "*" : ""); printf("\n"); fflush(stdout); }
static void changed(void*) { changes++; printf("changed: "); print(); }
int main() {
  if(!wl_workspaces_start(changed, NULL)) { puts("no ext-workspace"); return 1; }
  printf("start: "); print();
  wl_workspaces_activate(2);
  for(int i = 0; i < 20 && changes < 2; i++) Fl::wait(0.1);
  wl_workspaces_stop();
  return changes >= 2 ? 0 : 2;
}
