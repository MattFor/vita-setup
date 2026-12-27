// The installer against a simulated console: every call cut, failed or out of space, then finished and undone.
#include "../src/sha256.h"
#include "pins.h"
#include "simfs.h"

#include <stdio.h>
#include <taihen/parser.h>
#include <time.h>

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
static int          cuts, nested, failures, harms;

static const char usual[] =
		"# plugins\n\n*KERNEL\n# storage first\nur0:tai/storagemgr.skprx\n\n*main\nur0:tai/henkaku.suprx\n*NPXS10015\nur0:tai/henkaku.suprx\n";
static const char windows[] = "*KERNEL\r\nur0:tai/storagemgr.skprx\r\n*main\r\nur0:tai/henkaku.suprx";
static const char with_old[] =
		"*KERNEL\nur0:tai/vitacompanion_kernel.skprx\nur0:tai/storagemgr.skprx\n*main\nur0:tai/henkaku.suprx\nur0:tai/vitacompanion.suprx\n";
// The record of the build before 1.0.0 that did not make the empty file: byte for byte what it wrote for `usual`.
static const char old_record[] =
		"vita-setup 1\n"
		"backup config-2026-12-27-023405.txt ec3d7db32d8fe1766bf3bc7d422f69a26ff95d93d949e17a31326d4baf1047e9 61f345b0260c1cefc1eb5e66af6d23b0276943eaefcbb8e0cce820609b66ad85\n"
		"line vitacompanion_kernel.skprx\n"
		"file vitacompanion_kernel.skprx a90506193da297a2a195dea1f604f9f5f384d537256ab5e1f735a701cbb477bf \n"
		"line vitacompanion.suprx\n"
		"file vitacompanion.suprx 4941c71a90f9b187b20608dbcbbfb039b2bbf42b6082c89741909c99ed0ec03f \n"
		"line vitastream.skprx\n"
		"file vitastream.skprx 62d85380575737e8c0acbbcb8069a259ef8c8ad240a9961646ce0383e5a82a0e \n"
		"ready 522ac04883a7e4d89b5bba72cb937e17b5159c99e10c36f19c8656eefb457a3b\n"
		"\ndone\n";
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
	sim->changes = sim->cut_at = sim->fail_at = sim->reads = sim->fail_read = sim->syncs = sim->fail_sync = 0;
	s.fs                                                                                                  = &fs;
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
	struct sim_file *usb = sim_find( first, FILE_USB ), *twin = sim_find( sim, FILE_USB );
	CHECK( usb ? twin && is( sim, FILE_USB, usb->data ) : !twin || !twin->len );
}

struct story
{
	const char* name;
	const char* config;
	bool        stream;
	const char* files[3]; // what lies in ur0:tai before
	const char* added;    // what the new config.txt has at its end
	bool        second;   // VitaCompanion is there from an earlier install by this app
	const char* usb;      // what the file for the cable holds before, or NULL when it is not there
	bool        old;      // all is there from an install by the build that did not make that file
};

static const struct story stories[] = {
	{ "fresh", usual, false, { 0 }, "*KERNEL\n" FILE_KERNEL "\n*main\n" FILE_USER "\n", .second = false },
	{ "fresh, with vitastream", usual, true, { 0 }, "*KERNEL\n" FILE_KERNEL "\n" FILE_STREAM "\n*main\n" FILE_USER "\n", .second = false },
	{ "CRLF, no end of line", windows, true, { 0 }, "\r\n*KERNEL\r\n" FILE_KERNEL "\r\n" FILE_STREAM "\r\n*main\r\n" FILE_USER "\r\n", .second = false },
	{ "older files", with_old, false, { "old kernel\n", "old user\n" }, "", .second = false },
	{ "older files, with vitastream", with_old, true, { "old kernel\n", "old user\n", "old stream\n" }, "*KERNEL\n" FILE_STREAM "\n", .second = false },
	{ "older version without its kernel plugin", only_user, false, { 0, "old user\n" }, "*KERNEL\n" FILE_KERNEL "\n", .second = false },
	{ "vitastream after VitaCompanion", usual, true, { 0 }, "*KERNEL\n" FILE_KERNEL "\n*main\n" FILE_USER "\n*KERNEL\n" FILE_STREAM "\n", .second = true },
	{ "only the file for the cable, after an old build", usual, true, { 0 }, "*KERNEL\n" FILE_KERNEL "\n" FILE_STREAM "\n*main\n" FILE_USER "\n", .old = true },
	{ "vitastream after VitaCompanion, the empty file is there", usual, true, { 0 }, "*KERNEL\n" FILE_KERNEL "\n*main\n" FILE_USER "\n*KERNEL\n" FILE_STREAM "\n", .second = true, .usb = "" },
};

// The console as the build that did not make the file for the cable left it.
static void old_console( struct sim* sim )
{
	console( sim, usual );
	sim_text( sim, FILE_USB, "" );
	start( sim );
	setup_plan( &s, true );
	CHECK( setup_install( &s ) && is( sim, "ur0:tai/vita-setup-1.txt", old_record ) );
	sim_remove( sim, FILE_USB );
}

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
	if ( story->old )
	{
		old_console( sim );
	}
	if ( story->usb )
	{
		sim_text( sim, FILE_USB, story->usb );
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
		// An install that calls itself done has done everything.
		CHECK( s.config_state <= CONFIG_NEW && !s.danger && s.phase != PHASE_DONE );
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
			if ( what != UNDO && !sim_find( first, FILE_USB ) && sim_find( sim, FILE_USB ) )
			{
				// VitaCompanion never gets the cable before vitastream is there to share it.
				CHECK( is( sim, CONFIG, sim_find( done, CONFIG )->data ) && is( sim, FILE_STREAM, "new stream\n" ) );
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
	static const char* const kinds[] = { "change", "read", "sync" };
	for ( int kind = 0; kind < 3; kind++ )
	{
		for ( int step = 1;; step++ )
		{
			sim_copy( &sim, from );
			start( &sim );
			sim.reads = sim.syncs                                 = 0;
			*( kind == 2 ? &sim.fail_sync : kind ? &sim.fail_read
			                                     : &sim.fail_at ) = step;
			snprintf( at, sizeof( at ), "%.120s; act %d, %s %d fails", outer, what, kinds[kind], step );
			s.why[0] = 0;
			setup_plan( &s, story->stream );
			bool whole = what == UNDO ? setup_undo( &s, false ) : !*s.blocked && setup_install( &s );
			if ( ( kind == 2 ? sim.syncs : kind ? sim.reads
			                                    : sim.changes ) < step )
			{
				CHECK( whole );
				break;
			}
			failures++;
			CHECK( whole || *s.why || *s.blocked );
			// The first sync is a try. A later one that fails is a failed step.
			CHECK( kind < 2 || whole == ( step == 1 ) );
			sim.fail_at = sim.fail_read = sim.fail_sync = 0;
			check_start( &sim, old, first );
			if ( whole )
			{
				CHECK( equal( &sim, what == UNDO ? first : done ) || is( &sim, CONFIG, sim_find( what == UNDO ? first : done, CONFIG )->data ) );
				CHECK( !sim_find( &sim, FILE_USB ) == !sim_find( what == UNDO ? first : done, FILE_USB ) );
			}
			recover( &sim, first, done, &spare );
		}
	}
	strcpy( at, outer );
}

// Whether config.txt has every byte of before, and after them only new lines, or what a cut leaves of those.
static bool sound( struct sim* sim, const char* old, const char* new )
{
	struct sim_file* file = sim_find( sim, CONFIG );
	if ( !file || sim->unreadable || file->len < strlen( old ) || memcmp( file->data, old, strlen( old ) ) != 0 )
	{
		return false;
	}
	for ( uint32_t i = strlen( old ); i < file->len; i++ )
	{
		if ( file->data[i] != '\n' && !( i < strlen( new ) && ( file->data[i] == new[i] || !file->data[i] ) ) )
		{
			return false;
		}
	}
	return true;
}

// The storage damages config.txt while the app writes it. The app has to say so, now and at its next start, and an
// undo has to bring the file back, also after a cut in the middle of that undo.
static void harm_everywhere( const struct story* story, struct sim* from, enum act what, struct sim* first, const char* old, const char* new )
{
	static struct sim sim, harmed;
	for ( enum harm harm = HARM_BYTES; harm < HARMS; harm++ )
	{
		snprintf( at, sizeof( at ), "%s: act %d, harm %d", story->name, what, harm );
		sim_copy( &harmed, from );
		start( &harmed );
		harmed.harm = harm;
		bool whole  = act( &harmed, what, story->stream );
		if ( harmed.harm )
		{
			// This story does not write config.txt.
			CHECK( whole );
			return;
		}
		CHECK( !whole && *s.why );
		harms++;
		start( &harmed );
		CHECK( s.danger && ( s.phase == PHASE_CUT || s.phase == PHASE_UNDO ) && !s.can_finish );
		CHECK( *s.last.backup && s.before_len == ( int )strlen( old ) );
		if ( harmed.unreadable )
		{
			enum phase phase = s.phase;
			CHECK( !setup_undo( &s, true ) && !setup_finish( &s ) );
			start( &harmed );
			CHECK( s.danger && s.phase == phase );
			harmed.unreadable = NULL;
		}
		for ( int step = 0;; step++ )
		{
			for ( int cut = 0; cut < CUTS; cut++ )
			{
				sim_copy( &sim, &harmed );
				start( &sim );
				sim.cut_at = step;
				sim.cut    = cut;
				whole      = setup_undo( &s, true );
				if ( !sim.dead )
				{
					CHECK( whole && equal( &sim, first ) && is( &sim, CONFIG, old ) );
					break;
				}
				nested++;
				start( &sim );
				CHECK( s.danger == !sound( &sim, old, new ) );
				CHECK( equal( &sim, first ) || setup_undo( &s, true ) );
				CHECK( equal( &sim, first ) && is( &sim, CONFIG, old ) );
			}
			if ( step && !sim.dead && sim.changes < step )
			{
				break;
			}
		}
	}
	strcpy( at, story->name );
}

static void run_out_of_space( const struct story* story, struct sim* first, struct sim* done, const char* old )
{
	static struct sim sim, spare;
	int64_t           used = first->space - done->space + 400;
	bool              full = false;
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
		full |= !whole && strstr( s.why, FILE_USB " could not be created: no space is left" );
		check_start( &sim, old, first );
		sim.space = 1 << 28;
		recover( &sim, first, done, &spare );
	}
	CHECK( full == ( !sim_find( first, FILE_USB ) && sim_find( done, FILE_USB ) ) );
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
	CHECK( story->stream || story->usb ? is( &done, FILE_USB, story->usb ? story->usb : "" ) : !sim_find( &done, FILE_USB ) );
	CHECK( s.last.usb == ( story->stream && !story->usb ) );
	check_start( &done, old, &first );

	// A second install changes nothing.
	sim_copy( &sim, &done );
	start( &sim );
	CHECK( s.phase == PHASE_DONE && s.config_state == ( strcmp( want, old ) ? CONFIG_NEW : CONFIG_BEFORE ) && !s.danger );
	setup_plan( &s, story->stream );
	CHECK( s.changes == 0 && !*s.note && s.next_len == s.config_len && sim.changes == 0 );
	CHECK( !setup_install( &s ) && sim.changes == 0 );

	sim_copy( &undone, &done );
	start( &undone );
	CHECK( setup_undo( &s, false ) );
	CHECK( equal( &undone, &first ) && is( &undone, CONFIG, old ) );
	CHECK( !*s.why );

	// A console that does not shorten files keeps empty lines, and the app knows them.
	for ( int way = 1; way <= 2; way++ )
	{
		sim_copy( &sim, &done );
		sim.no_resize = way;
		start( &sim );
		CHECK( setup_undo( &s, false ) );
		check_start( &sim, old, &first );
		start( &sim );
		setup_plan( &s, story->stream );
		CHECK( !*s.refuse && !*s.blocked && s.changes );
	}

	// A console on which no sync works gets the whole install and the whole undo.
	sim_copy( &sim, &first );
	sim.no_sync = true;
	start( &sim );
	CHECK( s.no_sync && install( &sim, story->stream ) && equal( &sim, &done ) );
	CHECK( setup_undo( &s, false ) && equal( &sim, &first ) && is( &sim, CONFIG, old ) );

	cut_everywhere( story, &first, INSTALL, &first, &done, old, 0 );
	cut_everywhere( story, &done, UNDO, &first, &done, old, 0 );
	fail_everywhere( story, &first, INSTALL, &first, &done, old );
	fail_everywhere( story, &done, UNDO, &first, &done, old );
	harm_everywhere( story, &first, INSTALL, &first, old, want );
	harm_everywhere( story, &done, UNDO, &first, old, want );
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
	CHECK( s.phase == PHASE_DONE && s.config_state == CONFIG_OTHER && !s.danger );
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

// An undo that finds the older plugin gone, changed or not readable.
static void older_plugin_gone( void )
{
	static struct sim first, done, sim;
	console( &first, with_old );
	sim_text( &first, FILE_KERNEL, "old kernel\n" );
	sim_text( &first, FILE_USER, "old user\n" );
	sim_copy( &done, &first );
	start( &done );
	CHECK( install( &done, false ) );
	for ( int way = 0; way < 2; way++ )
	{
		snprintf( at, sizeof( at ), "older plugin %s", way ? "changed" : "gone" );
		sim_copy( &sim, &done );
		if ( way )
		{
			sim_text( &sim, FILE_USER ".old-1", "half a file" );
		}
		else
		{
			sim_remove( &sim, FILE_USER ".old-1" );
		}
		start( &sim );
		CHECK( setup_undo( &s, false ) && strstr( s.why, "vitacompanion.suprx stays" ) );
		CHECK( is( &sim, FILE_USER, "new user\n" ) && is( &sim, FILE_KERNEL, "old kernel\n" ) );
		CHECK( !sim_find( &sim, "ur0:tai/vita-setup-1.txt" ) );
	}
	// One other byte in the record of a complete install must never look like an install that changed nothing.
	struct sim_file* record = sim_find( &done, "ur0:tai/vita-setup-1.txt" );
	for ( uint32_t i = 0; i < record->len; i++ )
	{
		snprintf( at, sizeof( at ), "byte %u of the record is another", i );
		sim_copy( &sim, &done );
		sim_find( &sim, "ur0:tai/vita-setup-1.txt" )->data[i] ^= 1;
		start( &sim );
		CHECK( i < record->len - strlen( "\n\ndone\n" ) ? s.phase == PHASE_UNKNOWN && s.danger : s.phase != PHASE_NONE && s.phase != PHASE_EMPTY );
	}
	const char* const paths[] = { FILE_USER ".old-1", FILE_USER, "ur0:tai/vita-setup-1.txt" };
	for ( int i = 0; i < 3; i++ )
	{
		snprintf( at, sizeof( at ), "%s not readable", paths[i] );
		sim_copy( &sim, &done );
		sim.unreadable = paths[i];
		start( &sim );
		CHECK( s.danger == ( i == 2 ) );
		CHECK( !setup_undo( &s, false ) && strstr( s.why, "could not be read" ) );
		CHECK( is( &sim, FILE_USER, "new user\n" ) && sim_find( &sim, "ur0:tai/vita-setup-1.txt" ) );
		sim.unreadable = NULL;
		start( &sim );
		CHECK( setup_undo( &s, false ) && equal( &sim, &first ) );
	}
	sim_clear( &first );
	sim_clear( &done );
	sim_clear( &sim );
}

// Whether the console is as before the install, and the file for the cable as `usb` says.
static bool as_before( struct sim* sim, struct sim* first, const char* usb )
{
	static struct sim want;
	sim_copy( &want, first );
	if ( usb )
	{
		sim_text( &want, FILE_USB, usb );
	}
	return equal( sim, &want ) && is( sim, CONFIG, usual );
}

// The file for the cable, when somebody else touches it.
static void cable_file( void )
{
	static struct sim first, done, sim, before;
	strcpy( at, "something is in the file before the install" );
	console( &first, usual );
	sim_copy( &sim, &first );
	sim_text( &sim, FILE_USB, "theirs" );
	start( &sim );
	CHECK( install( &sim, true ) && !s.last.usb && is( &sim, FILE_USB, "theirs" ) );
	CHECK( setup_undo( &s, false ) && !*s.why && as_before( &sim, &first, "theirs" ) );

	sim_copy( &done, &first );
	start( &done );
	CHECK( install( &done, true ) && s.last.usb && is( &done, FILE_USB, "" ) );
	// Deleted after the install, or written into: the undo leaves that, also after a cut at any step.
	for ( int way = 0; way < 2; way++ )
	{
		const char* usb = way ? "theirs" : NULL;
		sim_copy( &before, &done );
		way ? sim_text( &before, FILE_USB, usb ) : ( void )sim_remove( &before, FILE_USB );
		for ( int step = 0;; step++ )
		{
			for ( int cut = 0; cut < CUTS; cut++ )
			{
				snprintf( at, sizeof( at ), "file %s, cut %d at step %d of the undo", way ? "with text" : "deleted", cut, step );
				sim_copy( &sim, &before );
				start( &sim );
				sim.cut_at = step;
				sim.cut    = cut;
				bool whole = setup_undo( &s, false );
				if ( !sim.dead )
				{
					CHECK( whole && as_before( &sim, &first, usb ) );
					CHECK( way ? strstr( s.why, "not empty any more, so it stays" ) != NULL : !*s.why );
					break;
				}
				cuts++;
				start( &sim );
				CHECK( s.phase == PHASE_NONE || setup_undo( &s, false ) );
				CHECK( as_before( &sim, &first, usb ) );
			}
			if ( step && !sim.dead )
			{
				break;
			}
		}
	}

	strcpy( at, "the file is not readable" );
	sim_copy( &sim, &done );
	sim.unreadable = FILE_USB;
	sim_text( &sim, CONFIG, "damaged" );
	start( &sim );
	CHECK( !setup_undo( &s, true ) && strstr( s.why, FILE_USB " could not be removed" ) );
	CHECK( is( &sim, CONFIG, usual ) && sim_find( &sim, "ur0:tai/vita-setup-1.txt" ) && sim_find( &sim, FILE_USB ) );
	sim.unreadable = NULL;
	start( &sim );
	CHECK( s.phase == PHASE_UNDO && setup_undo( &s, false ) && equal( &sim, &first ) && is( &sim, CONFIG, usual ) );
	sim_copy( &sim, &first );
	sim_text( &sim, FILE_USB, "" );
	sim.unreadable = FILE_USB;
	sim_copy( &before, &sim );
	start( &sim );
	setup_plan( &s, true );
	CHECK( strstr( s.blocked, FILE_USB " could not be read" ) && !setup_install( &s ) && equal( &sim, &before ) );
	setup_plan( &s, false );
	CHECK( !*s.blocked && !s.make_usb );

	strcpy( at, "the file comes while the app runs" );
	sim_copy( &sim, &first );
	start( &sim );
	setup_plan( &s, true );
	sim_text( &sim, FILE_USB, "" );
	sim_copy( &before, &sim );
	CHECK( !setup_install( &s ) && strstr( s.why, "changed while the app ran" ) && equal( &sim, &before ) );

	strcpy( at, "the first choice never makes the file" );
	sim_copy( &sim, &done );
	sim_remove( &sim, FILE_USB );
	start( &sim );
	setup_plan( &s, false );
	CHECK( s.usb == FS_MISSING && !s.changes && !setup_install( &s ) && !sim_find( &sim, FILE_USB ) );

	strcpy( at, "a vitastream of their own" );
	sim_text( &sim, FILE_STREAM, "own build" );
	start( &sim );
	setup_plan( &s, true );
	CHECK( !s.changes && !*s.blocked && strstr( s.note, "is not a version that this app knows" ) );

	const struct
	{
		const char* text;
		bool        off;
	} settings[] = {
		{ "screen=on\nspeakers=on\nlowmemory=off\nnosleep=on\nserial=on\n", false },
		{ "", false },
		{ "#serial=off\n; serial=off\nserial=1", false },
		{ "screen=off\nserial=off\n", true },
		{ "screen=on\r\n Serial = OFF ; no port\r\n", true },
		{ "\xEF\xBB\xBFserial=0", true },
	};
	for ( unsigned i = 0; i < sizeof( settings ) / sizeof( *settings ); i++ )
	{
		for ( int there = 0; there < 2; there++ )
		{
			snprintf( at, sizeof( at ), "settings %u of vitastream, plugins %s", i, there ? "there" : "not there" );
			sim_copy( &sim, there ? &done : &first );
			if ( there )
			{
				sim_remove( &sim, FILE_USB );
			}
			sim_text( &sim, STREAM_SETTINGS, settings[i].text );
			sim_copy( &before, &sim );
			start( &sim );
			setup_plan( &s, true );
			CHECK( s.make_usb && settings[i].off == ( strstr( s.blocked, "has serial=off" ) != NULL ) && settings[i].off == ( *s.blocked != 0 ) );
			CHECK( setup_install( &s ) == !settings[i].off );
			CHECK( settings[i].off ? equal( &sim, &before ) : is( &sim, FILE_USB, "" ) && is( &sim, STREAM_SETTINGS, settings[i].text ) );
		}
	}
	strcpy( at, "serial=off, and all is there" );
	sim_copy( &sim, &done );
	sim_text( &sim, STREAM_SETTINGS, "serial=off" );
	start( &sim );
	setup_plan( &s, true );
	CHECK( !s.changes && !*s.blocked );
	sim_clear( &first );
	sim_clear( &done );
	sim_clear( &sim );
	sim_clear( &before );
}

// The build that did not make the file for the cable: its complete and its cut installs.
static void old_build( void )
{
	static struct sim first, done, sim, spare;
	strcpy( at, "old build" );
	console( &first, usual );
	old_console( &done );
	sim_copy( &sim, &done );
	start( &sim );
	CHECK( s.phase == PHASE_DONE && s.config_state == CONFIG_NEW && !s.danger && !s.last.usb && s.usb == FS_MISSING );
	CHECK( setup_undo( &s, false ) && !*s.why && as_before( &sim, &first, NULL ) );
	cut_everywhere( &stories[1], &done, UNDO, &first, &done, usual, 0 );
	fail_everywhere( &stories[1], &done, UNDO, &first, &done, usual );

	// The file alone, then an undo of each install.
	sim_copy( &sim, &done );
	start( &sim );
	setup_plan( &s, true );
	sim.fail_sync = sim.syncs + 2;
	CHECK( !setup_install( &s ) && strstr( s.why, FILE_USB " could not be created" ) );
	start( &sim );
	CHECK( s.phase == PHASE_CUT && setup_undo( &s, false ) && equal( &sim, &done ) );
	setup_look( &s );
	setup_plan( &s, true );
	CHECK( s.make_usb && s.changes == 1 && setup_install( &s ) );
	CHECK( s.last.number == 2 && !*s.last.backup && is( &sim, FILE_USB, "" ) );
	CHECK( is( &sim, "ur0:tai/vita-setup-1.txt", old_record ) && is( &sim, CONFIG, sim_find( &done, CONFIG )->data ) );
	CHECK( setup_undo( &s, false ) && equal( &sim, &done ) && is( &sim, "ur0:tai/vita-setup-1.txt", old_record ) );
	CHECK( setup_undo( &s, false ) && as_before( &sim, &first, NULL ) );

	// With the file there, the install writes what the old build wrote, so each cut leaves what a cut left then.
	for ( int step = 1;; step++ )
	{
		for ( int cut = 0; cut < CUTS; cut++ )
		{
			snprintf( at, sizeof( at ), "old build, cut %d at step %d", cut, step );
			sim_copy( &sim, &first );
			sim_text( &sim, FILE_USB, "" );
			start( &sim );
			sim.cut_at = step;
			sim.cut    = cut;
			bool whole = install( &sim, true );
			if ( !sim.dead )
			{
				CHECK( whole );
				goto end;
			}
			cuts++;
			start( &sim );
			sim_remove( &sim, FILE_USB );
			recover( &sim, &first, &done, &spare );
		}
	}
end:
	sim_clear( &first );
	sim_clear( &done );
	sim_clear( &sim );
	sim_clear( &spare );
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
		{ "", NULL, NULL, false, "config.txt is empty" },
		{ "\n", NULL, NULL, false, "it has no section" },
		{ "\xEF\xBB\xBF*KERNEL\nur0:tai/a.skprx\n", NULL, NULL, false, "byte order mark" },
		{ long_line, NULL, NULL, false, "256 bytes or more (line 2)" },
		{ "*KERNEL\nur0:tai/a.skprx\n*!main\nur0:tai/henkaku.suprx\n", NULL, NULL, false, "*!" },
		{ "*KERNEL\nur0:tai/a.skprx\n*!ALL\nur0:tai/henkaku.suprx\n", NULL, NULL, false, "*!" },
		{ usual, FILE_USER, "a build of their own", false, "is not a version that this app knows" },
		{ "*KERNEL\n*main\nux0:tai/vitacompanion.suprx\n", NULL, NULL, false, "Line 3 of config.txt names ux0:tai/vitacompanion.suprx, and there is no such file" },
		{ "*KERNEL\n*main\nux0:tai/vitacompanion.suprx\n", "ux0:tai/vitacompanion.suprx", "old user\n", false, "Line 3 of config.txt loads version 1.12 from ux0:tai/vitacompanion.suprx. To install version 1.13, remove that line first" },
		{ "*KERNEL\nur0:tai/vitacompanion.suprx\n*main\n", NULL, NULL, false, "Line 2 of config.txt has vitacompanion.suprx in a section" },
		{ "*KERNEL\nur0:tai/udcd_uvc_oled_off.skprx\n*main\n", NULL, NULL, true, "Line 2 of config.txt loads ur0:tai/udcd_uvc_oled_off.skprx" },
		{ "*KERNEL\nur0:tai/vitastream_diagnostic.skprx\n*main\n", NULL, NULL, true, "never run together" },
		{ usual, FILE_KERNEL ".new", "?", false, "is in the way" },
		{ usual, "ur0:tai/vita-setup-1.txt", "a letter\n", false, "is damaged, or not from this app" },
		{ usual, "ur0:tai/vita-setup-1.txt", other_name, false, "is damaged, or not from this app" },
		{ usual, "ur0:tai/vita-setup-1.txt", other_backup, false, "is damaged, or not from this app" },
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

	// Nothing to change, yet not everything as this app would have it.
	const struct refusal notes[] = {
		{ "*KERNEL\n" FILE_KERNEL "\n*main\nux0:data/vitacompanion.suprx\n", "ux0:data/vitacompanion.suprx", "old user\n", false, "Line 4 of config.txt loads version 1.12 from ux0:data/vitacompanion.suprx." },
		{ "*KERNEL\n" FILE_KERNEL "\n*main\nux0:data/vitacompanion.suprx\n", "ux0:data/vitacompanion.suprx", "own build", false, "ux0:data/vitacompanion.suprx is not a version that this app knows." },
		{ "*KERNEL\n" FILE_KERNEL "\n*main\nux0:data/vitacompanion.suprx\n", NULL, NULL, false, "names ux0:data/vitacompanion.suprx, and there is no such file" },
		{ "*KERNEL\n" FILE_KERNEL "\n*main\n" FILE_USER "\n", FILE_USER, "own build", false, FILE_USER " is not a version that this app knows." },
	};
	for ( unsigned i = 0; i < sizeof( notes ) / sizeof( *notes ); i++ )
	{
		snprintf( at, sizeof( at ), "note %u", i );
		console( &sim, notes[i].config );
		sim_text( &sim, FILE_KERNEL, "new kernel\n" );
		if ( notes[i].path )
		{
			sim_text( &sim, notes[i].path, notes[i].text );
		}
		start( &sim );
		setup_plan( &s, false );
		CHECK( !s.changes && !*s.blocked && strstr( s.note, notes[i].says ) );
	}

	strcpy( at, "vitastream in place next to udcd_uvc" );
	console( &sim, "*KERNEL\nur0:tai/udcd_uvc.skprx\n" FILE_STREAM "\n*main\n" );
	sim_text( &sim, FILE_STREAM, "new stream\n" );
	sim_copy( &before, &sim );
	start( &sim );
	setup_plan( &s, true );
	CHECK( strstr( s.blocked, "never run together" ) && !setup_install( &s ) && equal( &sim, &before ) );

	strcpy( at, "a file that cannot be read after the choice" );
	console( &sim, "*KERNEL\n" FILE_STREAM "\n*main\n" );
	start( &sim );
	setup_plan( &s, true );
	CHECK( s.copy[STREAM] && s.changes == 6 );
	sim.unreadable = FILE_STREAM;
	sim_copy( &before, &sim );
	CHECK( !setup_install( &s ) && strstr( s.why, "changed while the app ran" ) && equal( &sim, &before ) );
	sim.unreadable = NULL;

	strcpy( at, "a plugin that mounts a card" );
	start( &sim );
	CHECK( !s.facts.mount_line );
	const char* const mounts[] = { "ur0:tai/storagemgr.skprx", "ux0:tai/GameSD.skprx", "ur0:tai/usbmc.skprx", "ur0:tai/usbmcm.skprx" };
	for ( int i = 0; i < 4; i++ )
	{
		char config[200];
		snprintf( config, sizeof( config ), "*KERNEL\n#%s\nur0:tai/a.skprx\n%s\n*main\n%s\n", mounts[i], mounts[i], mounts[i] );
		console( &sim, config );
		start( &sim );
		CHECK( s.facts.mount_line == 4 && strcmp( s.facts.mount, mounts[i] ) == 0 );
	}

	strcpy( at, "config.txt not readable, no install on record" );
	console( &sim, usual );
	sim.unreadable = CONFIG;
	start( &sim );
	CHECK( s.danger && s.phase == PHASE_NONE && strstr( s.refuse, "could not be read" ) );

	strcpy( at, "empty config.txt, no install on record" );
	console( &sim, "" );
	start( &sim );
	CHECK( s.danger && s.phase == PHASE_NONE && s.config_state == CONFIG_EMPTY );

	strcpy( at, "no config.txt" );
	console( &sim, usual );
	sim_remove( &sim, CONFIG );
	start( &sim );
	setup_plan( &s, false );
	CHECK( s.danger && strstr( s.refuse, "There is no ur0:tai/config.txt" ) && !setup_install( &s ) && !sim_find( &sim, CONFIG ) );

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

static const char* pick( const char* const* list, int count )
{
	return list[rand() % count];
}

// Random files for random consoles: install, then a cut, a failed call or harm anywhere, the next start, the undo.
static void random_consoles( int seconds )
{
	static const char* const lines[] = {
		"*KERNEL",
		"*main",
		"*ALL",
		"*NPXS10015",
		"* main ",
		"*Kernel",
		"*!NPXS10016",
		"*",
		"# comment",
		"",
		"  ",
		"ur0:tai/henkaku.suprx",
		"ur0:tai/storagemgr.skprx",
		"#ur0:tai/vitacompanion.suprx",
		FILE_USER,
		FILE_KERNEL,
		FILE_STREAM,
		"UR0:TAI/VitaStream.skprx",
		"ux0:data/vitacompanion.suprx",
		"ur0:tai/x.skprx # c",
		"uma0:a.skprx",
		"ur0:tai/\xE3\x81\x82.suprx",
		"# \xe9 latin",
		"*!KERNEL",
		"*!main",
		"ur0:tai/udcd_uvc.skprx"
	};
	static const char* const ends[]     = { "\n", "\n", "\n", "\n", "\r\n", "\r\n", "\r", "" };
	static const char* const files[]    = { FILE_KERNEL, FILE_USER, FILE_STREAM };
	static const char* const versions[] = { "old kernel\n", "old user\n", "old stream\n", "new kernel\n", "new user\n", "new stream\n" };
	static struct sim        sim, first;
	int                      runs = 0, installs = 0, refused = 0;
	const time_t             end = time( NULL ) + seconds;
	for ( unsigned seed = 1; time( NULL ) < end; seed++, runs++ )
	{
		srand( seed );
		snprintf( at, sizeof( at ), "random %u", seed );
		char text[8192] = "", new[sizeof( text ) + 200];
		for ( int i = rand() % 14; i > 0; i-- )
		{
			strcat( text, pick( lines, sizeof( lines ) / sizeof( *lines ) - 3 * ( rand() % 3 > 0 ) ) );
			strcat( text, pick( ends, i > 1 ? 7 : 8 ) );
		}
		while ( seed % 6 == 0 && strlen( text ) % 4096 )
		{
			strcat( text, "\n" );
		}
		console( &sim, text );
		for ( int i = 0; i < PARTS; i++ )
		{
			int kind = rand() % 5;
			if ( kind < 3 )
			{
				sim_text( &sim, files[i], kind == 2 && rand() % 4 == 0 ? "own build" : versions[i + ( kind == 1 ? PARTS : 0 )] );
			}
		}
		if ( rand() % 4 == 0 )
		{
			sim_text( &sim, "ux0:data/vitacompanion.suprx", versions[rand() % 2 ? 1 : 4] );
		}
		if ( rand() % 3 == 0 )
		{
			sim_text( &sim, FILE_USB, rand() % 2 ? "" : "something" );
		}
		if ( rand() % 3 == 0 )
		{
			sim_text( &sim, STREAM_SETTINGS, rand() % 4 ? "screen=on\nserial=on\n" : "screen=on\nserial=off\n" );
		}
		sim.no_resize = rand() % 5 ? 0 : 1 + rand() % 2;
		sim.no_sync   = rand() % 5 == 0;
		sim_copy( &first, &sim );
		start( &sim );
		bool stream = rand() % 2;
		setup_plan( &s, stream );
		if ( *s.refuse || *s.blocked || !s.changes )
		{
			refused++;
			CHECK( !setup_install( &s ) && equal( &sim, &first ) );
			continue;
		}
		snprintf( new, sizeof( new ), "%.*s", s.next_len, s.next );
		int fault = rand() % 5, when = 1 + rand() % 30;
		sim.cut     = rand() % CUTS;
		sim.changes = sim.reads = 0;
		sim.cut_at              = fault == 1 ? when : 0;
		sim.fail_at             = fault == 2 ? when : 0;
		sim.fail_read           = fault == 3 ? when : 0;
		sim.harm                = fault == 4 ? 1 + rand() % ( HARMS - 1 ) : HARM_NONE;
		bool whole              = setup_install( &s );
		installs += whole;
		cuts += sim.dead;
		failures += !whole && fault > 1 && fault < 4;
		harms += !whole && fault == 4;
		start( &sim );
		CHECK( s.danger == !sound( &sim, text, new ) );
		CHECK( !whole || ( !s.danger && s.phase == PHASE_DONE ) );
		if ( whole )
		{
			setup_plan( &s, stream );
			CHECK( !s.changes );
			CHECK( stream && s.part[STREAM].state == PART_CURRENT ? s.usb >= 0 : !s.last.usb );
		}
		if ( sim.unreadable )
		{
			CHECK( !setup_undo( &s, true ) );
			sim.unreadable = NULL;
			start( &sim );
		}
		if ( s.can_finish && rand() % 2 )
		{
			CHECK( setup_finish( &s ) );
			start( &sim );
		}
		if ( s.phase != PHASE_NONE )
		{
			CHECK( setup_undo( &s, true ) );
		}
		if ( sim.no_resize )
		{
			CHECK( sound( &sim, text, text ) );
			sim_text( &sim, CONFIG, text );
		}
		CHECK( equal( &sim, &first ) && is( &sim, CONFIG, text ) );
	}
	printf( "setup: %d random consoles, %d refused or complete, %d installed\n", runs, refused, installs );
	sim_clear( &sim );
	sim_clear( &first );
}

// With the number of a console, `rest`, or `random SECONDS`: only that part.
int main( int argc, char** argv )
{
	int         count = sizeof( stories ) / sizeof( *stories );
	const char* only  = argc > 1 ? argv[1] : "";
	const char* name  = only;
	for ( int i = 0; i < count; i++ )
	{
		if ( !*only || ( *only >= '0' && *only <= '9' && atoi( only ) == i ) )
		{
			tell_story( &stories[i] );
			name = *only ? stories[i].name : only;
		}
	}
	if ( !*only || strcmp( only, "rest" ) == 0 )
	{
		changed_config();
		older_plugin_gone();
		cable_file();
		old_build();
		refusals();
	}
	if ( strcmp( only, "random" ) == 0 )
	{
		random_consoles( argc > 2 ? atoi( argv[2] ) : 10 );
	}
	printf( "setup %s: %d cuts, %d second cuts during the repair, %d failed calls, %d damaged files: all right\n", name, cuts, nested, failures, harms );
}
