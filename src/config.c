#include "config.h"

#include <stdio.h>
#include <string.h>

const char* const part_name[PARTS] = {
	"vitacompanion_kernel.skprx",
	"vitacompanion.suprx",
	"vitastream.skprx",
};

static bool is_space( char c )
{
	return c == ' ' || ( c >= '\t' && c <= '\r' );
}

static char lower( char c )
{
	return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

static bool same( const char* text, int len, const char* word )
{
	return len == ( int )strlen( word ) && memcmp( text, word, len ) == 0;
}

static bool starts( const char* text, int len, const char* word )
{
	int n = strlen( word );
	if ( len < n )
	{
		return false;
	}
	for ( int i = 0; i < n; i++ )
	{
		if ( lower( text[i] ) != word[i] )
		{
			return false;
		}
	}
	return true;
}

static bool same_word( const char* text, int len, const char* word )
{
	return len == ( int )strlen( word ) && starts( text, len, word );
}

static bool ends( const char* text, int len, const char* word )
{
	int n = strlen( word );
	return len >= n && same_word( text + len - n, n, word );
}

static bool is_utf8( const unsigned char* s, int len )
{
	for ( int i = 0; i < len; )
	{
		unsigned c    = s[i++];
		int      more = c < 0x80 ? 0 : c >= 0xC2 && c <= 0xDF ? 1
		                     : ( c & 0xF0 ) == 0xE0           ? 2
		                     : c >= 0xF0 && c <= 0xF4         ? 3
		                                                      : -1;
		if ( more < 0 || more > len - i )
		{
			return false;
		}
		// Overlong forms, surrogates and what lies above U+10FFFF.
		if ( more && ( ( c == 0xE0 && s[i] < 0xA0 ) || ( c == 0xED && s[i] > 0x9F ) || ( c == 0xF0 && s[i] < 0x90 ) || ( c == 0xF4 && s[i] > 0x8F ) ) )
		{
			return false;
		}
		while ( more-- )
		{
			if ( ( s[i++] & 0xC0 ) != 0x80 )
			{
				return false;
			}
		}
	}
	return true;
}

static void trim( const char** text, int* len )
{
	while ( *len && is_space( ( *text )[0] ) )
	{
		++*text;
		--*len;
	}
	while ( *len && is_space( ( *text )[*len - 1] ) )
	{
		--*len;
	}
}

bool config_next( struct config_reader* reader, struct line* line )
{
	if ( reader->at >= reader->end )
	{
		return false;
	}
	const char* raw = reader->at;
	int         len = 0, left = reader->end - raw;
	while ( len < left && raw[len] && raw[len] != '\n' && raw[len] != '\r' )
	{
		len++;
	}
	*line = ( struct line ){ .kind = LINE_COMMENT, .number = reader->number, .text = raw, .len = len };
	if ( len >= LINE_BYTES || ( len < left && raw[len] == 0 ) )
	{
		line->kind = LINE_END;
		reader->at = reader->end;
		return true;
	}
	reader->at = raw + len + 1;
	reader->number += len < left && raw[len] == '\n';
	trim( &line->text, &line->len );
	if ( !is_utf8( ( const unsigned char* )raw, len ) )
	{
		line->kind = LINE_BROKEN;
		return true;
	}
	if ( line->len == 0 || line->text[0] == '#' )
	{
		return true;
	}
	line->kind = LINE_PATH;
	for ( const char* mark = "*!"; *mark && line->len && line->text[0] == *mark; mark++ )
	{
		line->kind = *mark == '*' ? LINE_SECTION : LINE_HALT;
		line->text++;
		line->len--;
		trim( &line->text, &line->len );
	}
	return true;
}

static bool path_ok( const char* path, int len, bool kernel )
{
	static const char* const devices[] = { "ux0:", "ur0:", "uma0:", "imc0:", "xmc0:", "grw0:", "gro0:", "vs0:", "os0:", "sa0:", "pd0:", "vd0:", "tm0:", "ud0:", "sd0:" };
	if ( memchr( path, '\\', len ) || !ends( path, len, kernel ? ".skprx" : ".suprx" ) )
	{
		return false;
	}
	for ( unsigned i = 0; i < sizeof( devices ) / sizeof( *devices ); i++ )
	{
		if ( starts( path, len, devices[i] ) )
		{
			return true;
		}
	}
	return false;
}

static bool section_ok( const char* name, int len )
{
	for ( int i = 0; i < len; i++ )
	{
		if ( is_space( name[i] ) || name[i] == '#' )
		{
			return false;
		}
	}
	bool title = len == 9;
	for ( int i = 0; i < len; i++ )
	{
		char c = lower( name[i] );
		title  = title && ( ( c >= 'a' && c <= 'z' ) || ( c >= '0' && c <= '9' ) );
	}
	if ( title )
	{
		for ( int i = 0; i < len; i++ )
		{
			if ( name[i] >= 'a' && name[i] <= 'z' )
			{
				return false;
			}
		}
		return true;
	}
	return len && ( !same_word( name, len, "kernel" ) || same( name, len, "KERNEL" ) ) &&
	       ( !same_word( name, len, "main" ) || same( name, len, "main" ) ) &&
	       ( !same_word( name, len, "all" ) || same( name, len, "ALL" ) );
}

bool config_line_ok( const struct line* line, const char* section, int section_len )
{
	switch ( line->kind )
	{
		case LINE_COMMENT:
			return true;
		case LINE_SECTION:
		case LINE_HALT:
			return section_ok( line->text, line->len );
		case LINE_PATH:
			return section && path_ok( line->text, line->len, same( section, section_len, "KERNEL" ) );
		default:
			return false;
	}
}

static void unclear( struct config_facts* facts, int line, const char* why )
{
	if ( !facts->unclear )
	{
		facts->unclear      = why;
		facts->unclear_line = line;
	}
}

static const char* base( const char* path, int* len )
{
	for ( int i = *len; i-- > 0; )
	{
		if ( path[i] == '/' || path[i] == ':' )
		{
			*len -= i + 1;
			return path + i + 1;
		}
	}
	return path;
}

static int part_of( const char* path, int len )
{
	const char* name = base( path, &len );
	for ( int i = 0; i < PARTS; i++ )
	{
		if ( same_word( name, len, part_name[i] ) )
		{
			return i;
		}
	}
	return PARTS;
}

static bool in_ur0_tai( const char* path, int len )
{
	int name = len;
	base( path, &name );
	return same_word( path, len - name, "ur0:tai/" ) || same_word( path, len - name, "ur0:/tai/" );
}

void config_look( const char* text, int len, struct config_facts* facts )
{
	*facts = ( struct config_facts ){ 0 };
	if ( len > CONFIG_MAX )
	{
		unclear( facts, 0, "it is larger than 1 MiB" );
		return;
	}
	if ( len >= 3 && memcmp( text, "\xEF\xBB\xBF", 3 ) == 0 )
	{
		unclear( facts, 1, "it starts with a byte order mark" );
	}
	const char* feed = memchr( text, '\n', len );
	facts->crlf      = feed && feed > text && feed[-1] == '\r';
	facts->open_end  = len && text[len - 1] != '\n' && text[len - 1] != '\r';

	struct config_reader reader = { text, text + len, 1 };
	struct line          line, section = { 0 };
	bool                 halt_kernel = false, halt_main = false;
	while ( config_next( &reader, &line ) )
	{
		if ( !config_line_ok( &line, section.text, section.len ) )
		{
			facts->first_bad = facts->bad_lines++ ? facts->first_bad : line.number;
		}
		if ( line.kind == LINE_END )
		{
			unclear( facts, line.number, line.len >= LINE_BYTES ? "a line has 256 bytes or more" : "it holds a NUL byte" );
		}
		else if ( line.kind == LINE_BROKEN && line.text[0] == '*' )
		{
			unclear( facts, line.number, "a section name is not UTF-8" );
		}
		else if ( line.kind == LINE_SECTION || line.kind == LINE_HALT )
		{
			if ( section.kind == LINE_HALT )
			{
				halt_kernel |= same( section.text, section.len, "KERNEL" );
				halt_main |= same( section.text, section.len, "main" ) || same( section.text, section.len, "ALL" );
			}
			section = line;
		}
		else if ( line.kind == LINE_COMMENT && line.len )
		{
			const char* path = line.text;
			int         left = line.len;
			while ( left && ( *path == '#' || is_space( *path ) ) )
			{
				path++;
				left--;
			}
			int part = part_of( path, left );
			if ( part < PARTS && !facts->part[part].off_line && path_ok( path, left, part != COMPANION_USER ) )
			{
				facts->part[part].off_line = line.number;
			}
		}
		else if ( line.kind == LINE_PATH && section.text )
		{
			bool        kernel = same( section.text, section.len, "KERNEL" );
			bool        shell  = same( section.text, section.len, "main" ) || same( section.text, section.len, "ALL" );
			bool        read   = kernel ? !halt_kernel : shell && !halt_main;
			int         part = part_of( line.text, line.len ), name_len = line.len;
			const char* name = base( line.text, &name_len );
			if ( part < PARTS && !( read && kernel == ( part != COMPANION_USER ) ) )
			{
				facts->part[part].wrong_line = line.number;
			}
			else if ( part < PARTS && !facts->part[part].line )
			{
				facts->part[part].line      = line.number;
				facts->part[part].elsewhere = !in_ur0_tai( line.text, line.len );
				memcpy( facts->part[part].path, line.text, line.len );
			}
			else if ( part == PARTS && read && kernel && !facts->rival_line && ( starts( name, name_len, "udcd_uvc" ) || starts( name, name_len, "vitastream" ) ) )
			{
				facts->rival_line = line.number;
				memcpy( facts->rival, line.text, line.len );
			}
			else if ( part == PARTS && read && kernel && !facts->mount_line && ( starts( name, name_len, "storagemgr" ) || starts( name, name_len, "gamesd" ) || starts( name, name_len, "usbmc" ) ) )
			{
				facts->mount_line = line.number;
				memcpy( facts->mount, line.text, line.len );
			}
		}
	}
	if ( !section.text )
	{
		unclear( facts, 0, "it has no section such as *KERNEL" );
	}
	else if ( section.len < LINE_BYTES )
	{
		memcpy( facts->last_section, section.text, section.len );
	}
	if ( section.kind == LINE_HALT )
	{
		halt_kernel |= same( section.text, section.len, "KERNEL" );
		halt_main |= same( section.text, section.len, "main" ) || same( section.text, section.len, "ALL" );
	}
	facts->part[COMPANION_KERNEL].halted = facts->part[STREAM].halted = halt_kernel;
	facts->part[COMPANION_USER].halted                                = halt_main;
}

int config_add( const char* old, int len, const bool want[PARTS], char* out )
{
	struct config_facts facts;
	config_look( old, len, &facts );
	const char* eol     = facts.crlf ? "\r\n" : "\n";
	const char* section = facts.last_section;
	memcpy( out, old, len );
	int                    at      = len;
	static const enum part order[] = { COMPANION_KERNEL, STREAM, COMPANION_USER };
	for ( int i = 0; i < PARTS; i++ )
	{
		if ( !want[order[i]] )
		{
			continue;
		}
		const char* need = order[i] == COMPANION_USER ? "main" : "KERNEL";
		at += snprintf( out + at, CONFIG_ROOM - at, "%s", at == len && facts.open_end ? eol : "" );
		if ( strcmp( section, need ) != 0 )
		{
			at += snprintf( out + at, CONFIG_ROOM - at, "*%s%s", need, eol );
			section = need;
		}
		at += snprintf( out + at, CONFIG_ROOM - at, "ur0:tai/%s%s", part_name[order[i]], eol );
	}
	if ( at > len && at % 4096 == 0 )
	{
		// taiHEN adds no end to the text, so a file of whole pages would be read too far.
		at += snprintf( out + at, CONFIG_ROOM - at, "%s", eol );
	}
	return at;
}
