#include <efltk/Fl_Config.h>
#include <efltk/Fl_Locale.h>

#include "objects.h"
#include "x11.h"

Fl_Config appConfig("EDE Team", "exbill");

void Scorelist::read()
{
	for (int i=0; i<10; i++)
	{
	    char section[8];
	    snprintf(section, sizeof(section)-1, "%d", i);
	    appConfig.set_section(section);
	    appConfig.read("Name", name[i], "me", sizeof(name[i]));
	    appConfig.read("Level", level[i]);
	    appConfig.read("Score", score[i]);
	}
}


void Scorelist::write()
{
	for (int i=0; i<10; i++)
	{
	    char sec[8];
	    snprintf(sec, sizeof(sec)-1, "%d", i);
	    appConfig.create_section(sec);
	    appConfig.set_section(sec);
	    appConfig.write("Name", name[i]);
	    appConfig.write("Level", (int)level[i]);
	    appConfig.write("Score", (int)score[i]);
	}
	appConfig.flush();
}


/*  Add new high score to list   */
void Scorelist::recalc (const char *str)
{
	int i;
	if (score[9] >= game.score) return;
	for (i=9; i>0; i--)
	{
		if (score[i-1] < game.score)
		{
			strcpy (name[i], name[i-1]);
			level[i] = level[i-1];
			score[i] = score[i-1];
		}
		else break;
	}
	if(str!=NULL)strncpy (name[i], str,20);
	else strcpy (name[i], _("Anonymous"));
	level[i] = game.level;
	score[i] = game.score;
}


void Scorelist::update()
{
	char str[500], temp[40];
	int i, j;
	strcpy (str, _("High Scores:\n\n"));
	strcat (str, _("Name                 Level    Score\n"));
	for (i=0; i<10; i++)
	{
		strcat (str, name[i]);
		for (j=strlen(name[i]); j<21; j++) strcat (str, " ");
		snprintf (temp, sizeof(temp)-1, "%5d  %7d\n", level[i], score[i]);
		strcat (str, temp);
	}
	field->update_hsbox(str);
}
