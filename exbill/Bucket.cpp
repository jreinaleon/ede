#include "objects.h"
#include "x11.h"

int Bucket::clicked (int x, int y)
{
	return (x > 0 && y > 0 && x < width && y < height);
}


void Bucket::draw()
{
	if (game.grabbed != game.BUCKET) picture.draw(0, 0);
	else picture.draw(Fl::event_x()-field->x()-picture.width/2,Fl::event_y()-field->y());
	if(game.grabbed!=game.EMPTY && game.grabbed != game.BUCKET)
	{
		OS.os[bill.list[game.grabbed].cargo].draw(
			Fl::event_x()-field->x()-OS.os[bill.list[game.grabbed].cargo].width/2,
			Fl::event_y()-field->y()-OS.os[bill.list[game.grabbed].cargo].height/2);
	}
}


void Bucket::load_pix()
{
	picture.load("bucket");
	width = picture.width;
	height = picture.height;
}
