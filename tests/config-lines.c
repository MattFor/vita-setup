// Prints what the app finds in a config.txt, for tests/check-config.py: a line `unclear` or `clear`, then the numbers of the lines that taiHEN cannot use. With a second file name, writes the file with all three plugins there.
#include "../src/config.h"

#include <stdio.h>

int main( int argc, char** argv )
{
	static char text[CONFIG_ROOM], next[CONFIG_ROOM];
	FILE*       file = argc > 1 ? fopen( argv[1], "rb" ) : NULL;
	if ( !file )
	{
		return 2;
	}
	int len = fread( text, 1, sizeof( text ), file );
	fclose( file );
	struct config_facts facts;
	config_look( text, len, &facts );
	puts( facts.unclear ? "unclear" : "clear" );
	struct config_reader reader = { text, text + len, 1 };
	struct line          line, section = { 0 };
	while ( config_next( &reader, &line ) )
	{
		if ( !config_line_ok( &line, section.text, section.len ) )
		{
			printf( "%d\n", line.number );
		}
		if ( line.kind == LINE_SECTION || line.kind == LINE_HALT )
		{
			section = line;
		}
	}
	if ( argc > 2 && ( file = fopen( argv[2], "wb" ) ) )
	{
		bool want[PARTS];
		for ( int i = 0; i < PARTS; i++ )
		{
			want[i] = !facts.part[i].line && !facts.part[i].halted;
		}
		fwrite( next, 1, config_add( text, len, want, next ), file );
		fclose( file );
	}
}
