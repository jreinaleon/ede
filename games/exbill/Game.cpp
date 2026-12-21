// SPDX-License-Identifier: GPL-2.0-or-later
// exBill: game state, rules of the turn and the main window (FLTK 1.4).

#include "objects.h"
#include "dialogs.h"
#include "field.h"
#include "i18n.h"
#include "Strings.h"

#include <FL/Fl.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Menu_Bar.H>
#include <FL/Fl_Shared_Image.H>
#include <FL/fl_ask.H>

#include <clocale>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <random>
#include <unistd.h>
#include "Version.h"

#ifndef EXBILL_LOCALEDIR
#define EXBILL_LOCALEDIR "/usr/local/share/locale"
#endif

Horde bill;
Network net;
Library OS;
Bucket bucket;
Spark spark;
Scorelist scores;
Game game;
Picture icon;



Fl_Double_Window *mainWnd = nullptr;
Fl_Menu_Bar *menubar = nullptr;

namespace {

std::mt19937 &generator()
{
	static std::mt19937 gen{std::random_device{}()};
	return gen;
}

} // namespace

int Game::RAND(int lb, int ub)
{
	if (ub < lb)
		return lb;
	std::uniform_int_distribution<int> pick(lb, ub);
	return pick(generator());
}


int Game::MAX(int x, int y)
{
	return (x>y ? x : y);
}


int Game::MIN(int x, int y)
{
	return (x<y ? x : y);
}


int Game::INTERSECT(int x1, int y1, int w1, int h1, int x2, int y2, int w2,
int h2)
{
	return (((x2-x1<=w1 && x2-x1>=0) || (x1-x2<=w2 && x1-x2>=0))
		&& ((y2-y1<=h1 && y2-y1>=0) || (y1-y2<=h2 && y1-y2>=0)));
}


void Game::setup_level (int lev)
{
	level = lev;
	bill.setup();
	grabbed = EMPTY;
	net.setup();
	iteration = efficiency = 0;
}


void Game::start(int lev)
{
	state = PLAYING;
	score = 0;
	setup_level(lev);
	field->restart_timer();
	update();
}


void Game::quit()
{
	scores.write();
	std::exit(0);
}


// Efficiency of the level so far: percentage of computers that are up.
void Game::update_info()
{
	if (net.units > 0)
		efficiency += ((100*net.base-10*net.win)/net.units);
}


void Game::update_score (int action)
{
	switch (action)
	{
		case ENDLEVEL: {
			const int turns = iteration > 0 ? static_cast<int>(iteration) : 1;
			const int bonus = level * efficiency / turns;
			if (bonus > 0)
				score += bonus;
			break;
		}
		default: score += action*action*BILLPOINTS;
	}
}


void Game::warp_to_level (int lev)
{
	if (state==PLAYING)
	{
		if (lev <= level) return;
		setup_level(lev);
	}
	else
	{
		if (lev<=0) return;
		start(lev);
	}
}


void Game::button_press(int x, int y)
{
	int counter=0;
	bool flag=false;
	if (state != PLAYING) return;
	mainWnd->cursor(FL_CURSOR_HAND);
	if (bucket.clicked(x, y))
	{
		mainWnd->cursor(FL_CURSOR_NONE);
		grabbed = BUCKET;
	}
	for (int i=0; i < bill.MAX_BILLS && !flag; i++)
	{
		Monster &m = bill.list[i];
		if (m.state == Monster::OFF || m.state == Monster::DYING)
			continue;
		if (m.state == Monster::STRAY && m.clickedstray(x, y))
		{
			mainWnd->cursor(FL_CURSOR_NONE);
			grabbed = i;
			flag = true;
		}
		else if (m.state != Monster::STRAY && m.clicked(x, y))
		{
			if (m.state == Monster::AT && m.target_c >= 0 && m.target_c < net.units)
				net.computers[m.target_c].busy=0;
			m.index = -1;
			m.cels = bill.dcels;
			m.x_offset = -2;
			m.y_offset = -15;
			m.state = Monster::DYING;
			counter++;
		}
	}
	if (counter) update_score(counter);
}


int Game::button_release(int x, int y)
{
	mainWnd->cursor(FL_CURSOR_DEFAULT);
	if (state != PLAYING || grabbed == EMPTY)
		return 0;
	if (grabbed == BUCKET)
	{
		grabbed = EMPTY;
		for (int i=0; i<net.ncables; i++)
			if (net.cables[i].onspark(x, y))
		{
			net.cables[i].active=0;
			net.cables[i].delay = spark.delay(level);
		}
		return 1;
	}
	const Monster &dropped = bill.list[grabbed];
	for (int i=0; i<net.units; i++)
		if (net.computers[i].oncomputer(x, y)
		&&
		net.computers[i].compatible (dropped.cargo)
		&&
		(net.computers[i].os == OS.WINGDOWS ||
		net.computers[i].os == OS.OFF))
	{
		net.base++;
		if (net.computers[i].os == OS.WINGDOWS)
			net.win--;
		else
			net.off--;
		net.computers[i].os = dropped.cargo;
		bill.list[grabbed].state = Monster::OFF;
		grabbed = EMPTY;
		return 1;
	}
	grabbed = EMPTY;
	return 0;
}


void Game::update()
{
	switch (state)
	{
		case PLAYING:
			net.update();
			bill.update();
			update_info();
			if (!(bill.on_screen+bill.off_screen))
			{
				update_score(ENDLEVEL);
				state = BETWEEN;
			}
			if ((net.base+net.off)<=1) state = END;
			field->redraw();
			break;
		case END:
			net.toasters();
			field->redraw();
			message_text(endgamestr);
			if (score > scores.score[Scorelist::kEntries - 1])
			{
				const char *name = fl_input("%s", _("Anonymous"),
					_("You earned a high score.\nEnter your name:"));
				scores.recalc(name);
			}
			scores.update();
			message_text(field->hscore.c_str());
			state = WAITING;
			field->timer=0;
			field->redraw();
			break;
		case BETWEEN:
			field->timer=0;
			field->update_scorebox(level, score);
			state = PLAYING;
			field->redraw();
			setup_level(++level);
			field->timer=1;
			update();
			break;
		default:
			break;
	}
	iteration++;
}


void Game::main(int argc, char **argv)
{
	int c;

	setlocale(LC_ALL, "");
	bindtextdomain("exbill", EXBILL_LOCALEDIR);
	bind_textdomain_codeset("exbill", "UTF-8");
	textdomain("exbill");
	fl_register_images();

	level = 0;
	while ((c = getopt(argc, argv, "l:L:")) != -1)
		switch(c)
		{
			case 'l':
			case 'L': level = MAX (1, std::atoi(optarg)); break;
			default: break;
		}
	logo.load("logo");

	bill.load_pix();
	OS.load_pix();
	net.load_pix();
	bucket.load_pix();
	spark.load_pix();
	icon.load("icon");

	mainWnd = new Fl_Double_Window(game.scrwidth+4,game.scrheight+27,"eX bill");
	menubar= new Fl_Menu_Bar(0,0,mainWnd->w(),25);
	menubar->box(FL_FLAT_BOX);
	menubar->add(_("Game/New game"), FL_ALT + 'n', cb_newgame, nullptr, FL_MENU_DIVIDER);
	menubar->add(_("Game/Pause game"), FL_ALT + 'p', cb_pause);
	menubar->add(_("Game/Warp to level..."), 0, cb_level, nullptr, FL_MENU_DIVIDER);
	menubar->add(_("Game/View high scores"), 0, cb_highscore, nullptr, FL_MENU_DIVIDER);
	menubar->add(_("Game/Quit game"), 0, cb_quit);
	menubar->add(_("Info/Story of exBill"), 0, cb_story);
	menubar->add(_("Info/Rules"), 0, cb_rules, nullptr, FL_MENU_DIVIDER);
	menubar->add(_("Info/About exBill"), 0, cb_about);

	field = new BillDrawing(2,25,mainWnd->w()-4,mainWnd->h()-27);
	mainWnd->callback(cb_quit);
	mainWnd->end();
	mainWnd->show(argc,argv);
	scores.read();
	scores.update();

	state = WAITING;
	if (level) start(level);
}


int main(int argc, char **argv)
{
	if (ede_games_version(argc, argv, "exbill"))
		return 0;
	if (argc>1 && !std::strcmp(argv[1], "-v"))
	{
		std::printf("exbill %s\n", EDE_PROGRAM_VERSION);
		return 0;
	}
	if (argc>1 && !std::strcmp(argv[1], "-h"))
	{
		std::printf("exbill %s\n", EDE_PROGRAM_VERSION);
		std::fputs(_("Options:\n"), stdout);
		std::fputs(_("-l n, -L n\tStart at level n.\n"), stdout);
		std::fputs(_("-v\t\tPrint version number and exit.\n"), stdout);
		std::fputs(_("-h\t\tPrint help and exit.\n"), stdout);
		std::fputs(_("leaves the window.\n"), stdout);
		return 0;
	}
	game.main(argc, argv);
	return Fl::run();
}
