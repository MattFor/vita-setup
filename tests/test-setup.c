// The installer against a simulated console: every call cut, failed or out of space, then finished and undone.
#include "../src/sha256.h"
#include "pins.h"
#include "simfs.h"

#include <stdio.h>
#include <taihen/parser.h>

#define CHECK( what )                                                                             \
	do                                                                                            \
	{                                                                                             \
		if ( !( what ) )                                                                          \
		{                                                                                         \
			fprintf( stderr, "%s:%d: %s [%s; why: %s]\n", __FILE__, __LINE__, #what, at, s.why ); \
			exit( 1 );                                                                            \
		}                                                                                         \
	} while ( 0 )

#define CONFIG "ur0:tai/config.txt"
#define BACKUP "ur0:tai/config-2026-12-27-023405.txt"

static struct setup s;
static char         at[200] = "start";
static int          cuts, nested, failures;

static const char usual[] =
		"# plugins\n\n*KERNEL\n# storage first\nur0:tai/storagemgr.skprx\n\n*main\nur0:tai/henkaku.suprx\n*NPXS10015\nur0:tai/henkaku.suprx\n";
static const char windows[] = "*KERNEL\r\nur0:tai/storagemgr.skprx\r\n*main\r\nur0:tai/henkaku.suprx";
static const char with_old[] =
		"*KERNEL\nur0:tai/vitacompanion_kernel.skprx\nur0:tai/storagemgr.skprx\n*main\nur0:tai/henkaku.suprx\nur0:tai/vitacompanion.suprx\n";
static const char only_user[] = "*KERNEL\nur0:tai/storagemgr.skprx\n*main\nur0:tai/vitacompanion.suprx\nur0:tai/henkaku.suprx\n";

static void console( struct sim* sim, const char* config )
{
	sim_clear( sim );
	sim->space = 1 << 28;
	sim_text( sim, "app0:plugins/vitacompanion_kernel.skprx", "new kernel\n" );
	sim_text( sim, "app0:plugins/vitacompanion.suprx", "new user\n" );
	sim_text( sim, "app0:plugins/vitastream.skprx", "new stream\n" );
	sim_text( sim, CONFIG, config );
	sim_text( sim, "ur0:tai/boot_config.txt", "boot" );
	sim_text( sim, "ur0:tai/taihen.skprx", "taihen" );
	sim_text( sim, "ur0:tai/henkaku.suprx", "henkaku" );
	sim_text( sim, "ur0:tai/storagemgr.skprx", "storage" );
	sim_text( sim, "ux0:tai/other.suprx", "other" );
	sim_text( sim, "vs0:vsh/shell/shell.self", "shell" );
}

static void start( struct sim* sim )
{
	static struct fs fs;
	fs           = sim_fs( sim );
	sim->dead    = false;
	sim->changes = sim->cut_at = sim->fail_at = sim->reads = sim->fail_read = 0;
	s.fs                                                                    = &fs;
	strcpy( s.stamp, "2026-12-27-023405" );
	setup_look( &s );
}

static bool is( struct sim* sim, const char* path, const char* text )
{
	struct sim_file* file = sim_find( sim, path );
	return file && file->len == strlen( text ) && memcmp( file->data, text, file->len ) == 0;
}

// Both consoles hold the same files. The backups of config.txt may be on one of them only, and a record may hold what a
// cut mark left.
static bool equal( struct sim* a, struct sim* b )
{
	for ( int side = 0; side < 2; side++ )
	{
		struct sim *one = side ? b : a, *two = side ? a : b;
		for ( int i = 0; i < SIM_FILES; i++ )
		{
			struct sim_file *file = &one->file[i], *twin = sim_find( two, file->path );
			bool             same = twin && ( strstr( file->path, "/vita-setup-" ) || ( twin->len == file->len && memcmp( twin->data, file->data, file->len ) == 0 ) );
			if ( file->path[0] && !same && strncmp( file->path, "ur0:tai/config-", 15 ) != 0 )
			{
				return false;
			}
		}
	}
	return true;
}

struct list
{
	char        text[4096];
	struct sim* sim;
};

static void on_path( const char* path, void* param )
{
	struct list* list = param;
	strcat( list->text, path );
	strcat( list->text, "\n" );
}

// What taiHEN itself loads from this text, by its own parser. The kernel gives it zeroed pages, so the text ends.
static void loads( struct sim_file* file, const char* title, struct list* list )
{
	list->text[0] = 0;
	taihen_config_parse( file->data, title, on_path, list );
}

// The console starts: config.txt is there, and taiHEN loads every plugin of the old file, in its order. More lines are
// those of the new file, or the start of one, which names no file.
static void check_start( struct sim* sim, const char* old, struct sim* first )
{
	static const char* const titles[] = { "KERNEL", "main", "NPXS10015" };
	static struct list       was, now;
	struct sim_file          text = { .data = ( char* )old }, *config = sim_find( sim, CONFIG );
	CHECK( config );
	for ( int i = 0; i < 3; i++ )
	{
		loads( &text, titles[i], &was );
		loads( config, titles[i], &now );
		CHECK( strncmp( was.text, now.text, strlen( was.text ) ) == 0 );
		for ( char* line = strtok( now.text + strlen( was.text ), "\n" ); line; line = strtok( NULL, "\n" ) )
		{
			bool ours = strcmp( line, i ? FILE_USER : FILE_KERNEL ) == 0 || ( !i && strcmp( line, FILE_STREAM ) == 0 );
			CHECK( ours || ( strncmp( line, FILE_KERNEL, strlen( line ) ) == 0 && !sim_find( sim, line ) ) || ( strncmp( line, FILE_STREAM, strlen( line ) ) == 0 && !sim_find( sim, line ) ) );
		}
	}
	// The old text is complete in one place at least.
	bool whole = is( sim, CONFIG, old );
	for ( int i = 0; i < SIM_FILES; i++ )
	{
		whole |= strncmp( sim->file[i].path, "ur0:tai/config-", 15 ) == 0 && is( sim, sim->file[i].path, old );
	}
	CHECK( whole );
	// Nobody else's file changed. An older plugin of ours may have its other name.
	for ( int i = 0; i < SIM_FILES; i++ )
	{
		struct sim_file *file = &first->file[i], *twin = sim_find( sim, file->path );
		if ( file->path[0] && strcmp( file->path, CONFIG ) != 0 && !strstr( file->path, "ur0:tai/vita" ) )
		{
			CHECK( twin && twin->len == file->len && memcmp( twin->data, file->data, file->len ) == 0 );
		}
	}
}

struct story
{
	const char* name;
	const char* config;
	bool        stream;
	const char* files[3]; // what lies in ur0:tai before
	const char* added;    // what the new config.txt has at its end
	bool        second;   // VitaCompanion is there from an earlier install by this app
};

static const struct story stories[] = {
	{ "fresh", usual, false, { 0 }, "*KERNEL\n" FILE_KERNEL "\n*main\n" FILE_USER "\n", false },
	{ "fresh, with vitastream", usual, true, { 0 }, "*KERNEL\n" FILE_KERNEL "\n" FILE_STREAM "\n*main\n" FILE_USER "\n", false },
	{ "CRLF, no end of line", windows, true, { 0 }, "\r\n*KERNEL\r\n" FILE_KERNEL "\r\n" FILE_STREAM "\r\n*main\r\n" FILE_USER "\r\n", false },
	{ "older files", with_old, false, { "old kernel\n", "old user\n" }, "", false },
	{ "older files, with vitastream", with_old, true, { "old kernel\n", "old user\n", "old stream\n" }, "*KERNEL\n" FILE_STREAM "\n", false },
	{ "older version without its kernel plugin", only_user, false, { 0, "old user\n" }, "*KERNEL\n" FILE_KERNEL "\n", false },
	{ "vitastream after VitaCompanion", usual, true, { 0 }, "*KERNEL\n" FILE_KERNEL "\n*main\n" FILE_USER "\n*KERNEL\n" FILE_STREAM "\n", true },
};

static void begin( const struct story* story, struct sim* sim )
{
	console( sim, story->config );
	for ( int i = 0; i < 3; i++ )
	{
		if ( story->files[i] )
		{
			static const char* const paths[] = { FILE_KERNEL, FILE_USER, FILE_STREAM };
			sim_text( sim, paths[i], story->files[i] );
		}
	}
	if ( story->second )
	{
		start( sim );
		setup_plan( &s, false );
		CHECK( setup_install( &s ) );
	}
}

static bool install( struct sim* sim, bool stream )
{
	( void )sim;
	setup_plan( &s, stream );
	CHECK( !*s.refuse && !*s.blocked );
	return setup_install( &s );
}

enum act
{
	INSTALL,
	FINISH,
	UNDO,
};

static bool act( struct sim* sim, enum act what, bool stream )
{
	return what == INSTALL ? install( sim, stream ) : what == FINISH ? setup_finish( &s )
	                                                                 : setup_undo( &s, false );
}

// From a console that lost its power: the app finishes the install, or undoes it.
static void recover( struct sim* sim, struct sim* first, struct sim* done, struct sim* spare )
{
	for ( int way = 0; way < 2; way++ )
	{
		sim_copy( spare, sim );
		start( spare );
		if ( s.phase == PHASE_NONE || ( s.phase == PHASE_DONE && equal( spare, done ) ) || equal( spare, first ) )
		{
			CHECK( equal( spare, first ) || equal( spare, done ) );
			continue;
		}
		CHECK( !s.config_changed );
		if ( s.phase == PHASE_CUT && way == 0 )
		{
			CHECK( s.can_finish );
			CHECK( setup_finish( &s ) );
			CHECK( equal( spare, done ) );
		}
		else
		{
			CHECK( setup_undo( &s, false ) );
			CHECK( equal( spare, first ) );
		}
	}
}

static void cut_everywhere( const struct story* story, struct sim* from, enum act what, struct sim* first, struct sim* done, const char* old, int depth )
{
	static struct sim sims[2][2];
	struct sim *      sim = &sims[depth][0], *spare = &sims[depth][1];
	char              outer[200];
	strcpy( outer, at );
	for ( int step = 1;; step++ )
	{
		for ( int cut = 0; cut < CUTS; cut++ )
		{
			sim_copy( sim, from );
			start( sim );
			sim->cut_at = step;
			sim->cut    = cut;
			snprintf( at, sizeof( at ), "%.120s; act %d, cut %d at step %d", outer, what, cut, step );
			bool whole = act( sim, what, story->stream );
			if ( !sim->dead )
			{
				CHECK( whole );
				strcpy( at, outer );
				return;
			}
			CHECK( !whole );
			depth ? nested++ : cuts++;
			sim->dead = false;
			check_start( sim, old, first );
			if ( cut <= CUT_AFTER && !depth )
			{
				// Between two calls config.txt is the old or the new file, byte for byte.
				CHECK( is( sim, CONFIG, old ) || is( sim, CONFIG, sim_find( done, CONFIG )->data ) );
			}
			recover( sim, first, done, spare );
			if ( !depth )
			{
				// The power goes again while the app repairs the first cut.
				static struct sim again;
				sim_copy( &again, sim );
				start( &again );
				enum phase phase = s.phase;
				if ( phase == PHASE_CUT )
				{
					cut_everywhere( story, &again, FINISH, first, done, old, 1 );
				}
				if ( phase != PHASE_NONE && !( phase == PHASE_DONE && equal( &again, first ) ) )
				{
					cut_everywhere( story, &again, UNDO, first, done, old, 1 );
				}
			}
		}
	}
}

static void fail_everywhere( const struct story* story, struct sim* from, enum act what, struct sim* first, struct sim* done, const char* old )
{
	static struct sim sim, spare;
	char              outer[200];
	strcpy( outer, at );
	for ( int kind = 0; kind < 2; kind++ )
	{
		for ( int step = 1;; step++ )
		{
			sim_copy( &sim, from );
			start( &sim );
			sim.reads                                 = 0;
			*( kind ? &sim.fail_read : &sim.fail_at ) = step;
			snprintf( at, sizeof( at ), "%.120s; act %d, %s %d fails", outer, what, kind ? "read" : "change", step );
			s.why[0] = 0;
			setup_plan( &s, story->stream );
			bool whole = what == UNDO ? setup_undo( &s, false ) : !*s.blocked && setup_install( &s );
			if ( ( kind ? sim.reads : sim.changes ) < step )
			{
				CHECK( whole );
				break;
			}
			failures++;
			CHECK( whole || *s.why || *s.blocked );
			sim.fail_at = sim.fail_read = 0;
			check_start( &sim, old, first );
			if ( whole )
			{
				CHECK( equal( &sim, what == UNDO ? first : done ) || is( &sim, CONFIG, sim_find( what == UNDO ? first : done, CONFIG )->data ) );
			}
			recover( &sim, first, done, &spare );
		}
	}
	strcpy( at, outer );
}

static void run_out_of_space( const struct story* story, struct sim* first, struct sim* done, const char* old )
{
	static struct sim sim, spare;
	int64_t           used = first->space - done->space + 400;
	for ( int64_t space = 0; space < used; space++ )
	{
		snprintf( at, sizeof( at ), "%s: %d bytes free", story->name, ( int )space );
		sim_copy( &sim, first );
		start( &sim );
		sim.space = space;
		s.space = sim.shown = 1 << 28;
		bool whole          = install( &sim, story->stream );
		failures += !whole;
		CHECK( whole || strstr( s.why, "no space is left" ) || strstr( s.why, "could not be written" ) );
		check_start( &sim, old, first );
		sim.space = 1 << 28;
		recover( &sim, first, done, &spare );
	}
}

static void tell_story( const struct story* story )
{
	static struct sim first, done, undone, sim;
	char              want[2048];
	snprintf( at, sizeof( at ), "%s", story->name );
	begin( story, &first );
	char old[2048];
	snprintf( old, sizeof( old ), "%s", sim_find( &first, CONFIG )->data );

	sim_copy( &done, &first );
	start( &done );
	CHECK( install( &done, story->stream ) );
	snprintf( want, sizeof( want ), "%s%s", story->config, story->added );
	CHECK( is( &done, CONFIG, want ) );
	CHECK( is( &done, FILE_KERNEL, "new kernel\n" ) && is( &done, FILE_USER, "new user\n" ) );
	CHECK( !story->stream || is( &done, FILE_STREAM, "new stream\n" ) );
	check_start( &done, old, &first );

	// A second install changes nothing.
	sim_copy( &sim, &done );
	start( &sim );
	CHECK( s.phase == PHASE_DONE && !s.config_changed );
	setup_plan( &s, story->stream );
	CHECK( s.changes == 0 && s.next_len == s.config_len && sim.changes == 0 );

	sim_copy( &undone, &done );
	start( &undone );
	CHECK( setup_undo( &s, false ) );
	CHECK( equal( &undone, &first ) && is( &undone, CONFIG, old ) );
	CHECK( !*s.why );

	// A console that does not shorten files keeps empty lines, and the app knows them.
	sim_copy( &sim, &done );
	sim.no_resize = true;
	start( &sim );
	CHECK( setup_undo( &s, false ) );
	check_start( &sim, old, &first );
	start( &sim );
	setup_plan( &s, story->stream );
	CHECK( !*s.refuse && !*s.blocked && s.changes );

	cut_everywhere( story, &first, INSTALL, &first, &done, old, 0 );
	cut_everywhere( story, &done, UNDO, &first, &done, old, 0 );
	fail_everywhere( story, &first, INSTALL, &first, &done, old );
	fail_everywhere( story, &done, UNDO, &first, &done, old );
	run_out_of_space( story, &first, &done, old );
	sim_clear( &first );
	sim_clear( &done );
	sim_clear( &undone );
	sim_clear( &sim );
}

// Somebody adds a plugin after the install, then wants the old file back.
static void changed_config( void )
{
	static struct sim first, done, sim;
	strcpy( at, "changed config" );
	console( &first, usual );
	sim_copy( &done, &first );
	start( &done );
	CHECK( install( &done, false ) );
	char theirs[2048];
	snprintf( theirs, sizeof( theirs ), "*KERNEL\nur0:tai/early.skprx\n%s*main\nur0:tai/later.suprx\n", sim_find( &done, CONFIG )->data );
	sim_text( &done, CONFIG, theirs );
	sim_text( &done, FILE_USER, "their own build" );

	sim_copy( &sim, &done );
	start( &sim );
	CHECK( s.phase == PHASE_DONE && s.config_changed );
	CHECK( !setup_undo( &s, false ) && equal( &sim, &done ) );
	CHECK( setup_undo( &s, true ) );
	CHECK( is( &sim, CONFIG, usual ) && *s.kept );
	CHECK( is( &sim, FILE_USER, "their own build" ) && strstr( s.why, "it stays" ) );
	char kept[96];
	snprintf( kept, sizeof( kept ), "ur0:tai/%s", s.kept );
	CHECK( is( &sim, kept, theirs ) );
	CHECK( !sim_find( &sim, FILE_KERNEL ) && !sim_find( &sim, "ur0:tai/vita-setup-1.txt" ) );

	for ( int step = 1;; step++ )
	{
		for ( int cut = 0; cut < CUTS; cut++ )
		{
			snprintf( at, sizeof( at ), "changed config, cut %d at step %d", cut, step );
			sim_copy( &sim, &done );
			start( &sim );
			sim.cut_at = step;
			sim.cut    = cut;
			bool whole = setup_undo( &s, true );
			if ( !sim.dead )
			{
				CHECK( whole );
				goto end;
			}
			cuts++;
			// Their file and the one of before are both complete somewhere, and between two calls config.txt is one of them.
			sim.dead             = false;
			struct sim_file* now = sim_find( &sim, CONFIG );
			uint32_t         len = now->len;
			while ( len > strlen( usual ) && now->data[len - 1] == '\n' && now->data[len - 2] == '\n' )
			{
				len--;
			}
			len -= len == strlen( usual ) + 1;
			bool old = strncmp( now->data, usual, len ) == 0 && len == strlen( usual );
			CHECK( cut > CUT_AFTER || is( &sim, CONFIG, theirs ) || old );
			CHECK( is( &sim, BACKUP, usual ) );
			CHECK( is( &sim, CONFIG, theirs ) || is( &sim, kept, theirs ) );
			start( &sim );
			if ( s.phase != PHASE_NONE )
			{
				CHECK( setup_undo( &s, true ) );
			}
			CHECK( is( &sim, CONFIG, usual ) && !sim_find( &sim, FILE_KERNEL ) );
		}
	}
end:
	sim_clear( &first );
	sim_clear( &done );
	sim_clear( &sim );
}

struct refusal
{
	const char* config;
	const char *path, *text; // one more file
	bool        stream;
	const char* says;
};

static void signed_record( char* out, int room, const char* text )
{
	struct sha256 sha;
	char          hash[65];
	sha256_start( &sha );
	sha256_add( &sha, text, strlen( text ) );
	sha256_hex( &sha, hash );
	snprintf( out, room, "%sready %s\n", text, hash );
}

static void refusals( void )
{
	static struct sim sim, before;
	char              long_line[400] = "*KERNEL\nur0:tai/";
	memset( long_line + strlen( long_line ), 'x', 300 );
	// Records with a right checksum that name other files.
	char other_name[200], other_backup[300];
	signed_record( other_name, sizeof( other_name ), "vita-setup 1\nline boot_config.txt\n" );
	signed_record( other_backup, sizeof( other_backup ), "vita-setup 1\nbackup config-1/../boot_config.txt 0 0\n" );
	const struct refusal list[] = {
		{ usual, "ux0:tai/config.txt", "*main\n", false, "taiHEN reads ux0:tai/config.txt" },
		{ "", NULL, NULL, false, "it has no section" },
		{ "\xEF\xBB\xBF*KERNEL\nur0:tai/a.skprx\n", NULL, NULL, false, "byte order mark" },
		{ long_line, NULL, NULL, false, "256 bytes or more (line 2)" },
		{ "*KERNEL\nur0:tai/a.skprx\n*!main\nur0:tai/henkaku.suprx\n", NULL, NULL, false, "*!" },
		{ "*KERNEL\nur0:tai/a.skprx\n*!ALL\nur0:tai/henkaku.suprx\n", NULL, NULL, false, "*!" },
		{ usual, FILE_USER, "a build of their own", false, "is not a version that this app knows" },
		{ "*KERNEL\n*main\nux0:tai/vitacompanion.suprx\n", NULL, NULL, false, "Line 3 of config.txt names ux0:tai/vitacompanion.suprx, and there is no such file" },
		{ "*KERNEL\n*main\nux0:tai/vitacompanion.suprx\n", "ux0:tai/vitacompanion.suprx", "old user\n", false, "ux0:tai/vitacompanion.suprx is not a version" },
		{ "*KERNEL\nur0:tai/vitacompanion.suprx\n*main\n", NULL, NULL, false, "Line 2 of config.txt has vitacompanion.suprx in a section" },
		{ "*KERNEL\nur0:tai/udcd_uvc_oled_off.skprx\n*main\n", NULL, NULL, true, "Line 2 of config.txt loads ur0:tai/udcd_uvc_oled_off.skprx" },
		{ "*KERNEL\nur0:tai/vitastream_diagnostic.skprx\n*main\n", NULL, NULL, true, "never run together" },
		{ usual, FILE_KERNEL ".new", "?", false, "is in the way" },
		{ usual, "ur0:tai/vita-setup-1.txt", "a letter\n", false, "is not from this app" },
		{ usual, "ur0:tai/vita-setup-1.txt", other_name, false, "is not from this app" },
		{ usual, "ur0:tai/vita-setup-1.txt", other_backup, false, "is not from this app" },
	};
	for ( unsigned i = 0; i < sizeof( list ) / sizeof( *list ); i++ )
	{
		snprintf( at, sizeof( at ), "refusal %u", i );
		console( &sim, list[i].config );
		if ( list[i].path )
		{
			sim_text( &sim, list[i].path, list[i].text );
		}
		sim_copy( &before, &sim );
		start( &sim );
		setup_plan( &s, list[i].stream );
		CHECK( strstr( *s.refuse ? s.refuse : s.blocked, list[i].says ) );
		CHECK( !setup_install( &s ) && equal( &sim, &before ) );
	}

	strcpy( at, "no config.txt" );
	console( &sim, usual );
	sim_remove( &sim, CONFIG );
	start( &sim );
	setup_plan( &s, false );
	CHECK( strstr( s.refuse, "There is no ur0:tai/config.txt" ) && !setup_install( &s ) && !sim_find( &sim, CONFIG ) );

	strcpy( at, "no space" );
	console( &sim, usual );
	sim.space = 500000;
	start( &sim );
	setup_plan( &s, false );
	CHECK( strstr( s.blocked, "488 KB free" ) && !setup_install( &s ) );

	strcpy( at, "changed while the app ran" );
	console( &sim, usual );
	start( &sim );
	setup_plan( &s, false );
	sim_text( &sim, CONFIG, windows );
	sim_copy( &before, &sim );
	CHECK( !setup_install( &s ) && strstr( s.why, "changed while the app ran" ) && equal( &sim, &before ) );

	strcpy( at, "udcd_uvc without vitastream" );
	console( &sim, "*KERNEL\nur0:tai/udcd_uvc.skprx\n*main\nur0:tai/henkaku.suprx\n" );
	start( &sim );
	CHECK( s.facts.rival_line == 2 && install( &sim, false ) );

	strcpy( at, "a line behind #, and a current file elsewhere" );
	console( &sim, "*KERNEL\n# ur0:tai/vitacompanion_kernel.skprx\n*main\nux0:data/vitacompanion.suprx\n" );
	sim_text( &sim, "ux0:data/vitacompanion.suprx", "new user\n" );
	start( &sim );
	CHECK( s.facts.part[COMPANION_KERNEL].off_line == 2 && s.part[COMPANION_USER].state == PART_CURRENT );
	CHECK( install( &sim, false ) );
	CHECK( is( &sim, CONFIG, "*KERNEL\n# ur0:tai/vitacompanion_kernel.skprx\n*main\nux0:data/vitacompanion.suprx\n*KERNEL\n" FILE_KERNEL "\n" ) );
	CHECK( !sim_find( &sim, FILE_USER ) );

	strcpy( at, "backup gone" );
	console( &sim, usual );
	start( &sim );
	CHECK( install( &sim, false ) );
	sim_remove( &sim, BACKUP );
	sim_copy( &before, &sim );
	start( &sim );
	CHECK( !setup_undo( &s, true ) && strstr( s.why, "is gone" ) && equal( &sim, &before ) );

	strcpy( at, "two installs in one second" );
	console( &sim, usual );
	sim_text( &sim, BACKUP, "not ours" );
	start( &sim );
	CHECK( install( &sim, false ) );
	CHECK( is( &sim, BACKUP, "not ours" ) && is( &sim, "ur0:tai/config-2026-12-27-023405-1.txt", usual ) );
	sim_clear( &sim );
	sim_clear( &before );
}

// With the number of a console, or `rest`: only that part.
int main( int argc, char** argv )
{
	int         count = sizeof( stories ) / sizeof( *stories );
	const char* only  = argc > 1 ? argv[1] : "";
	for ( int i = 0; i < count; i++ )
	{
		if ( !*only || ( *only != 'r' && atoi( only ) == i ) )
		{
			tell_story( &stories[i] );
		}
	}
	if ( !*only || *only == 'r' )
	{
		changed_config();
		refusals();
	}
	printf( "setup %s: %d cuts, %d second cuts during the repair, %d failed calls: all right\n", *only == 'r' || !*only ? only : stories[atoi( only ) % count].name, cuts, nested, failures );
}
