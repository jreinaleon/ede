#include "objects.h"
#include "field.h"

int Bucket::clicked (int x, int y)
{
	return (x > 0 && y > 0 && x < width && y < height);
}


void Bucket::draw()
{
	if (game.grabbed != game.BUCKET) picture.draw(0, 0);
	else picture.draw(Fl::event_x()-field->x()-picture.width/2,Fl::event_y()-field->y());
	if(game.grabbed>=0)
	{
		const int cargo = bill.list[game.grabbed].cargo;
		if (cargo >= 0)
		{
			const Picture &os = OS.os[cargo];
			os.draw(Fl::event_x()-field->x()-os.width/2,
				Fl::event_y()-field->y()-os.height/2);
		}
	}
}


void Bucket::load_pix()
{
	picture.load("bucket");
	width = picture.width;
	height = picture.height;
}
