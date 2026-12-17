#ifndef SCORELIST_H
#define SCORELIST_H

class Scorelist {
public:
	char name[10][21];
	int level[10];
	int score[10];
	
	void read();
	void write();
	void recalc(const char *str);
	void update();
};

#endif
