#include "setup.h"

#include "sha256.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#define TAI "ur0:tai/"
#define CONFIG TAI "config.txt"
#define USB_FILE TAI USB_NAME
#define STREAM_SETTINGS TAI "vitastream.cfg"
#define FIRST_CONFIG "ux0:tai/config.txt"
#define MAGIC "vita-setup 1\n"

enum
{
	RECORDS = 9,
	MARGIN  = 1 << 20,
};

static bool fail( struct setup* s, const char* text, ... ) __attribute__( ( format( printf, 2, 3 ) ) );

static bool fail( struct setup* s, const char* text, ... )
{
	va_list list;
	va_start( list, text );
	vsnprintf( s->why, sizeof( s->why ), text, list );
	va_end( list );
	return false;
}

// Adds to `why` what an undo leaves alone.
static void leave( struct setup* s, const char* text, ... ) __attribute__( ( format( printf, 2, 3 ) ) );

static void leave( struct setup* s, const char* text, ... )
{
	size_t len = strlen( s->why );
	if ( len && len + 1 < sizeof( s->why ) )
	{
		strcpy( s->why + len++, " " );
	}
	va_list list;
	va_start( list, text );
	vsnprintf( s->why + len, sizeof( s->why ) - len, text, list );
	va_end( list );
}

static const char* meaning( int error )
{
	return error == FS_MISSING ? "it is not there" : error == FS_EXISTS ? "the name is taken"
	                                       : error == FS_FULL           ? "no space is left"
	                                                                    : "the console reports an error";
}

// The only names that this app changes. config.txt can be written, never removed or renamed.
static bool allowed( const char* path, bool gone )
{
	if ( strncmp( path, TAI, strlen( TAI ) ) != 0 || strpbrk( path + strlen( TAI ), "/:\\" ) )
	{
		return false;
	}
	const char* name = path + strlen( TAI );
	if ( strcmp( name, "config.txt" ) == 0 )
	{
		return !gone;
	}
	for ( int i = 0; i < PARTS; i++ )
	{
		size_t len = strlen( part_name[i] );
		if ( strncmp( name, part_name[i], len ) == 0 )
		{
			return !name[len] || strcmp( name + len, ".new" ) == 0 || strncmp( name + len, ".old-", 5 ) == 0;
		}
	}
	return strcmp( name, USB_NAME ) == 0 || strncmp( name, "config-", 7 ) == 0 || strncmp( name, "vita-setup-", 11 ) == 0;
}

static int create( struct setup* s, const char* path )
{
	return allowed( path, false ) ? s->fs->create( s->fs->ctx, path ) : FS_ERROR;
}

static int write( struct setup* s, const char* path, uint32_t at, const void* from, uint32_t len )
{
	return allowed( path, false ) ? s->fs->write( s->fs->ctx, path, at, from, len ) : FS_ERROR;
}

// Brings a change of the folder to the storage. A console that fails at the first try, before anything is written, gets
// the install all the same: VitaShell and HENkaku never do this sync, and each written file is synced and read back.
static int settle( struct setup* s, int got )
{
	int synced = got < 0 ? got : s->fs->sync( s->fs->ctx );
	return synced < 0 && !s->no_sync ? synced : got;
}

static int move( struct setup* s, const char* from, const char* to )
{
	return allowed( from, true ) && allowed( to, true ) ? settle( s, s->fs->rename( s->fs->ctx, from, to ) ) : FS_ERROR;
}

static int drop( struct setup* s, const char* path )
{
	int got = allowed( path, true ) ? settle( s, s->fs->remove( s->fs->ctx, path ) ) : FS_ERROR;
	return got == FS_MISSING ? 0 : got;
}

static int load( struct setup* s, const char* path, char* to, int room )
{
	return s->fs->read( s->fs->ctx, path, 0, to, room );
}

static bool exists( struct setup* s, const char* path )
{
	char byte;
	return load( s, path, &byte, 1 ) != FS_MISSING;
}

static void hash_text( const char* text, int len, char hex[65] )
{
	struct sha256 sha;
	sha256_start( &sha );
	sha256_add( &sha, text, len );
	sha256_hex( &sha, hex );
}

static char chunk[1 << 16];

// Returns 0, or an error with an empty `hex`.
static int hash_file( struct setup* s, const char* path, char hex[65] )
{
	struct sha256 sha;
	sha256_start( &sha );
	hex[0] = 0;
	int got;
	for ( uint32_t at = 0; ( got = s->fs->read( s->fs->ctx, path, at, chunk, sizeof( chunk ) ) ) > 0; at += got )
	{
		sha256_add( &sha, chunk, got );
		if ( got < ( int )sizeof( chunk ) )
		{
			break;
		}
	}
	if ( got < 0 )
	{
		return got;
	}
	sha256_hex( &sha, hex );
	return 0;
}

static bool file_is( struct setup* s, const char* path, const char* hash )
{
	char hex[65];
	return hash_file( s, path, hex ) == 0 && strcmp( hex, hash ) == 0;
}

struct path
{
	char text[96];
};

static struct path part_path( int part, const char* end )
{
	struct path path;
	snprintf( path.text, sizeof( path.text ), TAI "%s%s", part_name[part], end );
	return path;
}

static struct path old_path( int part, int number )
{
	char end[24];
	snprintf( end, sizeof( end ), ".old-%d", number );
	return part_path( part, end );
}

static struct path record_path( int number )
{
	struct path path;
	snprintf( path.text, sizeof( path.text ), TAI "vita-setup-%d.txt", number );
	return path;
}

static struct path backup_path( const char* name )
{
	struct path path;
	snprintf( path.text, sizeof( path.text ), TAI "%s", name );
	return path;
}

static bool write_new( struct setup* s, const char* path, const char* text, int len )
{
	char hash[65];
	hash_text( text, len, hash );
	int got = create( s, path );
	if ( got >= 0 )
	{
		got = write( s, path, 0, text, len );
	}
	if ( got < 0 )
	{
		return fail( s, "%s could not be written: %s.", path, meaning( got ) );
	}
	return file_is( s, path, hash ) || fail( s, "%s does not read back as written.", path );
}

// The text, or the text with empty lines after it: what an undo leaves when the console does not shorten the file.
static bool holds( const char* now, int len, const char* text, int text_len )
{
	if ( len < text_len || memcmp( now, text, text_len ) != 0 )
	{
		return false;
	}
	while ( len > text_len && now[len - 1] == '\n' )
	{
		len--;
	}
	return len == text_len;
}

// The old text, the new one, or what a cut write leaves between the two.
static bool between( const char* now, int len, const char* old, int old_len, const char* new, int new_len )
{
	if ( len < old_len || len > new_len || memcmp( now, old, old_len ) != 0 )
	{
		return false;
	}
	for ( int i = old_len; i < len; i++ )
	{
		if ( now[i] != new[i] && now[i] != '\n' && now[i] != 0 )
		{
			return false;
		}
	}
	return true;
}

// Writes into the file that is there. Two renames would leave a moment without config.txt, and then taiHEN fails after
// its patches are in the kernel (taihen.c, module_start). New lines go to the end in one write, so a cut keeps every
// old line; an undo shortens the file, or turns the lines into empty ones when the console refuses that.
static bool put_config( struct setup* s, const char* want, int len )
{
	static char text[CONFIG_ROOM];
	int         now = load( s, CONFIG, text, sizeof( text ) );
	if ( now == FS_MISSING )
	{
		now = create( s, CONFIG );
	}
	if ( now < 0 || now == sizeof( text ) )
	{
		return fail( s, "config.txt could not be read: %s.", meaning( now ) );
	}
	int at = 0;
	while ( at < now && at < len && text[at] == want[at] )
	{
		at++;
	}
	if ( now > len && at == len )
	{
		// The length counts, not the answer: a console may say yes and leave the file as it is.
		s->fs->resize( s->fs->ctx, CONFIG, len );
		now = load( s, CONFIG, text, sizeof( text ) );
	}
	int end = now > len ? now : len;
	if ( now >= 0 && at < end )
	{
		memcpy( text, want, len );
		memset( text + len, '\n', end - len );
		int got = write( s, CONFIG, at, text + at, end - at );
		if ( got < 0 )
		{
			return fail( s, "config.txt could not be written: %s.", meaning( got ) );
		}
		if ( now > len )
		{
			s->fs->resize( s->fs->ctx, CONFIG, len );
		}
	}
	int synced = settle( s, 0 );
	if ( synced < 0 )
	{
		return fail( s, "config.txt could not be written: %s.", meaning( synced ) );
	}
	now = load( s, CONFIG, text, sizeof( text ) );
	return ( now >= 0 && holds( text, now, want, len ) ) || fail( s, "config.txt does not read back as written." );
}

static int part_from( const char* name )
{
	for ( int i = 0; i < PARTS; i++ )
	{
		if ( strcmp( name, part_name[i] ) == 0 )
		{
			return i;
		}
	}
	return PARTS;
}

static bool is_hash( const char* text )
{
	return strlen( text ) == 64 && strspn( text, "0123456789abcdef" ) == 64;
}

static bool is_backup( const char* name )
{
	size_t len = strlen( name );
	return len < sizeof( ( ( struct record* )0 )->backup ) && strncmp( name, "config-", 7 ) == 0 &&
	       strspn( name + 7, "0123456789-" ) == len - 11 && strcmp( name + len - 4, ".txt" ) == 0;
}

// False when the file is not from this app. A record without its `ready` line was cut before anything else changed.
static bool parse_record( const char* text, int len, struct record* r )
{
	int head = len < ( int )strlen( MAGIC ) ? len : ( int )strlen( MAGIC );
	if ( memcmp( text, MAGIC, head ) != 0 )
	{
		return !text[0];
	}
	bool strange = false;
	// The text of a cut write has no line end, so it is not read.
	for ( const char *at = text + head, *end; ( end = memchr( at, '\n', text + len - at ) ); at = end + 1 )
	{
		char line[256] = "", key[16] = "", a[80] = "", b[80] = "", c[80] = "", hash[65];
		snprintf( line, sizeof( line ), "%.*s", ( int )( end - at ), at );
		sscanf( line, "%15s %79s %79s %79s", key, a, b, c );
		hash_text( text, at - text, hash );
		if ( strcmp( key, "ready" ) == 0 && strcmp( a, hash ) == 0 )
		{
			r->ready = true;
		}
		else if ( r->ready )
		{
			r->done |= strcmp( key, "done" ) == 0;
			r->undo |= strcmp( key, "undo" ) == 0;
		}
		else if ( strcmp( key, "backup" ) == 0 && is_backup( a ) && is_hash( b ) && is_hash( c ) )
		{
			strcpy( r->backup, a );
			strcpy( r->old_config, b );
			strcpy( r->new_config, c );
		}
		else if ( strcmp( key, "line" ) == 0 && part_from( a ) < PARTS )
		{
			r->line[part_from( a )] = true;
		}
		else if ( strcmp( key, "file" ) == 0 && part_from( a ) < PARTS && is_hash( b ) && ( is_hash( c ) || !*c ) )
		{
			strcpy( r->file[part_from( a )].hash, b );
			strcpy( r->file[part_from( a )].before, c );
		}
		else if ( strcmp( key, "empty" ) == 0 && strcmp( a, USB_NAME ) == 0 )
		{
			r->usb = true;
		}
		else
		{
			strange = true;
		}
	}
	if ( !r->ready )
	{
		*r = ( struct record ){ .number = r->number };
	}
	// A cut write ends in the middle of a line. A whole line that is wrong is damage.
	return !strange;
}

static bool write_record( struct setup* s, const struct record* r )
{
	static char text[2048];
	char        hash[65];
	int         len = snprintf( text, sizeof( text ), MAGIC );
	if ( *r->backup )
	{
		len += snprintf( text + len, sizeof( text ) - len, "backup %s %s %s\n", r->backup, r->old_config, r->new_config );
	}
	for ( int i = 0; i < PARTS; i++ )
	{
		if ( r->line[i] )
		{
			len += snprintf( text + len, sizeof( text ) - len, "line %s\n", part_name[i] );
		}
		if ( *r->file[i].hash )
		{
			len += snprintf( text + len, sizeof( text ) - len, "file %s %s %s\n", part_name[i], r->file[i].hash, r->file[i].before );
		}
	}
	if ( r->usb )
	{
		len += snprintf( text + len, sizeof( text ) - len, "empty " USB_NAME "\n" );
	}
	hash_text( text, len, hash );
	len += snprintf( text + len, sizeof( text ) - len, "ready %s\n", hash );
	return write_new( s, record_path( r->number ).text, text, len );
}

static bool mark( struct setup* s, const char* word )
{
	static char text[4096];
	char        line[16];
	struct path path = record_path( s->last.number );
	int         at   = load( s, path.text, text, sizeof( text ) );
	// The line end in front closes what a cut mark left.
	int len = snprintf( line, sizeof( line ), "\n%s\n", word );
	int got = at < 0 ? at : write( s, path.text, at, line, len );
	return got >= 0 || fail( s, "%s could not be written: %s.", path.text, meaning( got ) );
}

// Reads the backup and works out from it what the install made of config.txt.
static bool load_before( struct setup* s )
{
	char hash[65];
	s->before_len = load( s, backup_path( s->last.backup ).text, s->before, sizeof( s->before ) );
	hash_text( s->before, s->before_len < 0 ? 0 : s->before_len, hash );
	if ( s->before_len < 0 || s->before_len > CONFIG_MAX || strcmp( hash, s->last.old_config ) != 0 )
	{
		s->before_len = -1;
		return false;
	}
	s->after_len = config_add( s->before, s->before_len, s->last.line, s->after );
	return true;
}

static enum config_state compare_config( struct setup* s, int got )
{
	char hash[65];
	if ( got < 0 )
	{
		return got == FS_MISSING ? CONFIG_GONE : CONFIG_UNREADABLE;
	}
	if ( got == 0 )
	{
		return CONFIG_EMPTY;
	}
	hash_text( s->config, s->config_len, hash );
	if ( !*s->last.backup || strcmp( hash, s->last.old_config ) == 0 || ( s->before_len >= 0 && holds( s->config, s->config_len, s->before, s->before_len ) ) )
	{
		return CONFIG_BEFORE;
	}
	if ( strcmp( hash, s->last.new_config ) == 0 )
	{
		return CONFIG_NEW;
	}
	return s->before_len >= 0 && between( s->config, s->config_len, s->before, s->before_len, s->after, s->after_len ) ? CONFIG_PART : CONFIG_OTHER;
}

static void look_at_record( struct setup* s )
{
	static char text[4096];
	s->last       = ( struct record ){ 0 };
	s->phase      = PHASE_NONE;
	s->before_len = -1;
	for ( int number = RECORDS; number; number-- )
	{
		int len = load( s, record_path( number ).text, text, sizeof( text ) );
		if ( len == FS_MISSING )
		{
			continue;
		}
		s->last.number = number;
		if ( len < 0 )
		{
			s->phase = PHASE_UNKNOWN;
			snprintf( s->refuse, sizeof( s->refuse ), "%s could not be read. It says what the last install changed.", record_path( number ).text );
			return;
		}
		if ( len == sizeof( text ) || !parse_record( text, len, &s->last ) )
		{
			s->last  = ( struct record ){ .number = number };
			s->phase = PHASE_UNKNOWN;
			snprintf( s->refuse, sizeof( s->refuse ), "%s is damaged, or not from this app. Such a file says what the last install changed.", record_path( number ).text );
			return;
		}
		s->phase = !s->last.ready ? PHASE_EMPTY : s->last.undo ? PHASE_UNDO
		                                : s->last.done         ? PHASE_DONE
		                                                       : PHASE_CUT;
		if ( *s->last.backup )
		{
			load_before( s );
		}
		return;
	}
}

static void look_at_part( struct setup* s, int part )
{
	const char* path      = s->facts.part[part].line ? s->facts.part[part].path : NULL;
	int         got       = hash_file( s, path ? path : part_path( part, "" ).text, s->part[part].hash );
	s->part[part].version = NULL;
	s->part[part].state   = got == FS_MISSING ? PART_MISSING : got < 0 ? PART_UNREADABLE
	                                                                   : PART_OTHER;
	if ( got == 0 && strcmp( s->part[part].hash, pins[part].hash ) == 0 )
	{
		s->part[part].state   = PART_CURRENT;
		s->part[part].version = pins[part].version;
	}
	for ( int i = 0; got == 0 && i < older_count; i++ )
	{
		if ( ( int )olders[i].part == part && strcmp( s->part[part].hash, olders[i].hash ) == 0 )
		{
			s->part[part].state   = PART_OLDER;
			s->part[part].version = olders[i].version;
		}
	}
}

void setup_look( struct setup* s )
{
	char byte;
	int  got = load( s, CONFIG, s->config, sizeof( s->config ) ), first = load( s, FIRST_CONFIG, &byte, 1 );
	s->refuse[0]  = 0;
	s->no_sync    = s->fs->sync( s->fs->ctx ) < 0;
	s->space      = s->fs->space( s->fs->ctx );
	s->config_len = got < 0 ? 0 : got;
	config_look( s->config, s->config_len, &s->facts );
	look_at_record( s );
	s->config_state = compare_config( s, got );
	s->can_finish   = s->phase == PHASE_CUT && s->config_state <= CONFIG_NEW;
	for ( int i = 0; i < PARTS; i++ )
	{
		look_at_part( s, i );
		s->can_finish &= !*s->last.file[i].hash || strcmp( s->last.file[i].hash, pins[i].hash ) == 0;
	}
	s->usb    = load( s, USB_FILE, &byte, 1 );
	bool bad  = s->config_state >= CONFIG_EMPTY || ( s->config_state == CONFIG_OTHER && ( s->phase != PHASE_DONE || s->facts.unclear ) );
	s->danger = s->phase == PHASE_UNKNOWN || ( bad && ( first == FS_MISSING || s->phase != PHASE_NONE ) );
	if ( *s->refuse )
	{
		return;
	}
	if ( first != FS_MISSING )
	{
		snprintf( s->refuse, sizeof( s->refuse ), first < 0 ? FIRST_CONFIG " could not be read." : "taiHEN reads " FIRST_CONFIG " and ignores " CONFIG ". This app changes only the second one." );
	}
	else if ( got < 0 )
	{
		snprintf( s->refuse, sizeof( s->refuse ), got == FS_MISSING ? "There is no " CONFIG "." : CONFIG " could not be read." );
	}
	else if ( got == 0 )
	{
		snprintf( s->refuse, sizeof( s->refuse ), CONFIG " is empty." );
	}
	else if ( s->facts.unclear )
	{
		int len = snprintf( s->refuse, sizeof( s->refuse ), "config.txt is not understood: %s", s->facts.unclear );
		snprintf( s->refuse + len, sizeof( s->refuse ) - len, s->facts.unclear_line ? " (line %d)." : ".", s->facts.unclear_line );
	}
}

static void block( struct setup* s, const char* text, ... ) __attribute__( ( format( printf, 2, 3 ) ) );

static void block( struct setup* s, const char* text, ... )
{
	va_list list;
	va_start( list, text );
	if ( !*s->blocked )
	{
		vsnprintf( s->blocked, sizeof( s->blocked ), text, list );
	}
	va_end( list );
}

// One plugin: a file that this app does not know, or that lies elsewhere, stays; then its set must need no change.
static void plan_set( struct setup* s, enum part first, enum part last )
{
	int  foreign = -1;
	bool change  = false;
	for ( int i = first; i <= ( int )last; i++ )
	{
		enum part_state state = s->part[i].state;
		if ( s->facts.part[i].wrong_line && !s->facts.part[i].line )
		{
			block( s, "Line %d of config.txt has %s in a section where it does not work. Remove that line first.", s->facts.part[i].wrong_line, part_name[i] );
		}
		s->line[i] = !s->facts.part[i].line;
		if ( s->facts.part[i].elsewhere ? state != PART_CURRENT : state == PART_OTHER || state == PART_UNREADABLE )
		{
			foreign = i;
		}
		else
		{
			s->copy[i] = state != PART_CURRENT;
		}
		if ( s->line[i] && s->facts.part[i].halted )
		{
			block( s, "A section with *! in config.txt stops taiHEN before new lines at the end. Remove the ! first." );
		}
		change |= s->copy[i] || s->line[i];
	}
	if ( foreign < 0 )
	{
		return;
	}
	struct path     usual = part_path( foreign, "" );
	int             line  = s->facts.part[foreign].line;
	const char *    path = line ? s->facts.part[foreign].path : usual.text, *version = s->part[foreign].version, *wanted = pins[foreign].version;
	enum part_state state = s->part[foreign].state;
	if ( state == PART_MISSING )
	{
		snprintf( s->note, sizeof( s->note ), "Line %d of config.txt names %s, and there is no such file.", line, path );
	}
	else if ( version )
	{
		snprintf( s->note, sizeof( s->note ), "Line %d of config.txt loads version %s from %s.", line, version, path );
	}
	else
	{
		snprintf( s->note, sizeof( s->note ), state == PART_UNREADABLE ? "%s could not be read." : "%s is not a version that this app knows.", path );
	}
	if ( change && s->facts.part[foreign].elsewhere )
	{
		block( s, "%s To install version %s, remove that line first.", s->note, wanted );
	}
	else if ( change )
	{
		block( s, "%s It stays. To install version %s, remove or rename it first.", s->note, wanted );
	}
}

// With serial=off, vitastream has no port to share, and VitaCompanion takes the whole cable away from the picture.
static bool serial_off( char* text )
{
	bool off = false;
	for ( char* line = strtok( strncmp( text, "\xEF\xBB\xBF", 3 ) == 0 ? text + 3 : text, "\n" ); line; line = strtok( NULL, "\n" ) )
	{
		char key[8] = "", value[4] = "";
		sscanf( line, " %7[a-zA-Z] = %3[a-zA-Z0-9]", key, value );
		off |= strcasecmp( key, "serial" ) == 0 && ( strcasecmp( value, "off" ) == 0 || strcmp( value, "0" ) == 0 );
	}
	return off;
}

// Only next to a vitastream of this app: without one, VitaCompanion takes the cable away from Content Manager.
static void plan_usb( struct setup* s )
{
	char text[1025]; // vitastream reads no larger file
	int  got    = load( s, STREAM_SETTINGS, text, sizeof( text ) - 1 );
	s->make_usb = s->usb == FS_MISSING && ( s->copy[STREAM] || s->part[STREAM].state == PART_CURRENT );
	if ( s->usb < 0 && s->usb != FS_MISSING )
	{
		block( s, USB_FILE " could not be read." );
	}
	if ( !s->make_usb && !s->copy[STREAM] && !s->line[STREAM] )
	{
		return;
	}
	text[got < 0 ? 0 : got] = 0;
	if ( got < 0 && got != FS_MISSING )
	{
		block( s, STREAM_SETTINGS " could not be read." );
	}
	if ( serial_off( text ) )
	{
		block( s, STREAM_SETTINGS " has serial=off. Then VitaCompanion takes the cable away from the picture. Change it to serial=on first." );
	}
}

void setup_plan( struct setup* s, bool stream )
{
	s->make_usb   = false;
	s->stream     = stream;
	s->blocked[0] = s->note[0] = 0;
	memset( s->copy, 0, sizeof( s->copy ) );
	memset( s->line, 0, sizeof( s->line ) );
	plan_set( s, COMPANION_KERNEL, COMPANION_USER );
	if ( stream )
	{
		if ( s->facts.rival_line )
		{
			block( s, "Line %d of config.txt loads %s. It must never run together with vitastream. Put a # in front of that line, then start this app again.", s->facts.rival_line, s->facts.rival );
		}
		plan_set( s, STREAM, STREAM );
		plan_usb( s );
	}
	int64_t need = MARGIN;
	s->changes   = s->make_usb;
	for ( int i = 0; i < PARTS; i++ )
	{
		s->changes += s->copy[i] + s->line[i];
		need += s->copy[i] ? pins[i].size : 0;
		if ( s->copy[i] && exists( s, part_path( i, ".new" ).text ) )
		{
			block( s, "%s is in the way, and it is not from this app.", part_path( i, ".new" ).text );
		}
		if ( s->copy[i] && s->part[i].state == PART_OLDER && exists( s, old_path( i, s->last.number + 1 ).text ) )
		{
			block( s, "%s is in the way, and it is not from this app.", old_path( i, s->last.number + 1 ).text );
		}
	}
	need += s->config_len;
	if ( s->changes && s->space >= 0 && s->space < need )
	{
		block( s, "ur0: has %d KB free, and the install needs %d KB.", ( int )( s->space / 1024 ), ( int )( need / 1024 ) );
	}
	if ( s->changes && s->last.number == RECORDS )
	{
		block( s, "%d installs are on record. Undo the last one first.", RECORDS );
	}
	s->next_len = config_add( s->config, s->config_len, s->line, s->next );
}

static void tell( struct setup* s, const char* verb, const char* name )
{
	if ( s->step )
	{
		s->step( s->step_ctx, verb, name );
	}
}

static bool copy_part( struct setup* s, int part )
{
	char        from[64];
	struct path to = part_path( part, ".new" );
	snprintf( from, sizeof( from ), "app0:plugins/%s", part_name[part] );
	if ( file_is( s, to.text, s->last.file[part].hash ) )
	{
		return true;
	}
	// Only an earlier cut of this install can have left it.
	int got = drop( s, to.text );
	if ( got >= 0 )
	{
		got = create( s, to.text );
	}
	for ( uint32_t at = 0; got >= 0 && at < pins[part].size; at += got )
	{
		got = s->fs->read( s->fs->ctx, from, at, chunk, sizeof( chunk ) );
		if ( got == 0 )
		{
			break;
		}
		int put = got < 0 ? got : write( s, to.text, at, chunk, got );
		got     = put < 0 ? put : got;
	}
	if ( got < 0 )
	{
		return fail( s, "%s could not be copied: %s.", part_name[part], meaning( got ) );
	}
	return file_is( s, to.text, s->last.file[part].hash ) || fail( s, "%s does not read back as copied.", part_name[part] );
}

static bool swap_part( struct setup* s, int part )
{
	char        now[65];
	struct path path = part_path( part, "" ), new = part_path( part, ".new" );
	int         got = hash_file( s, path.text, now );
	if ( got == 0 && strcmp( now, s->last.file[part].hash ) == 0 )
	{
		return drop( s, new.text ) >= 0 || fail( s, "%s could not be removed.", new.text );
	}
	if ( got == 0 && strcmp( now, s->last.file[part].before ) != 0 )
	{
		return fail( s, "%s changed while the app ran. It was left alone.", part_name[part] );
	}
	if ( got == 0 )
	{
		// taiHEN skips a line whose file is missing, so a cut between the two renames does no harm.
		got = move( s, path.text, old_path( part, s->last.number ).text );
	}
	if ( got >= 0 || got == FS_MISSING )
	{
		got = move( s, new.text, path.text );
	}
	return got >= 0 || fail( s, "%s could not be renamed: %s.", part_name[part], meaning( got ) );
}

// Reads config.txt again. False when it is no longer what the install may add to.
static bool load_config( struct setup* s, bool whole )
{
	char hash[65];
	int  got      = load( s, CONFIG, s->config, sizeof( s->config ) );
	s->config_len = got < 0 ? 0 : got;
	if ( got < 0 && got != FS_MISSING )
	{
		return fail( s, "config.txt could not be read: %s.", meaning( got ) );
	}
	hash_text( s->config, s->config_len, hash );
	if ( got >= 0 && ( whole ? strcmp( hash, s->last.old_config ) == 0 : between( s->config, s->config_len, s->before, s->before_len, s->after, s->after_len ) ) )
	{
		return true;
	}
	return fail( s, "config.txt changed while the app ran. It was left alone." );
}

// One call makes the empty file, so a cut leaves all of it or nothing.
static bool put_usb( struct setup* s )
{
	char byte;
	int  got = load( s, USB_FILE, &byte, 1 );
	if ( got == FS_MISSING )
	{
		got = create( s, USB_FILE );
	}
	got = settle( s, got );
	got = got < 0 ? got : load( s, USB_FILE, &byte, 1 );
	return got >= 0 || fail( s, USB_FILE " could not be created: %s.", meaning( got ) );
}

static bool carry_on( struct setup* s )
{
	struct record* r = &s->last;
	char           hash[65];
	if ( *r->backup )
	{
		struct path path = backup_path( r->backup );
		tell( s, "Back up", "config.txt" );
		if ( !load_before( s ) )
		{
			// config.txt changes only after the backup is complete, so it is still the old one.
			if ( !load_config( s, true ) )
			{
				return false;
			}
			if ( drop( s, path.text ) < 0 || !write_new( s, path.text, s->config, s->config_len ) || !load_before( s ) )
			{
				return fail( s, "The backup %s could not be written.", path.text );
			}
		}
		hash_text( s->after, s->after_len, hash );
		if ( strcmp( hash, r->new_config ) != 0 )
		{
			return fail( s, "Another version of this app began the install. It can only be undone." );
		}
	}
	for ( int i = 0; i < PARTS; i++ )
	{
		if ( *r->file[i].hash && !file_is( s, part_path( i, "" ).text, r->file[i].hash ) )
		{
			tell( s, "Copy", part_name[i] );
			if ( !copy_part( s, i ) )
			{
				return false;
			}
		}
	}
	for ( int i = 0; i < PARTS; i++ )
	{
		if ( *r->file[i].hash )
		{
			tell( s, "Place", part_name[i] );
			if ( !swap_part( s, i ) )
			{
				return false;
			}
			if ( !file_is( s, part_path( i, "" ).text, r->file[i].hash ) )
			{
				return fail( s, "%s does not read back as copied.", part_name[i] );
			}
		}
	}
	if ( *r->backup )
	{
		tell( s, "Change", "config.txt" );
		if ( !load_config( s, false ) || !put_config( s, s->after, s->after_len ) )
		{
			return false;
		}
	}
	if ( r->usb )
	{
		// After config.txt: with this file and without vitastream, VitaCompanion takes the cable for itself.
		tell( s, "Create", USB_NAME );
		if ( !put_usb( s ) )
		{
			return false;
		}
	}
	return mark( s, "done" );
}

bool setup_install( struct setup* s )
{
	char            before[65], now[65], parts[PARTS][65];
	enum part_state states[PARTS];
	int             usb = s->usb;
	s->why[0] = s->kept[0] = 0;
	hash_text( s->config, s->config_len, before );
	for ( int i = 0; i < PARTS; i++ )
	{
		strcpy( parts[i], s->part[i].hash );
		states[i] = s->part[i].state;
	}
	setup_look( s );
	hash_text( s->config, s->config_len, now );
	bool changed = strcmp( before, now ) != 0 || usb != s->usb;
	for ( int i = 0; i < PARTS; i++ )
	{
		changed |= states[i] != s->part[i].state || strcmp( parts[i], s->part[i].hash ) != 0;
	}
	if ( changed && !*s->refuse )
	{
		return fail( s, "A file changed while the app ran. Nothing was written." );
	}
	setup_plan( s, s->stream );
	if ( *s->refuse || *s->blocked || !s->changes || ( s->phase != PHASE_NONE && s->phase != PHASE_DONE ) )
	{
		return fail( s, "%s", *s->refuse ? s->refuse : *s->blocked ? s->blocked
		                                       : !s->changes       ? "There is nothing to change."
		                                                           : "The last run is not finished." );
	}

	struct record r = { .number = s->last.number + 1, .usb = s->make_usb, .ready = true };
	for ( int i = 0; i < PARTS; i++ )
	{
		r.line[i] = s->line[i];
		if ( s->copy[i] )
		{
			strcpy( r.file[i].hash, pins[i].hash );
			strcpy( r.file[i].before, s->part[i].hash );
		}
	}
	if ( s->next_len != s->config_len )
	{
		snprintf( r.backup, sizeof( r.backup ), "config-%.20s.txt", s->stamp );
		for ( int i = 1; exists( s, backup_path( r.backup ).text ) && i < 100; i++ )
		{
			snprintf( r.backup, sizeof( r.backup ), "config-%.20s-%d.txt", s->stamp, i );
		}
		strcpy( r.old_config, before );
		hash_text( s->next, s->next_len, r.new_config );
		if ( !is_backup( r.backup ) || exists( s, backup_path( r.backup ).text ) )
		{
			return fail( s, "There is no free name for a backup of config.txt." );
		}
	}
	if ( !write_record( s, &r ) )
	{
		return false;
	}
	s->last = r;
	return carry_on( s );
}

bool setup_finish( struct setup* s )
{
	s->why[0] = s->kept[0] = 0;
	setup_look( s );
	return s->can_finish ? carry_on( s ) : fail( s, "This install cannot be finished. It can only be undone." );
}

static bool undo_part( struct setup* s, int part )
{
	char        now[65], older[65];
	const char *hash = s->last.file[part].hash, *before = s->last.file[part].before;
	struct path path = part_path( part, "" ), old = old_path( part, s->last.number );
	if ( !*hash )
	{
		return true;
	}
	int got = hash_file( s, path.text, now ), old_got = *before ? hash_file( s, old.text, older ) : FS_MISSING;
	if ( ( got < 0 && got != FS_MISSING ) || ( old_got < 0 && old_got != FS_MISSING ) )
	{
		return fail( s, "%s could not be read.", got < 0 && got != FS_MISSING ? path.text : old.text );
	}
	bool back = old_got == 0 && strcmp( older, before ) == 0, new = got == 0 && strcmp( now, hash ) == 0;
	if ( *before && !back && ( new || got == FS_MISSING ) )
	{
		// The new file is better than none.
		leave( s, new ? "%s stays, because %s is gone or was changed." : "%s is not there, and %s is gone or was changed.", part_name[part], old.text );
	}
	else if ( new )
	{
		got = drop( s, path.text );
		got = got < 0 ? got : FS_MISSING;
	}
	else if ( got == 0 && strcmp( now, before ) != 0 )
	{
		leave( s, "%s was changed after the install, so it stays.", part_name[part] );
	}
	if ( got == FS_MISSING && back )
	{
		got = move( s, old.text, path.text );
	}
	if ( got >= 0 || got == FS_MISSING )
	{
		got = drop( s, part_path( part, ".new" ).text );
	}
	return got >= 0 || fail( s, "%s could not be put back: %s.", part_name[part], meaning( got ) );
}

// Only an empty file is the one that the install made.
static bool undo_usb( struct setup* s )
{
	char byte;
	int  got = load( s, USB_FILE, &byte, 1 );
	if ( got > 0 )
	{
		leave( s, USB_NAME " is not empty any more, so it stays." );
	}
	else if ( got == 0 )
	{
		got = drop( s, USB_FILE );
	}
	return got >= 0 || got == FS_MISSING || fail( s, USB_FILE " could not be removed: %s.", meaning( got ) );
}

bool setup_undo( struct setup* s, bool even_if_changed )
{
	s->why[0] = s->kept[0] = 0;
	setup_look( s );
	struct record* r = &s->last;
	if ( s->phase == PHASE_NONE || s->phase == PHASE_UNKNOWN )
	{
		return fail( s, "%s", s->phase == PHASE_NONE ? "There is nothing to undo." : s->refuse );
	}
	if ( s->config_state == CONFIG_UNREADABLE )
	{
		return fail( s, "config.txt could not be read. Nothing was undone." );
	}
	if ( *r->backup && s->config_state != CONFIG_BEFORE && s->before_len < 0 )
	{
		return fail( s, "The backup %s is gone or was changed. Nothing was undone.", r->backup );
	}
	if ( s->config_state == CONFIG_OTHER && !even_if_changed )
	{
		return fail( s, "config.txt was changed after the install. Nothing was undone." );
	}
	if ( r->ready && !r->undo && !mark( s, "undo" ) )
	{
		return false;
	}
	if ( *r->backup && s->before_len >= 0 )
	{
		tell( s, "Put back", "config.txt" );
		if ( s->config_state == CONFIG_OTHER )
		{
			for ( int i = 0; i < 100; i++ )
			{
				snprintf( s->kept, sizeof( s->kept ), i ? "config-changed-%.20s-%d.txt" : "config-changed-%.20s.txt", s->stamp, i );
				if ( !exists( s, backup_path( s->kept ).text ) )
				{
					break;
				}
			}
			if ( !write_new( s, backup_path( s->kept ).text, s->config, s->config_len ) )
			{
				return false;
			}
		}
		if ( ( s->config_state != CONFIG_BEFORE || s->config_len != s->before_len ) && !put_config( s, s->before, s->before_len ) )
		{
			return false;
		}
	}
	if ( r->usb )
	{
		tell( s, "Remove", USB_NAME );
		if ( !undo_usb( s ) )
		{
			return false;
		}
	}
	for ( int i = 0; i < PARTS; i++ )
	{
		if ( *r->file[i].hash )
		{
			tell( s, *r->file[i].before ? "Put back" : "Remove", part_name[i] );
		}
		if ( !undo_part( s, i ) )
		{
			return false;
		}
	}
	int got = drop( s, record_path( r->number ).text );
	if ( got < 0 )
	{
		return fail( s, "%s could not be removed: %s.", record_path( r->number ).text, meaning( got ) );
	}
	return true;
}
