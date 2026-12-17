#include "Picture.h"
#include "objects.h"

static int hexdigit(int x)
{
	if (isdigit(x)) return x-'0';
	if (isupper(x)) return x-'A'+10;
	if (islower(x)) return x-'a'+10;
	return 20;
}


int Picture::load_file(const char *name)
{
	FILE *f = fopen(name,"r");
	if (!f)
	{
		fl_message(_("Can't open %s, %s"),name,strerror(errno));
		return 0;
	}
	if (_s_data)
	{
		for (int i=numlines; i--;) delete[] _s_data[i];
	}
#define BUFSIZE 2048
	char buffer[BUFSIZE];
	int i = 0;
	while (fgets(buffer, BUFSIZE, f))
	{
		if (buffer[0] != '\"') continue;
		char *p = buffer;
		char *q = buffer+1;
		while (*q != '\"')
		{
			if (*q == '\\') switch (*++q)
			{
				case '\n':
					fgets(q,(buffer+BUFSIZE)-q,f); break;
				case 0:
					break;
				case 'x':
				{
					q++;
					int n = 0;
					for (int x = 0; x < 3; x++)
					{
						int d = hexdigit(*q);
						if (d > 15) break;
						n = (n<<4)+d;
						q++;
					}
					*p++ = n;
				} break;
				default:
				{
					int c = *q++;
					if (c>='0' && c<='7')
					{
						c -= '0';
						for (int x=0; x<2; x++)
						{
							int d = hexdigit(*q);
							if (d>7) break;
							c = (c<<3)+d;
							q++;
						}
					}
					*p++ = c;
				} break;
			}
			else
			{
				*p++ = *q++;
			}
		}
		*p++ = 0;
		if (i >= sizeof_s_data)
		{
			sizeof_s_data = 2*sizeof_s_data+100;
			char **new_s_data = new char *[sizeof_s_data];
			for (int j=0; j<i; j++) new_s_data[j] = _s_data[j];
			delete[] _s_data;
			_s_data = new_s_data;
		}
		_s_data[i] = new char[p-buffer];
		memcpy(_s_data[i],buffer,p-buffer);
		i++;
	}
	numlines = i;
	fclose(f);
	return i;
}


void Picture::load(const char *name, int index)
{
	char *dir = PREFIX"/share/ede/apps/exbill/";
	int i;
	char file[FL_PATH_MAX];
	if (index>=0)
	{    
	    snprintf(file, sizeof(file)-1, "%s%s_%d.xpm", dir, name, index);
	}
	else snprintf(file, sizeof(file)-1, "%s%s.xpm", dir, name);
	i = load_file(file);
	if (!i)
	{   fl_message(_("Cannot open %s\n"), file);
	    exit(1);
	}
	pix = new Fl_Image(_s_data);
	width = pix->width();
	height = pix->height();
}
