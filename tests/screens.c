// Walks through the app on a simulated console, checks each screen and writes its picture to DIR/NAME.ppm.
#include "../src/app.h"
#include "../src/draw.h"
#include "pins.h"
#include "simfs.h"

#include <stdio.h>

static struct app  app;
static struct sim  sim;
static struct fs   fs;
static uint32_t    picture[SCREEN_W * SCREEN_H];
static const char* folder;
static int         pictures;

static void expect( bool right, const char* what )
{
	if ( !right )
	{
		fprintf( stderr, "screens: %s (screen %d, why: %s)\n", what, app.screen, app.setup.why );
		exit( 1 );
	}
}

// Every text of the last picture. The linker sends the calls of app.c here first.
static char words[8000];

void __real_draw_text( uint32_t* to, int x, int y, int max, enum font font, uint32_t colour, const char* text );
int  __real_draw_paragraph( uint32_t* to, int x, int y, int w, enum font font, uint32_t colour, const char* text );
void __wrap_draw_text( uint32_t* to, int x, int y, int max, enum font font, uint32_t colour, const char* text );
int  __wrap_draw_paragraph( uint32_t* to, int x, int y, int w, enum font font, uint32_t colour, const char* text );

static void keep_words( const char* text )
{
	size_t len = strlen( words );
	snprintf( words + len, sizeof( words ) - len, "%s\n", text );
}

void __wrap_draw_text( uint32_t* to, int x, int y, int max, enum font font, uint32_t colour, const char* text )
{
	keep_words( text );
	expect( y <= 448 || y >= 476, text ); // no line of text crosses the end of the board
	__real_draw_text( to, x, y, max, font, colour, text );
}

int __wrap_draw_paragraph( uint32_t* to, int x, int y, int w, enum font font, uint32_t colour, const char* text )
{
	keep_words( text );
	int end = __real_draw_paragraph( to, x, y, w, font, colour, text );
	expect( end <= 470, text ); // the board of src/app.c ends at 476
	return end;
}

static bool says( const char* text )
{
	return strstr( words, text );
}

static void draw( void )
{
	while ( app_move( &app ) )
	{
	}
	words[0] = 0;
	app_draw( &app, picture );
}

static void save( const char* name )
{
	draw();
	char path[300];
	snprintf( path, sizeof( path ), "%s/%s.ppm", folder, name );
	FILE* file = fopen( path, "wb" );
	expect( file, "no picture file" );
	fprintf( file, "P6 %d %d 255\n", SCREEN_W, SCREEN_H );
	for ( int i = 0; i < SCREEN_W * SCREEN_H; i++ )
	{
		fwrite( &picture[i], 1, 3, file );
	}
	fclose( file );
	pictures++;
}

static const char* work_name;

static void on_show( void* ctx )
{
	( void )ctx;
	if ( work_name && app.logged == 4 )
	{
		save( work_name );
		work_name = NULL;
	}
}

static void begin( void )
{
	sim.dead    = false;
	sim.changes = sim.cut_at = sim.fail_at = sim.syncs = sim.fail_sync = 0;
	fs                                                                 = sim_fs( &sim );
	app                                                                = ( struct app ){ .cross_is_yes = true, .show = on_show };
	app.setup.fs                                                       = &fs;
	strcpy( app.setup.stamp, "2026-12-27-023405" );
	app_start( &app );
}

static void console( const char* config )
{
	sim_clear( &sim );
	sim.space = 812ll << 20;
	sim_text( &sim, "app0:plugins/vitacompanion_kernel.skprx", "new kernel\n" );
	sim_text( &sim, "app0:plugins/vitacompanion.suprx", "new user\n" );
	sim_text( &sim, "app0:plugins/vitastream.skprx", "new stream\n" );
	sim_text( &sim, "ur0:tai/config.txt", config );
	begin();
}

static void press( enum key key, enum screen then, const char* what )
{
	expect( app_key( &app, key ) == WISH_NONE && app.screen == then, what );
}

static const char usual[] = "*KERNEL\nur0:tai/storagemgr.skprx\n*main\nur0:tai/henkaku.suprx\n*NPXS10015\nur0:tai/henkaku.suprx\n";

#define BACKUP "config-2026-12-27-023405.txt"

// The screen has to warn of a restart, offer none, name the backup and offer the undo.
static void expect_danger( const char* state, const char* name )
{
	save( name );
	expect( says( "Do not restart the console" ) && says( state ), "the danger is on the screen" );
	expect( !says( "still loads" ) && !says( "of this run is left" ) && !says( "Installed" ) && !says( "Restart now" ), "no comfort in danger" );
	expect( says( "rename " BACKUP " to config.txt" ), "the backup and the way back by hand" );
	expect( says( "Undo" ), "the undo is offered" );
}

// The storage damages config.txt during the install, or during the undo after it.
static void danger( enum harm harm, const char* state, bool undoing, const char* name )
{
	char picture_name[60];
	console( usual );
	press( KEY_YES, SCREEN_NOTES, "warnings before the harm" );
	if ( undoing )
	{
		press( KEY_YES, SCREEN_END, "install before the harm" );
		begin();
		press( KEY_UNDO, SCREEN_UNDO, "undo before the harm" );
	}
	sim.harm = harm;
	press( KEY_YES, SCREEN_FAILED, "harm" );
	snprintf( picture_name, sizeof( picture_name ), "10-danger-%s", name );
	expect_danger( state, picture_name );
	begin();
	expect( app.screen == SCREEN_CUT, "the next start knows of the danger" );
	snprintf( picture_name, sizeof( picture_name ), "11-danger-%s-next-start", name );
	expect_danger( state, picture_name );
	press( KEY_YES, SCREEN_UNDO, "undo in danger" );
	draw();
	expect( !says( "as the install left it" ), "the undo screen tells the state" );
	if ( harm == HARM_READ )
	{
		press( KEY_YES, SCREEN_FAILED, "no undo without a read" );
		expect_danger( state, "10-danger-undo-without-a-read" );
		sim.unreadable = NULL;
		begin();
		press( KEY_UNDO, SCREEN_UNDO, "undo when the file can be read again" );
	}
	press( KEY_YES, SCREEN_END, "undone" );
	draw();
	expect( says( "Undone" ) && strcmp( sim_find( &sim, "ur0:tai/config.txt" )->data, usual ) == 0, "the file of before is back" );
}

// The cable of VitaCompanion: its file is told, made, kept when something is in it, and refused with serial=off.
static void cable( void )
{
	console( usual );
	press( KEY_DOWN, SCREEN_LOOK, "vitastream and the cable" );
	draw();
	expect( says( USB_NAME ) && says( "new, empty" ), "the empty file is on the list" );
	press( KEY_YES, SCREEN_NOTES, "warnings with vitastream" );
	save( "2-warnings-stream" );
	expect( says( "Content Manager cannot use it any more" ) && says( "Line 2 of config.txt mounts it" ), "the cable is told before the install" );
	press( KEY_YES, SCREEN_END, "install with vitastream" );
	save( "4-restart-stream" );
	expect( says( "VitaCompanion uses the cable 15 seconds later" ) && sim_find( &sim, FILE_USB ), "the file is there" );
	begin();
	press( KEY_UNDO, SCREEN_UNDO, "undo with the empty file" );
	save( "6-undo-stream" );
	expect( says( "Remove" ) && says( USB_NAME ), "the undo removes the empty file" );
	sim_text( &sim, FILE_USB, "something" );
	begin();
	press( KEY_UNDO, SCREEN_UNDO, "undo with something in the file" );
	save( "6-undo-file-not-empty" );
	expect( says( "Keep" ) && says( "not empty any more" ), "the undo says that it keeps the file" );
	press( KEY_YES, SCREEN_END, "undone, but for the file" );
	save( "7-undone-file-stays" );
	expect( says( USB_NAME " is not empty any more, so it stays" ) && sim_find( &sim, FILE_USB ), "the file stays" );

	// Picture and sound from an install that did not make the file.
	console( usual );
	press( KEY_DOWN, SCREEN_LOOK, "vitastream before the file" );
	press( KEY_YES, SCREEN_NOTES, "warnings before the file" );
	press( KEY_YES, SCREEN_END, "install before the file" );
	sim_remove( &sim, FILE_USB );
	begin();
	save( "1-check-file-missing" );
	expect( says( "1.13, not on the cable" ) && says( USB_NAME " is not there" ), "the first choice tells that the file is missing" );
	press( KEY_YES, SCREEN_LOOK, "nothing to confirm with the first choice" );
	press( KEY_DOWN, SCREEN_LOOK, "the choice that adds the file" );
	save( "1-check-file-only" );
	expect( app.setup.changes == 1 && says( "new, empty" ) && !says( "vitastream.skprx" ), "only the file is on the list" );
	press( KEY_YES, SCREEN_NOTES, "warnings before the file alone" );
	press( KEY_YES, SCREEN_END, "the file alone" );
	save( "4-restart-file-only" );
	begin();
	draw();
	expect( app.screen == SCREEN_LOOK && !says( "not on the cable" ) && !says( USB_NAME ), "nothing is missing" );

	console( usual );
	sim_text( &sim, STREAM_SETTINGS, "screen=on\nserial=off\n" );
	begin();
	press( KEY_DOWN, SCREEN_LOOK, "serial=off" );
	save( "1-check-serial-off" );
	expect( says( "This cannot be installed" ) && says( "Change it to serial=on first" ), "serial=off is told" );
	press( KEY_YES, SCREEN_LOOK, "nothing to confirm with serial=off" );

	// The longest list of changes, and the longest undo.
	console( "*KERNEL\nur0:tai/storagemgr.skprx\n#ur0:tai/vitacompanion_kernel.skprx\n*main\nur0:tai/henkaku.suprx\n" );
	press( KEY_DOWN, SCREEN_LOOK, "a long list" );
	save( "1-check-stream-switched-off" );
	expect( says( "Line 3 stays off with its #" ), "the line that is switched off" );
	press( KEY_YES, SCREEN_NOTES, "warnings after a long list" );
	sim.cut_at = 15;
	sim.cut    = CUT_AFTER;
	press( KEY_YES, SCREEN_FAILED, "cut at the file" );
	begin();
	expect( app.screen == SCREEN_CUT && app.setup.can_finish && sim_find( &sim, FILE_USB ), "a cut after the file" );
	save( "8-cut-stream" );
	expect( says( USB_NAME ) && says( "has the new lines" ), "the file is on the screen of the cut" );
	press( KEY_YES, SCREEN_END, "finish after the file" );
	struct sim_file* config = sim_find( &sim, "ur0:tai/config.txt" );
	char             text[2000];
	snprintf( text, sizeof( text ), "%s*main\nur0:tai/a.suprx\nur0:tai/b.suprx\nur0:tai/c.suprx\nur0:tai/d.suprx\n", config->data );
	sim_text( &sim, "ur0:tai/config.txt", text );
	begin();
	press( KEY_UNDO, SCREEN_UNDO, "the longest undo" );
	save( "6-undo-changed-stream" );
	expect( says( "These lines go away, and 1 more" ), "the count of the lines that go away" );
	press( KEY_YES, SCREEN_END, "the longest undo is done" );
	expect( !sim_find( &sim, FILE_USB ), "the empty file is gone" );

	console( usual );
	sim.no_sync = true;
	begin();
	press( KEY_DOWN, SCREEN_LOOK, "vitastream without a sync" );
	press( KEY_YES, SCREEN_NOTES, "warnings before vitastream without a sync" );
	press( KEY_YES, SCREEN_END, "vitastream without a sync" );
	save( "4-restart-stream-no-sync" );
}

int main( int argc, char** argv )
{
	folder = argc > 1 ? argv[1] : ".";

	console( usual );
	expect( app.screen == SCREEN_LOOK, "first screen" );
	save( "1-check" );
	press( KEY_DOWN, SCREEN_LOOK, "second choice" );
	save( "1-check-stream" );
	int before = sim.changes;
	press( KEY_YES, SCREEN_NOTES, "warnings" );
	save( "2-warnings" );
	expect( says( "Line 2 of config.txt mounts it with ur0:tai/storagemgr.skprx" ), "the card that is absent with L held" );
	press( KEY_NO, SCREEN_LOOK, "back" );
	press( KEY_YES, SCREEN_NOTES, "warnings again" );
	expect( sim.changes == before && !before, "nothing is written before the confirmation" );
	work_name = "3-install";
	press( KEY_YES, SCREEN_END, "install" );
	save( "4-restart" );
	expect( says( "Restart now" ) && says( "a line of config.txt mounts, such as SD2Vita" ) && says( "internal storage" ), "the way back with L held" );
	expect( !says( "did not confirm" ), "no word of a sync that works" );
	expect( app_key( &app, KEY_YES ) == WISH_RESTART && app_key( &app, KEY_NO ) == WISH_CLOSE, "restart" );

	begin();
	expect( app.setup.phase == PHASE_DONE && !app.setup.changes, "all is there" );
	press( KEY_DOWN, SCREEN_LOOK, "vitastream too" );
	save( "5-nothing-to-change" );
	press( KEY_YES, SCREEN_LOOK, "nothing to confirm" );
	press( KEY_UNDO, SCREEN_UNDO, "undo" );
	save( "6-undo" );
	press( KEY_NO, SCREEN_LOOK, "back from undo" );
	struct sim_file* config = sim_find( &sim, "ur0:tai/config.txt" );
	char             text[2000];
	snprintf( text, sizeof( text ), "%s*main\nur0:tai/quickmenuplus.suprx\n", config->data );
	memcpy( strstr( text, "ur0:tai/storagemgr" ), "#r0:tai/storagemgr", 18 );
	sim_text( &sim, "ur0:tai/config.txt", text );
	begin();
	press( KEY_UNDO, SCREEN_UNDO, "undo of a changed file" );
	char                lines[DIFF_LINES][100];
	const struct setup* s = &app.setup;
	expect( app_only_in( s->config, s->config_len, s->after, s->after_len, lines ) == 3, "three lines go away" );
	expect( strcmp( lines[0], "#r0:tai/storagemgr.skprx" ) == 0 && strcmp( lines[1], "*main" ) == 0 && strcmp( lines[2], "ur0:tai/quickmenuplus.suprx" ) == 0, "the lines that go away" );
	expect( app_only_in( s->before, s->before_len, s->config, s->config_len, lines ) == 1 && strcmp( lines[0], "ur0:tai/storagemgr.skprx" ) == 0, "the line that comes back" );
	save( "6-undo-changed" );
	press( KEY_YES, SCREEN_END, "undo" );
	save( "7-undone" );
	expect( strcmp( sim_find( &sim, "ur0:tai/config.txt" )->data, usual ) == 0, "the old file is back" );

	console( usual );
	press( KEY_DOWN, SCREEN_LOOK, "vitastream before the cut" );
	press( KEY_YES, SCREEN_NOTES, "warnings before the cut" );
	sim.cut_at = 13;
	sim.cut    = CUT_HALF;
	press( KEY_YES, SCREEN_FAILED, "cut" );
	begin();
	expect( app.screen == SCREEN_CUT && app.setup.can_finish, "the next start knows of the cut" );
	save( "8-cut" );
	press( KEY_YES, SCREEN_END, "finish" );

	console( usual );
	press( KEY_YES, SCREEN_NOTES, "warnings before the fault" );
	sim.fail_at = 8;
	press( KEY_YES, SCREEN_FAILED, "fault" );
	save( "9-stopped" );
	expect( says( "it is the file of before" ), "the state of config.txt after the fault" );
	press( KEY_YES, SCREEN_UNDO, "undo after the fault" );
	press( KEY_YES, SCREEN_END, "undone after the fault" );

	cable();

	danger( HARM_READ, "cannot be read now", false, "unreadable" );
	danger( HARM_EMPTY, "config.txt is empty now", false, "empty" );
	danger( HARM_BYTES, "neither the file of before nor the new one", false, "damaged" );
	danger( HARM_SECTOR, "neither the file of before nor the new one", true, "damaged-undo" );
	danger( HARM_GONE, "There is no config.txt now", true, "gone-undo" );

	// config.txt goes away or gets damaged between two starts of the app.
	console( usual );
	press( KEY_YES, SCREEN_NOTES, "warnings before the loss" );
	press( KEY_YES, SCREEN_END, "install before the loss" );
	sim_remove( &sim, "ur0:tai/config.txt" );
	begin();
	expect( app.screen == SCREEN_REFUSED, "no config.txt" );
	expect_danger( "There is no config.txt now", "0-config-gone" );
	press( KEY_UNDO, SCREEN_UNDO, "undo without a config.txt" );
	press( KEY_YES, SCREEN_END, "undone without a config.txt" );
	expect( strcmp( sim_find( &sim, "ur0:tai/config.txt" )->data, usual ) == 0, "config.txt is back" );
	sim_text( &sim, "ur0:tai/vita-setup-1.txt", "vita-setup 1\nZZZZ" );
	sim.unreadable = "ur0:tai/vita-setup-1.txt";
	begin();
	save( "0-note-unreadable" );
	expect( app.screen == SCREEN_REFUSED && says( "Do not restart the console" ) && says( "config-DATE-TIME.txt" ) && !says( "Undo the last" ), "a note that cannot be read" );
	sim.unreadable = NULL;
	console( usual );
	press( KEY_YES, SCREEN_NOTES, "warnings before a damaged note" );
	press( KEY_YES, SCREEN_END, "install before a damaged note" );
	sim_find( &sim, "ur0:tai/vita-setup-1.txt" )->data[30] = 'Z';
	begin();
	save( "0-note-damaged" );
	expect( app.screen == SCREEN_REFUSED && says( "ur0:tai/vita-setup-1.txt is damaged" ) && says( "rename vita-setup-1.txt" ), "the way out with a damaged note" );
	sim_remove( &sim, "ur0:tai/vita-setup-1.txt" );
	begin();
	expect( app.screen == SCREEN_LOOK, "the app works again without that note" );
	console( "" );
	save( "0-config-empty-no-record" );
	expect( app.screen == SCREEN_REFUSED && says( "Do not restart the console" ) && says( "config.txt is empty now" ), "an empty config.txt and no install on record" );
	console( usual );
	sim_remove( &sim, "ur0:tai/config.txt" );
	begin();
	save( "0-config-gone-no-record" );
	expect( app.screen == SCREEN_REFUSED && says( "Do not restart the console" ) && says( "ur0:tai: rename a good copy" ), "no config.txt and no install on record" );

	// No sync works: the install and the undo go through, and the last screen has a note.
	console( usual );
	sim.no_sync = true;
	begin();
	press( KEY_YES, SCREEN_NOTES, "warnings without a sync" );
	press( KEY_YES, SCREEN_END, "install without a sync" );
	save( "4-restart-no-sync" );
	expect( says( "did not confirm" ), "the note after the install" );
	begin();
	press( KEY_UNDO, SCREEN_UNDO, "undo without a sync" );
	press( KEY_YES, SCREEN_END, "undone without a sync" );
	save( "7-undone-no-sync" );
	expect( says( "did not confirm" ), "the note after the undo" );

	// The last step of an undo fails: the record is gone, the backup is not.
	bool seen = false;
	for ( int step = 2; !seen; step++ )
	{
		console( usual );
		press( KEY_YES, SCREEN_NOTES, "warnings before the last step" );
		press( KEY_YES, SCREEN_END, "install before the last step" );
		begin();
		press( KEY_UNDO, SCREEN_UNDO, "undo before the last step" );
		sim.syncs     = 0;
		sim.fail_sync = step;
		press( KEY_YES, SCREEN_FAILED, "the undo stops at a sync" );
		seen = app.setup.phase == PHASE_NONE;
	}
	save( "9-stopped-last-step" );
	expect( sim_find( &sim, "ur0:tai/" BACKUP ) && !says( "nothing of this run is left" ) && says( "backup" ), "the backup is named" );

	// The older plugin of before is gone, so the new one stays.
	console( usual );
	sim_text( &sim, "ur0:tai/vitacompanion.suprx", "old user\n" );
	begin();
	press( KEY_YES, SCREEN_NOTES, "warnings before the update" );
	press( KEY_YES, SCREEN_END, "update" );
	sim_remove( &sim, "ur0:tai/vitacompanion.suprx.old-1" );
	begin();
	press( KEY_UNDO, SCREEN_UNDO, "undo of the update" );
	press( KEY_YES, SCREEN_END, "undone, but for one file" );
	save( "7-undone-one-file-stays" );
	expect( says( "vitacompanion.suprx stays" ) && sim_find( &sim, "ur0:tai/vitacompanion.suprx" ), "the new plugin stays" );

	console( "*KERNEL\nur0:tai/vitacompanion_kernel.skprx\n*main\nux0:data/vitacompanion.suprx\n" );
	sim_text( &sim, "ur0:tai/vitacompanion_kernel.skprx", "new kernel\n" );
	sim_text( &sim, "ux0:data/vitacompanion.suprx", "old user\n" );
	begin();
	save( "5-older-elsewhere" );
	expect( says( "Nothing to change" ) && says( "loads version 1.12 from ux0:data/vitacompanion.suprx" ), "an older plugin from another folder" );

	console( "*KERNEL\nur0:tai/udcd_uvc_oled_off.skprx\n#ur0:tai/vitacompanion_kernel.skprx\n*main\nur0:tai/henkaku.suprx\nfoo\n" );
	save( "1-check-switched-off" );
	press( KEY_DOWN, SCREEN_LOOK, "udcd_uvc" );
	expect( *app.setup.blocked, "udcd_uvc blocks vitastream" );
	press( KEY_YES, SCREEN_LOOK, "nothing to confirm with udcd_uvc" );
	save( "1-check-udcd-uvc" );

	console( usual );
	sim_text( &sim, "ux0:tai/config.txt", "*KERNEL\n" );
	begin();
	expect( app.screen == SCREEN_REFUSED, "ux0:tai/config.txt" );
	save( "0-refused" );
	press( KEY_YES, SCREEN_REFUSED, "no way on" );

	app = ( struct app ){ .refusal = "Unsafe homebrew is off, so the console keeps ur0:tai closed. To turn it on: Settings, HENkaku Settings, Enable Unsafe Homebrew.", .cross_is_yes = false };
	app_start( &app );
	save( "0-unsafe-homebrew-off" );
	expect( app_key( &app, KEY_NO ) == WISH_CLOSE, "close" );
	sim_clear( &sim );
	printf( "screens: %d pictures, every way through the app: all right\n", pictures );
}
