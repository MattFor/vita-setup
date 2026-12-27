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

static void save( const char* name )
{
	while ( app_move( &app ) )
	{
	}
	app_draw( &app, picture );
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
	sim.changes = sim.cut_at = 0;
	fs                       = sim_fs( &sim );
	app                      = ( struct app ){ .cross_is_yes = true, .show = on_show };
	app.setup.fs             = &fs;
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

int main( int argc, char** argv )
{
	static const char usual[] = "*KERNEL\nur0:tai/storagemgr.skprx\n*main\nur0:tai/henkaku.suprx\n*NPXS10015\nur0:tai/henkaku.suprx\n";
	folder                    = argc > 1 ? argv[1] : ".";

	console( usual );
	expect( app.screen == SCREEN_LOOK, "first screen" );
	save( "1-check" );
	press( KEY_DOWN, SCREEN_LOOK, "second choice" );
	save( "1-check-stream" );
	int before = sim.changes;
	press( KEY_YES, SCREEN_NOTES, "warnings" );
	save( "2-warnings" );
	press( KEY_NO, SCREEN_LOOK, "back" );
	press( KEY_YES, SCREEN_NOTES, "warnings again" );
	expect( sim.changes == before && !before, "nothing is written before the confirmation" );
	work_name = "3-install";
	press( KEY_YES, SCREEN_END, "install" );
	save( "4-restart" );
	expect( app_key( &app, KEY_YES ) == WISH_RESTART && app_key( &app, KEY_NO ) == WISH_CLOSE, "restart" );

	begin();
	expect( app.setup.phase == PHASE_DONE && !app.setup.changes, "all is there" );
	app.stream = true;
	setup_plan( &app.setup, true );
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
	app.stream = true;
	setup_plan( &app.setup, true );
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
	press( KEY_YES, SCREEN_UNDO, "undo after the fault" );
	press( KEY_YES, SCREEN_END, "undone after the fault" );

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
