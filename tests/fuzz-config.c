// config.txt: this app's reader against taiHEN's own parser, and the promises of `config_add`. For libFuzzer.
#include "../src/config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <taihen/parser.h>

#define CHECK( what )                                                    \
	do                                                                   \
	{                                                                    \
		if ( !( what ) )                                                 \
		{                                                                \
			fprintf( stderr, "%s:%d: %s\n", __FILE__, __LINE__, #what ); \
			abort();                                                     \
		}                                                                \
	} while ( 0 )

enum
{
	TEXT = 1 << 16,
};

static const char* const tokens[] = {
	"*KERNEL",
	"*main",
	"*ALL",
	"*!main",
	"*!KERNEL",
	"* ! ALL",
	"*NPXS10015",
	"*",
	"\n",
	"\n",
	"\n",
	"\n",
	"\r\n",
	"\r",
	" ",
	"\t",
	"#",
	"!",
	"ur0:tai/vitacompanion_kernel.skprx",
	"ur0:tai/vitacompanion.suprx",
	"ur0:tai/vitastream.skprx",
	"UR0:/tai/VitaStream.skprx",
	"ux0:data/vitacompanion.suprx",
	"ur0:tai/udcd_uvc.skprx",
	"ur0:tai/vitastream_diagnostic.skprx",
	"ur0:tai/henkaku.suprx",
	"\n*KERNEL\n",
	"\n*main\n",
	"\nur0:tai/x.skprx\n",
	"\xC3\xA9",
	"\xFF",
	"\xEF\xBB\xBF",
	"ur0:tai/",
	".skprx",
	"0123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789"
};

struct list
{
	char   text[2 * TEXT];
	size_t len;
	int    count[PARTS];
	int    rivals;
};

static void on_path( const char* path, void* param )
{
	struct list* list = param;
	size_t       len  = strlen( path );
	const char*  name = path;
	for ( const char* c = path; *c; c++ )
	{
		name = *c == '/' || *c == ':' ? c + 1 : name;
	}
	bool known = false;
	for ( int i = 0; i < PARTS; i++ )
	{
		bool same = strcasecmp( name, part_name[i] ) == 0;
		list->count[i] += same;
		known |= same;
	}
	list->rivals += !known && ( strncasecmp( name, "udcd_uvc", 8 ) == 0 || strncasecmp( name, "vitastream", 10 ) == 0 );
	if ( list->len + len + 2 < sizeof( list->text ) )
	{
		memcpy( list->text + list->len, path, len );
		list->text[list->len + len] = '\n';
		list->len += len + 1;
	}
}

static void loads( const char* text, const char* title, struct list* list )
{
	memset( list, 0, sizeof( *list ) );
	taihen_config_parse( text, title, on_path, list );
}

int LLVMFuzzerTestOneInput( const unsigned char* data, size_t size )
{
	static char        old[TEXT + 1], new[CONFIG_ROOM + 1], again[CONFIG_ROOM + 1];
	static struct list kernel, shell, title, kernel_new, shell_new, title_new;
	if ( size < 2 )
	{
		return 0;
	}
	int len = 0;
	if ( data[0] & 1 )
	{
		len = size - 1 < TEXT ? size - 1 : TEXT;
		memcpy( old, data + 1, len );
	}
	else
	{
		for ( size_t i = 1; i < size; i++ )
		{
			const char* token = tokens[data[i] % ( sizeof( tokens ) / sizeof( *tokens ) )];
			int         n     = strlen( token );
			if ( len + n > TEXT )
			{
				break;
			}
			memcpy( old + len, token, n );
			len += n;
		}
	}
	old[len] = 0;

	struct config_facts facts, after;
	config_look( old, len, &facts );
	loads( old, "KERNEL", &kernel );
	loads( old, "main", &shell );
	loads( old, "NPXS10015", &title );
	bool                 broken = false;
	struct config_reader reader = { old, old + len, 1 };
	for ( struct line line; config_next( &reader, &line ); )
	{
		broken |= line.kind == LINE_BROKEN;
	}
	if ( !facts.unclear && !broken )
	{
		// The same lines count as loaded as in taiHEN. It hands on a path that is not UTF-8 too, and no file has such a name.
		CHECK( !facts.part[COMPANION_KERNEL].line == !kernel.count[COMPANION_KERNEL] );
		CHECK( !facts.part[STREAM].line == !kernel.count[STREAM] );
		CHECK( !facts.part[COMPANION_USER].line == !shell.count[COMPANION_USER] );
		CHECK( !facts.rival_line == !kernel.rivals );
	}

	bool want[PARTS];
	for ( int i = 0; i < PARTS; i++ )
	{
		want[i] = data[0] >> ( i + 1 ) & 1;
	}
	int new_len  = config_add( old, len, want, new );
	new[new_len] = 0;
	CHECK( new_len >= len && memcmp( new, old, len ) == 0 );
	CHECK( new_len == len || new_len % 4096 );
	config_look( new, new_len, &after );
	CHECK( facts.unclear || !after.unclear );
	CHECK( after.bad_lines <= facts.bad_lines );
	if ( facts.unclear )
	{
		return 0;
	}
	loads( new, "KERNEL", &kernel_new );
	loads( new, "main", &shell_new );
	loads( new, "NPXS10015", &title_new );
	// Everything that loaded before still does, in its order; what comes after is exactly what was wanted.
	CHECK( memcmp( kernel_new.text, kernel.text, kernel.len ) == 0 && memcmp( shell_new.text, shell.text, shell.len ) == 0 );
	CHECK( title_new.len == title.len && memcmp( title_new.text, title.text, title.len ) == 0 );
	for ( int i = 0; i < PARTS; i++ )
	{
		struct list *was = i == COMPANION_USER ? &shell : &kernel, *now = i == COMPANION_USER ? &shell_new : &kernel_new;
		// The app refuses a halted section, so nothing is promised for one.
		CHECK( facts.part[i].halted || now->count[i] == was->count[i] + want[i] );
		CHECK( !want[i] || facts.part[i].halted || after.part[i].line );
		want[i] = want[i] && !after.part[i].line;
	}
	bool halted = facts.part[COMPANION_KERNEL].halted || facts.part[COMPANION_USER].halted;
	CHECK( halted || config_add( new, new_len, want, again ) == new_len );
	return 0;
}
