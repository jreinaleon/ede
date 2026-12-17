#include "objects.h"
#include "x11.h"
#include "Strings.h"

Horde bill;
Network net;
Library OS;
Bucket bucket;
Spark spark;
Scorelist scores;
Game game;
Picture icon;

Fl_Menu_Item menu[13]=
{
	{"Game",0,0,0,FL_SUBMENU},
	{"New game",  FL_ALT+'n',cb_newgame,0,FL_MENU_DIVIDER},
	{"Pause game",FL_ALT+'p',cb_pause},
	{"Warp to level...", 0,cb_level,0,FL_MENU_DIVIDER},
	{"View high scores", 0,cb_highscore,0,FL_MENU_DIVIDER},
	{"Quit game",        0,cb_quit},
	{ 0 },
	{"Info",0,0,0,FL_SUBMENU},
	{"Story of exBill",   0,cb_story},
	{"Rules",            0,cb_rules,0,FL_MENU_DIVIDER},
	{"About exBill",      0,cb_about},
	{ 0 },
	{ 0 }
};

Fl_Double_Window *mainWnd;
Fl_Menu_Bar* menubar;
BillDrawing *field;

int Game::RAND(int lb, int ub)
{
	return (rand()%(ub-lb+1) + lb);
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


void Game::setup_level (unsigned int lev)
{
	level = lev;
	bill.setup();
	grabbed = EMPTY;
	net.setup();
	iteration = efficiency = 0;
}


void Game::start(unsigned int lev)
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
	exit(0);
}


void Game::update_info()
{
	efficiency += ((100*net.base-10*net.win)/net.units);
}


void Game::update_score (int action)
{
	switch (action)
	{
		case ENDLEVEL: score+=(level*efficiency/iteration); break;
		default: score+=(action*action*BILLPOINTS);
	}
}


void Game::warp_to_level (unsigned int lev)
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
	int i, counter=0, flag=0;
	if (state != PLAYING) return;
	mainWnd->cursor(FL_CURSOR_HAND);
	if (bucket.clicked(x, y))
	{
		mainWnd->cursor(FL_CURSOR_NONE);
		grabbed = BUCKET;
	}
	for (i=0; i < bill.MAX_BILLS && !flag; i++)
	{
		if (bill.list[i].state == bill.list[i].OFF
			|| bill.list[i].state == bill.list[i].DYING)
			continue;
		if (bill.list[i].state == bill.list[i].STRAY &&
			bill.list[i].clickedstray(x, y))
		{
								 /*bill.list[i].cargo*/
			mainWnd->cursor(FL_CURSOR_NONE);
			grabbed = i;
			flag = 1;
		}
		else if (bill.list[i].state != bill.list[i].STRAY &&
			bill.list[i].clicked(x, y))
		{
			if (bill.list[i].state == bill.list[i].AT)
				net.computers[bill.list[i].target_c].busy=0;
			bill.list[i].index = -1;
			bill.list[i].cels = bill.dcels;
			bill.list[i].x_offset = -2;
			bill.list[i].y_offset = -15;
			bill.list[i].state = bill.list[i].DYING;
			counter++;
		}
	}
	if (counter) update_score(counter);
}


int Game::button_release(int x, int y)
{
	int i;
	mainWnd->cursor(FL_CURSOR_DEFAULT);
	if (state != PLAYING || grabbed == EMPTY)
		return 0;
	if (grabbed == BUCKET)
	{
		grabbed = EMPTY;
		for (i=0; i<net.ncables; i++)
			if (net.cables[i].onspark(x, y))
		{
			net.cables[i].active=0;
			net.cables[i].delay = spark.delay(level);
		}
		return 1;
	}
	for (i=0; i<net.units; i++)
		if (net.computers[i].oncomputer(x, y)
		&&
		net.computers[i].compatible (bill.list[grabbed].cargo)
		&&
		(net.computers[i].os == OS.WINGDOWS ||
		net.computers[i].os == OS.OFF))
	{
		net.base++;
		if (net.computers[i].os == OS.WINGDOWS)
			net.win--;
		else
			net.off--;
		net.computers[i].os = bill.list[grabbed].cargo;
		bill.list[grabbed].state = bill.list[grabbed].OFF;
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
			fl_message(endgamestr);
			if (score > scores.score[9]) scores.recalc(fl_input(_("You earned a high score.\nEnter your name:"), _("Anonymous")));
			scores.update();
			fl_message(field->hscore);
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
	}
	iteration++;
}


void Game::main(int argc, char **argv)
{
	int c;
	extern char *optarg;

	fl_init_locale_support("exbill", PREFIX"/share/locale");

	level = 0;
	while (argv && argv[0] && (c = getopt(argc, argv, "l:L:")) != -1)
		switch(c)
		{
			case 'l':
			case 'L': level = MAX (1, atoi(optarg)); break;
		}
	srand(time(NULL));
	logo.load("logo");

	bill.load_pix();
	OS.load_pix();
	net.load_pix();
	bucket.load_pix();
	spark.load_pix();
	icon.load("icon");

	//locale support	
	for (int i = 0; i < 13; i++) menu[i].label(_(menu[i].label()));

	mainWnd = new Fl_Double_Window(game.scrwidth+4,game.scrheight+27,"eX bill");
	menubar= new Fl_Menu_Bar(0,0,mainWnd->w(),25);
	menubar->menu(menu);
	menubar->box(FL_FLAT_BOX);

	field = new BillDrawing(2,25,mainWnd->w()-4,mainWnd->h()-27);
	field->end();
	mainWnd->add(menubar);
	mainWnd->add(field);
	mainWnd->callback(cb_quit);
	mainWnd->end();
#ifdef WIN32
	mainWnd->icon(LoadIcon(fl_display,MAKEINTRESOURCE(101)));
#endif
	mainWnd->show(argc,argv);
	field->show();
	scores.read();
	scores.update();

	state = WAITING;
	if (level) start(level);
}


int main(int argc, char **argv)
{
	if (argc>1 && !strcmp(argv[1], "-v"))
	{
		printf("eXBill version 1.0\n\n");
		exit(0);
	}
	if (argc>1 && !strcmp(argv[1], "-h"))
	{
		printf ("eXBill version 1.0\n");
		printf (_("Options:\n"));
		printf (_("-l n, -L n\tStart at level n.\n"));
		printf (_("-v\t\tPrint version number and exit.\n"));
		printf (_("-h\t\tPrint help and exit.\n"));
		printf (_("leaves the window.\n"));
		printf (_("All standard X Intrinsics options are also "));
		printf (_("supported.\n\n"));
		exit(0);
	}
	game.main(argc, argv);
	return Fl::run();
}
