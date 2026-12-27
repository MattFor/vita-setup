#include "app.h"

#include "draw.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

enum
{
	LEFT     = 48,
	RIGHT    = SCREEN_W - 48,
	BOARD    = 104,
	BOARD_H  = 372,
	PAD      = 24,
	TEXT_X   = LEFT + PAD,
	TEXT_W   = RIGHT - LEFT - 2 * PAD,
	ROW      = 24, // of a list of changes
	PADS     = 4,
	PAD_STEP = ( RIGHT - LEFT - 96 ) / ( PADS - 1 ),
};

static float goal( const struct app* app )
{
	switch ( app->screen )
	{
		case SCREEN_NOTES:
		case SCREEN_UNDO:
			return 1;
		case SCREEN_WORK:
		case SCREEN_FAILED:
			return 2 + 0.9f * app->logged / ( app->logged + 2 );
		case SCREEN_END:
			return 3;
		default:
			return 0;
	}
}

bool app_move( struct app* app )
{
	float left = goal( app ) - app->line;
	if ( left == 0 )
	{
		return false;
	}
	app->line = left < 0.004f && left > -0.004f ? goal( app ) : app->line + left * 0.16f;
	return true;
}

static void on_step( void* ctx, const char* verb, const char* name )
{
	struct app* app = ctx;
	if ( app->logged < ( int )( sizeof( app->log ) / sizeof( *app->log ) ) )
	{
		snprintf( app->log[app->logged++], sizeof( *app->log ), "%s %s", verb, name );
	}
	for ( int i = 0; app->show && i < 12; i++ )
	{
		app_move( app );
		app->show( app->show_ctx );
	}
}

static void look( struct app* app )
{
	setup_look( &app->setup );
	setup_plan( &app->setup, app->setup.stream );
	enum phase phase = app->setup.phase;
	app->screen      = phase == PHASE_EMPTY || phase == PHASE_CUT || phase == PHASE_UNDO ? SCREEN_CUT : *app->setup.refuse ? SCREEN_REFUSED
	                                                                                                                       : SCREEN_LOOK;
}

void app_start( struct app* app )
{
	app->setup.step     = on_step;
	app->setup.step_ctx = app;
	if ( app->refusal )
	{
		app->screen = SCREEN_REFUSED;
		return;
	}
	look( app );
}

static bool can_undo( const struct app* app )
{
	return !app->refusal && app->setup.phase != PHASE_NONE && app->setup.phase != PHASE_UNKNOWN;
}

static void work( struct app* app, bool ( *what )( struct setup* ), bool undoing )
{
	struct setup* s = &app->setup;
	app->screen     = SCREEN_WORK;
	app->undoing    = undoing;
	app->logged     = 0;
	bool whole      = what ? what( s ) : setup_undo( s, true );
	setup_look( s );
	// The end screen needs a second look at the storage that agrees.
	bool right = undoing || s->config_state == ( *s->last.backup ? CONFIG_NEW : CONFIG_BEFORE );
	s->danger |= !right && whole && s->config_state == CONFIG_OTHER;
	if ( whole && ( !right || s->danger ) )
	{
		snprintf( s->why, sizeof( s->why ), "%s", *s->refuse ? s->refuse : "config.txt does not read back as written." );
		whole = false;
	}
	app->screen = whole ? SCREEN_END : SCREEN_FAILED;
}

enum wish app_key( struct app* app, enum key key )
{
	struct setup* s = &app->setup;
	switch ( app->screen )
	{
		case SCREEN_LOOK:
			if ( key == KEY_UP || key == KEY_DOWN )
			{
				setup_plan( s, key == KEY_DOWN );
			}
			else if ( key == KEY_YES && s->changes && !*s->blocked )
			{
				app->undoing = false;
				app->screen  = SCREEN_NOTES;
			}
			else if ( key == KEY_UNDO && can_undo( app ) )
			{
				app->screen = SCREEN_UNDO;
			}
			break;
		case SCREEN_REFUSED:
			if ( key == KEY_UNDO && can_undo( app ) )
			{
				app->screen = SCREEN_UNDO;
			}
			break;
		case SCREEN_CUT:
			if ( key == KEY_YES && s->can_finish )
			{
				work( app, setup_finish, false );
			}
			else if ( key == KEY_YES && s->phase == PHASE_EMPTY )
			{
				setup_undo( s, false );
				look( app );
			}
			else if ( key == KEY_UNDO || key == KEY_YES )
			{
				app->screen = SCREEN_UNDO;
			}
			break;
		case SCREEN_NOTES:
			if ( key == KEY_YES )
			{
				work( app, setup_install, false );
			}
			else if ( key == KEY_NO )
			{
				look( app );
			}
			return WISH_NONE;
		case SCREEN_UNDO:
			if ( key == KEY_YES )
			{
				work( app, NULL, true );
			}
			else if ( key == KEY_NO )
			{
				look( app );
			}
			return WISH_NONE;
		case SCREEN_WORK:
			return WISH_NONE;
		case SCREEN_END:
			if ( key == KEY_YES )
			{
				return WISH_RESTART;
			}
			break;
		case SCREEN_FAILED:
			if ( key == KEY_YES && can_undo( app ) )
			{
				app->screen = SCREEN_UNDO;
			}
			break;
	}
	return key == KEY_NO ? WISH_CLOSE : WISH_NONE;
}

static int say( uint32_t* to, int x, int y, int w, enum font font, uint32_t colour, const char* text, ... ) __attribute__( ( format( printf, 7, 8 ) ) );

// A paragraph. Returns the y below it.
static int say( uint32_t* to, int x, int y, int w, enum font font, uint32_t colour, const char* text, ... )
{
	char    line[600];
	va_list list;
	va_start( list, text );
	vsnprintf( line, sizeof( line ), text, list );
	va_end( list );
	return draw_paragraph( to, x, y, w, font, colour, line );
}

static void draw_line( const struct app* app, uint32_t* to )
{
	static const char* const install[PADS] = { "Check", "Warnings", "Install", "Restart" };
	static const char* const undo[PADS]    = { "Check", "Compare", "Undo", "Restart" };
	const char* const*       names         = app->undoing || app->screen == SCREEN_UNDO ? undo : install;
	const int                y             = 72;
	int                      reached       = LEFT + 8 + ( int )( app->line * PAD_STEP );
	draw_box( to, 0, y - 1, LEFT + 8 + ( PADS - 1 ) * PAD_STEP, 3, EDGE );
	draw_box( to, 0, y - 1, reached, 3, GOLD );
	for ( int i = 0; i < PADS; i++ )
	{
		int  x   = LEFT + 8 + i * PAD_STEP;
		bool lit = app->line > i - 0.02f, here = lit && app->line < i + 0.98f;
		draw_disc( to, x, y + 0.5f, 8, lit ? GOLD : EDGE );
		if ( !lit )
		{
			draw_disc( to, x, y + 0.5f, 4, MASK );
		}
		draw_text( to, x - 8, y - 45, PAD_STEP, HEAD, here ? SILK : DIM, names[i] );
	}
}

struct button
{
	const char *key, *does;
};

static void draw_buttons( const struct app* app, uint32_t* to, const char* yes, const char* no, const char* undo )
{
	const struct button list[] = { { app->cross_is_yes ? "X" : "O", yes }, { app->cross_is_yes ? "O" : "X", no }, { "SELECT", undo } };
	int                 x = LEFT, y = BOARD + BOARD_H + 18;
	for ( int i = 0; i < 3; i++ )
	{
		if ( list[i].does )
		{
			int w = text_width( HEAD, list[i].key ) + 16;
			draw_box( to, x, y, w, 32, EDGE );
			draw_box( to, x + 2, y + 2, w - 4, 28, MASK );
			draw_text( to, x + 8, y + 2, w, HEAD, SILK, list[i].key );
			draw_text( to, x + w + 10, y + 3, 400, BODY, SILK, list[i].does );
			x += w + 10 + text_width( BODY, list[i].does ) + 36;
		}
	}
}

// Picture and sound are installed, and VitaCompanion does not answer over the cable.
static bool off_the_cable( const struct setup* s )
{
	return s->usb == FS_MISSING && s->facts.part[STREAM].line && s->part[STREAM].state == PART_CURRENT;
}

static const char* set_state( const struct setup* s, enum part first, enum part last, char* line, int room )
{
	const struct pin* pin     = &pins[first];
	int               missing = 0, unlisted = 0, elsewhere = 0, off = 0;
	const char*       odd = NULL;
	for ( int i = first; i <= ( int )last; i++ )
	{
		missing += s->part[i].state == PART_MISSING;
		unlisted += !s->facts.part[i].line;
		off       = !s->facts.part[i].line && s->facts.part[i].off_line ? s->facts.part[i].off_line : off;
		elsewhere = s->facts.part[i].elsewhere ? i + 1 : elsewhere;
		if ( s->part[i].state == PART_OLDER )
		{
			snprintf( line, room, "%s, older than %s", s->part[i].version, pin->version );
			odd = line;
		}
		if ( s->part[i].state == PART_OTHER || s->part[i].state == PART_UNREADABLE )
		{
			odd = "a version this app does not know";
		}
	}
	int all = last - first + 1;
	if ( elsewhere && ( odd || !missing ) )
	{
		const char* version = s->part[elsewhere - 1].version;
		snprintf( line, room, "%s from line %d", version ? version : "unknown", s->facts.part[elsewhere - 1].line );
		return line;
	}
	if ( odd )
	{
		return odd;
	}
	if ( missing == all && unlisted == all )
	{
		return "not installed";
	}
	if ( missing )
	{
		return "not complete";
	}
	snprintf( line, room, off ? "%s, switched off in line %d" : unlisted                                  ? "%s, not in config.txt"
	                                                    : first == COMPANION_KERNEL && off_the_cable( s ) ? "%s, not on the cable"
	                                                                                                      : "%s",
	          pin->version,
	          off );
	return line;
}

static int draw_row( uint32_t* to, int y, const char* name, uint32_t colour, const char* value )
{
	draw_text( to, TEXT_X, y, 140, BODY, DIM, name );
	draw_text( to, TEXT_X + 148, y, 260, BODY, colour, value );
	return y + 28;
}

static void draw_look( const struct app* app, uint32_t* to )
{
	const struct setup* s     = &app->setup;
	const int           right = TEXT_X + 424, right_w = RIGHT - PAD - right;
	char                line[300];
	int                 y = BOARD + 16;
	draw_text( to, TEXT_X, y, 400, HEAD, SILK, "On this console" );
	y += 36;
	y = draw_row( to, y, "In use", SILK, "ur0:tai/config.txt" );
	y = draw_row( to, y, "VitaCompanion", SILK, set_state( s, COMPANION_KERNEL, COMPANION_USER, line, sizeof( line ) ) );
	y = draw_row( to, y, "vitastream", SILK, set_state( s, STREAM, STREAM, line, sizeof( line ) ) );
	snprintf( line, sizeof( line ), s->facts.rival_line ? "loaded in line %d" : "not loaded", s->facts.rival_line );
	y = draw_row( to, y, "udcd_uvc", SILK, line );
	snprintf( line, sizeof( line ), s->space < 0 ? "unknown" : "%d MB", ( int )( s->space >> 20 ) );
	y = draw_row( to, y, "Free on ur0:", SILK, line );
	if ( s->facts.bad_lines )
	{
		snprintf( line, sizeof( line ), "%d, first in line %d", s->facts.bad_lines, s->facts.first_bad );
		draw_row( to, y, "Wrong lines", SILK, line );
	}

	static const char* const names[] = { "Files and buttons", "Picture and sound too" };
	static const char* const what[]  = { "VitaCompanion %s", "VitaCompanion %s and vitastream %s" };
	y                                = BOARD + 230;
	for ( int i = 0; i < 2; i++ )
	{
		bool chosen = s->stream == i;
		draw_box( to, TEXT_X, y, 400, 58, chosen ? RAISED : DEEP );
		draw_box( to, TEXT_X, y, 4, 58, chosen ? GOLD : LINE );
		draw_text( to, TEXT_X + 18, y + 3, 370, HEAD, chosen ? SILK : DIM, names[i] );
		snprintf( line, sizeof( line ), what[i], pins[COMPANION_USER].version, pins[STREAM].version );
		draw_text( to, TEXT_X + 18, y + 31, 370, SMALL, DIM, line );
		y += 64;
	}

	y = BOARD + 16;
	draw_text( to, right, y, right_w - 24, HEAD, *s->blocked ? FAULT : SILK, *s->blocked ? "This cannot be installed" : s->changes ? "Changes"
	                                                                                                                               : "Nothing to change" );
	y += 36;
	if ( *s->blocked )
	{
		say( to, right, y, right_w, BODY, SILK, "%s", s->blocked );
		return;
	}
	if ( !s->changes )
	{
		y = say( to, right, y, right_w, BODY, SILK, *s->note ? "%s It stays, because this app changes only files in ur0:tai that it knows." : "Every plugin is there and config.txt loads it.", s->note );
		if ( off_the_cable( s ) )
		{
			say( to, right, y + 10, right_w, BODY, FAULT, "VitaCompanion does not use the cable, because ur0:tai/" USB_NAME " is not there. The choice \"%s\" adds it.", names[1] );
		}
		return;
	}
	bool files = false;
	for ( int i = 0; i <= PARTS; i++ )
	{
		if ( i < PARTS ? s->copy[i] : s->make_usb )
		{
			if ( !files )
			{
				draw_text( to, right, y, right_w, SMALL, DIM, "Files in ur0:tai" );
				y += 24;
				files = true;
			}
			const char* version = i < PARTS ? s->part[i].version : NULL;
			draw_text( to, right, y, 14, BODY, GOLD, "+" );
			draw_text( to, right + 18, y, 270, BODY, SILK, i < PARTS ? part_name[i] : USB_NAME );
			snprintf( line, sizeof( line ), version ? "for %s" : i < PARTS ? "new"
			                                                               : "new, empty",
			          version );
			draw_text( to, right + right_w - text_width( BODY, line ), y, 120, BODY, DIM, line );
			y += ROW;
		}
	}
	if ( s->make_usb && s->next_len == s->config_len )
	{
		say( to, right, y + 8, right_w, BODY, DIM, "VitaCompanion uses the cable only when " USB_NAME " is there." );
	}
	if ( s->next_len > s->config_len )
	{
		y += files ? 8 : 0;
		draw_text( to, right, y, right_w, SMALL, DIM, "Lines at the end of config.txt" );
		y += 24;
		for ( const char *at = s->next + s->config_len, *end = s->next + s->next_len; at < end; )
		{
			int len = strcspn( at, "\r\n" );
			len     = len < end - at ? len : end - at;
			if ( len )
			{
				snprintf( line, sizeof( line ), "%.*s", len, at );
				draw_text( to, right, y, 14, BODY, GOLD, "+" );
				draw_text( to, right + 18, y, right_w - 18, BODY, SILK, line );
				y += ROW;
			}
			at += len + 1;
		}
		for ( int i = 0; i < PARTS; i++ )
		{
			if ( s->line[i] && s->facts.part[i].off_line )
			{
				y = say( to, right, y + 4, right_w, SMALL, FAULT, "Line %d stays off with its #. The new line works.", s->facts.part[i].off_line );
				break;
			}
		}
	}
}

// What to do before a restart, when config.txt may be damaged.
static void draw_danger( const struct app* app, uint32_t* to, int y )
{
	static const char* const now[] = {
		[CONFIG_OTHER]      = "config.txt is neither the file of before nor the new one. It may be damaged, and then the next start can fail.",
		[CONFIG_EMPTY]      = "config.txt is empty now, and with an empty file the next start can fail.",
		[CONFIG_GONE]       = "There is no config.txt now. Without it, the next start can fail.",
		[CONFIG_UNREADABLE] = "config.txt cannot be read now. It may be damaged, and then the next start can fail.",
	};
	const struct setup* s     = &app->setup;
	const char*         state = now[s->config_state] ? now[s->config_state] : "So the app cannot tell whether config.txt is whole. If it is damaged, the next start can fail.";
	const char*         undo  = s->config_state == CONFIG_UNREADABLE ? " Undo works only when it can be read again." : " Undo writes the file of before again.";
	draw_text( to, TEXT_X, y, TEXT_W, HEAD, FAULT, "Do not restart the console yet" );
	y = say( to, TEXT_X, y + 34, TEXT_W, BODY, SILK, "%s%s", state, s->before_len < 0 ? "" : undo ) + 8;
	if ( s->before_len >= 0 )
	{
		say( to, TEXT_X, y, TEXT_W, BODY, DIM, "By hand, in VitaShell, in the folder ur0:tai: %srename %s to config.txt.", s->config_state == CONFIG_GONE ? "" : "rename config.txt to config-bad.txt, then ", s->last.backup );
	}
	else if ( *s->last.backup )
	{
		say( to, TEXT_X, y, TEXT_W, BODY, DIM, "Its backup %s does not read back as written. In VitaShell, open both files in ur0:tai. The one with every line of before has to be config.txt.", s->last.backup );
	}
	else
	{
		y = say( to, TEXT_X, y, TEXT_W, BODY, DIM, "%s a good copy to config.txt. The copies of this app have a date in the name: config-DATE-TIME.txt.", s->config_state == CONFIG_GONE ? "In VitaShell, in the folder ur0:tai: rename" : "In VitaShell, open ur0:tai/config.txt. If a line of before is not there, rename the file to config-bad.txt, then rename" );
	}
	if ( s->phase == PHASE_UNKNOWN )
	{
		say( to, TEXT_X, y + 8, TEXT_W, BODY, SILK, "When config.txt is right, rename vita-setup-%d.txt to setup-bad.txt. Then this app works again.", s->last.number );
	}
}

static void draw_refused( const struct app* app, uint32_t* to )
{
	int  y      = BOARD + 24;
	bool danger = !app->refusal && app->setup.danger;
	draw_text( to, TEXT_X, y, TEXT_W, TITLE, danger ? FAULT : SILK, danger ? "config.txt may need a repair" : "Nothing was changed" );
	y = say( to, TEXT_X, y + 56, TEXT_W, BODY, SILK, "%s", app->refusal ? app->refusal : app->setup.refuse );
	if ( danger )
	{
		draw_danger( app, to, y + 14 );
	}
	else if ( !app->refusal )
	{
		say( to, TEXT_X, y + 14, TEXT_W, BODY, DIM, "This app does not repair the settings of taiHEN. It works again when the cause is gone." );
	}
}

static void draw_cut( const struct app* app, uint32_t* to )
{
	const struct setup*  s = &app->setup;
	const struct record* r = &s->last;
	int                  y = BOARD + 24;
	draw_text( to, TEXT_X, y, TEXT_W, TITLE, SILK, "The last run was cut" );
	y += 56;
	if ( s->phase == PHASE_EMPTY )
	{
		y = say( to, TEXT_X, y, TEXT_W, BODY, SILK, "Its note vita-setup-%d.txt is not complete. The app writes that note before it changes anything else.", r->number );
		if ( s->danger )
		{
			draw_danger( app, to, y + 14 );
		}
		return;
	}
	y = say( to, TEXT_X, y, TEXT_W, BODY, SILK, s->phase == PHASE_UNDO ? "It stopped in the middle of an undo." : "It stopped in the middle of an install." ) + 10;
	if ( s->danger )
	{
		draw_danger( app, to, y );
		return;
	}
	static const char* const config[] = { "the file of before", "every line of before, and a part of the new ones", "has the new lines" };
	draw_text( to, TEXT_X, y, 280, BODY, DIM, "config.txt" );
	draw_text( to, TEXT_X + 290, y, TEXT_W - 290, BODY, SILK, config[s->config_state] );
	y += 28;
	for ( int i = 0; i < PARTS; i++ )
	{
		if ( *r->file[i].hash )
		{
			const char* hash = s->part[i].hash;
			const char* file = s->part[i].state == PART_MISSING ? "not there" : s->part[i].state == PART_UNREADABLE ? "cannot be read"
			                                                          : strcmp( hash, r->file[i].hash ) == 0        ? "copied and checked"
			                                                          : strcmp( hash, r->file[i].before ) == 0      ? "the file of before"
			                                                                                                        : "another file";
			draw_text( to, TEXT_X, y, 280, BODY, DIM, part_name[i] );
			draw_text( to, TEXT_X + 290, y, TEXT_W - 290, BODY, SILK, file );
			y += 28;
		}
	}
	if ( r->usb )
	{
		draw_text( to, TEXT_X, y, 280, BODY, DIM, USB_NAME );
		draw_text( to, TEXT_X + 290, y, TEXT_W - 290, BODY, SILK, s->usb == FS_MISSING ? "not there" : s->usb < 0 ? "cannot be read"
		                                                                                       : s->usb           ? "not empty any more"
		                                                                                                          : "there" );
		y += 28;
	}
	if ( s->phase == PHASE_CUT && s->can_finish )
	{
		say( to, TEXT_X, y + 14, TEXT_W, BODY, DIM, "Finish goes on from here. Undo puts back what was there before." );
	}
	else if ( s->phase == PHASE_CUT )
	{
		say( to, TEXT_X, y + 14, TEXT_W, BODY, DIM, "This version of the app cannot finish it, only undo it." );
	}
}

static void draw_notes( const struct app* app, uint32_t* to )
{
	const struct config_facts* facts = &app->setup.facts;
	int                        y     = BOARD + 20;
	draw_text( to, TEXT_X, y, TEXT_W, HEAD, FAULT, "VitaCompanion has no password" );
	y = say( to, TEXT_X, y + 34, TEXT_W, BODY, SILK, "Anybody in its network can read and change files and press buttons. Use only a trusted one." );
	y += 10;
	draw_text( to, TEXT_X, y, TEXT_W, HEAD, FAULT, "It takes memory from the home screen" );
	y = say( to, TEXT_X, y + 34, TEXT_W, BODY, SILK, "Every plugin under *main does. With too many of them, the PIN screen stops working on some consoles. The way back is to hold L while the console starts: then no plugin loads." );
	y += 10;
	if ( app->setup.stream )
	{
		draw_text( to, TEXT_X, y, TEXT_W, HEAD, FAULT, "The plugins take the cable: Content Manager cannot use it any more" );
		y += 44;
	}
	if ( facts->mount_line )
	{
		draw_text( to, TEXT_X, y, TEXT_W, HEAD, FAULT, "With L held, a card is absent" );
		say( to, TEXT_X, y + 34, TEXT_W, BODY, SILK, "Line %d of config.txt mounts it with %s. Its apps are absent then, and Vita Setup and VitaShell may be among them. The way back needs a VitaShell on the official memory card or the internal storage.", facts->mount_line, facts->mount );
		return;
	}
	bool lines = app->setup.next_len > app->setup.config_len;
	say( to, TEXT_X, y, TEXT_W, BODY, DIM, lines ? "The files are copied and checked first. Then config.txt gets a backup and its new lines. Nothing outside ur0:tai changes." : "config.txt stays as it is. Nothing outside ur0:tai changes." );
}

int app_only_in( const char* a, int a_len, const char* b, int b_len, char out[DIFF_LINES][100] )
{
	struct config_reader one = { a, a + a_len, 1 };
	struct line          line, other;
	int                  found = 0;
	while ( config_next( &one, &line ) )
	{
		// The n-th copy of a line is missing when `b` has fewer than n.
		int copies = 0;
		for ( struct config_reader again = { a, a + a_len, 1 }; config_next( &again, &other ) && again.at <= one.at; )
		{
			copies += other.kind == line.kind && other.len == line.len && memcmp( other.text, line.text, line.len ) == 0;
		}
		for ( struct config_reader two = { b, b + b_len, 1 }; config_next( &two, &other ); )
		{
			copies -= other.kind == line.kind && other.len == line.len && memcmp( other.text, line.text, line.len ) == 0;
		}
		if ( line.len && copies > 0 )
		{
			if ( found < DIFF_LINES )
			{
				snprintf( out[found], sizeof( *out ), "%s%.*s", line.kind == LINE_SECTION ? "*" : line.kind == LINE_HALT ? "*!"
				                                                                                                         : "",
				          line.len,
				          line.text );
			}
			found++;
		}
	}
	return found;
}

static void draw_undo( const struct app* app, uint32_t* to )
{
	const struct setup*  s = &app->setup;
	const struct record* r = &s->last;
	int                  y = BOARD + 20;
	draw_text( to, TEXT_X, y, TEXT_W, HEAD, SILK, "Undo the last install" );
	y += 38;
	if ( *r->backup )
	{
		draw_text( to, TEXT_X, y, 150, BODY, DIM, "Put back" );
		draw_text( to, TEXT_X + 110, y, TEXT_W - 110, BODY, SILK, "config.txt, from" );
		draw_text( to, TEXT_X + 110 + text_width( BODY, "config.txt, from " ), y, 500, BODY, SILK, r->backup );
		y += ROW;
	}
	for ( int i = 0; i < PARTS; i++ )
	{
		if ( *r->file[i].hash )
		{
			draw_text( to, TEXT_X, y, 150, BODY, DIM, *r->file[i].before ? "Put back" : "Remove" );
			draw_text( to, TEXT_X + 110, y, TEXT_W - 110, BODY, SILK, part_name[i] );
			if ( *r->file[i].before )
			{
				draw_text( to, TEXT_X + 110 + text_width( BODY, part_name[i] ) + 10, y, 300, BODY, DIM, "of before" );
			}
			y += ROW;
		}
	}
	if ( r->usb && s->usb != FS_MISSING )
	{
		draw_text( to, TEXT_X, y, 150, BODY, DIM, s->usb > 0 ? "Keep" : "Remove" );
		draw_text( to, TEXT_X + 110, y, TEXT_W - 110, BODY, SILK, s->usb > 0 ? USB_NAME ", because it is not empty any more" : USB_NAME );
		y += ROW;
	}
	y += 8;
	static const char* const config[] = {
		[CONFIG_BEFORE]     = "config.txt is the file of before.",
		[CONFIG_PART]       = "config.txt has every line of before, and a part of the new ones.",
		[CONFIG_NEW]        = "config.txt is as the install left it.",
		[CONFIG_EMPTY]      = "config.txt is empty now.",
		[CONFIG_GONE]       = "There is no config.txt now.",
		[CONFIG_UNREADABLE] = "config.txt cannot be read now.",
	};
	if ( s->config_state != CONFIG_OTHER )
	{
		say( to, TEXT_X, y, TEXT_W, BODY, DIM, "%s A plugin file that something else changed stays.", config[s->config_state] );
		return;
	}
	if ( s->before_len < 0 )
	{
		say( to, TEXT_X, y, TEXT_W, BODY, FAULT, "The backup is gone or was changed, so the app cannot undo this. The new lines are at the end of config.txt." );
		return;
	}
	static char gone[DIFF_LINES][100], back[DIFF_LINES][100];
	int         lost  = app_only_in( s->config, s->config_len, s->after, s->after_len, gone );
	int         found = app_only_in( s->before, s->before_len, s->config, s->config_len, back );
	draw_text( to, TEXT_X, y, TEXT_W, HEAD, FAULT, s->phase == PHASE_DONE ? "config.txt was changed after the install" : "config.txt is neither the file of before nor the new one" );
	y += 34;
	const char* const heads[] = { "These lines go away", "These lines come back" };
	for ( int side = 0; side < 2; side++ )
	{
		int count = side ? found : lost, x = TEXT_X + side * ( TEXT_W / 2 + 8 ), line_y = y + 24, w = TEXT_W / 2 - 8;
		say( to, x, y, w, SMALL, DIM, count > DIFF_LINES ? "%s, and %d more" : "%s", heads[side], count - DIFF_LINES );
		for ( int i = 0; i < count && i < DIFF_LINES; i++ )
		{
			draw_text( to, x, line_y, 14, BODY, side ? GOLD : FAULT, side ? "+" : "-" );
			draw_text( to, x + 18, line_y, w - 18, BODY, SILK, side ? back[i] : gone[i] );
			line_y += ROW;
		}
		if ( !count )
		{
			draw_text( to, x, line_y, w, BODY, SILK, "none" );
		}
	}
	draw_text( to, TEXT_X, BOARD + BOARD_H - 28, TEXT_W, SMALL, DIM, "A copy of the present file is kept, with the date in its name." );
}

static void draw_log( const struct app* app, uint32_t* to, int y )
{
	for ( int i = 0; i < app->logged; i++ )
	{
		int  column = i / 6, row = i % 6;
		bool now = i == app->logged - 1;
		draw_disc( to, TEXT_X + 6 + column * 400, y + row * 30 + 14, 5, now && app->screen == SCREEN_WORK ? GOLD : now && app->screen == SCREEN_FAILED ? FAULT
		                                                                                                                                               : EDGE );
		draw_text( to, TEXT_X + 24 + column * 400, y + row * 30, 360, BODY, now ? SILK : DIM, app->log[i] );
	}
}

static void draw_work( const struct app* app, uint32_t* to )
{
	int y = BOARD + 24;
	draw_text( to, TEXT_X, y, TEXT_W, TITLE, SILK, app->undoing ? "Undo" : "Install" );
	draw_log( app, to, y + 60 );
	draw_text( to, TEXT_X, BOARD + BOARD_H - 46, TEXT_W, BODY, DIM, "The console must stay on until this is done." );
}

static void draw_failed( const struct app* app, uint32_t* to )
{
	const struct setup* s = &app->setup;
	int                 y = BOARD + 24;
	draw_text( to, TEXT_X, y, TEXT_W, TITLE, FAULT, "Stopped" );
	y = say( to, TEXT_X, y + 56, TEXT_W, BODY, SILK, "%s", s->why ) + 14;
	if ( s->danger )
	{
		draw_danger( app, to, y );
		return;
	}
	static const char* const config[] = {
		[CONFIG_BEFORE] = "config.txt was read again: it is the file of before.",
		[CONFIG_PART]   = "config.txt was read again: it has every line of before, and a part of the new ones.",
		[CONFIG_NEW]    = "config.txt was read again: it has the new lines.",
		[CONFIG_OTHER]  = "config.txt was read again: something else changed it after the last install.",
	};
	if ( s->phase == PHASE_NONE )
	{
		say( to, TEXT_X, y, TEXT_W, BODY, DIM, app->undoing ? "No install is on record any more. Each backup of config.txt stays in ur0:tai." : "No install is on record. The app writes its record before anything else, so nothing was changed." );
		return;
	}
	if ( *s->last.backup )
	{
		y = say( to, TEXT_X, y, TEXT_W, BODY, SILK, "%s", config[s->config_state] ) + 14;
	}
	say( to, TEXT_X, y, TEXT_W, BODY, DIM, s->phase == PHASE_DONE ? "The last install on record is complete, and Undo puts back what was there before it." : "Undo puts back what was there before. The next start of this app offers it again." );
}

static void draw_end( const struct app* app, uint32_t* to )
{
	const struct setup* s    = &app->setup;
	const char*         note = s->no_sync ? " The storage did not confirm every change: do not cut the power before the restart." : "";
	int                 y    = BOARD + 24;
	draw_text( to, TEXT_X, y, TEXT_W, TITLE, SILK, app->undoing ? "Undone" : "Installed" );
	y += 56;
	if ( app->undoing )
	{
		y = say( to, TEXT_X, y, TEXT_W, BODY, SILK, "config.txt is as before the install. The next start of the console uses it.%s", note );
		if ( *s->kept )
		{
			y = say( to, TEXT_X, y + 10, TEXT_W, BODY, DIM, "The changed file is kept as ur0:tai/%s.", s->kept );
		}
		if ( *s->why )
		{
			say( to, TEXT_X, y + 10, TEXT_W, BODY, FAULT, "%s", s->why );
		}
		return;
	}
	y = say( to, TEXT_X, y, TEXT_W, BODY, SILK, "The plugins load at the next start of the console.%s Without Enso, the exploit has to run again.%s", s->last.usb && !s->no_sync ? " VitaCompanion uses the cable 15 seconds later." : "", note );
	y += 14;
	draw_text( to, TEXT_X, y, TEXT_W, HEAD, FAULT, "If the console does not start as usual" );
	y = say( to, TEXT_X, y + 34, TEXT_W, BODY, SILK, "Switch it off, then hold L while it starts, until the home screen is there. No plugin loads then. Start Vita Setup and press SELECT to undo." );
	y = say( to, TEXT_X, y + 6, TEXT_W, BODY, SILK, "A card that a line of config.txt mounts, such as SD2Vita with StorageMgr, is absent then, with every app on it. That needs a VitaShell on the official memory card or the internal storage." );
	if ( *s->last.backup )
	{
		say( to, TEXT_X, y + 6, TEXT_W, BODY, DIM, "By hand, in VitaShell: remove the new lines at the end of ur0:tai/config.txt. The file of before is %s.", s->last.backup );
	}
}

void app_draw( const struct app* app, uint32_t* to )
{
	const struct setup* s    = &app->setup;
	const char*         undo = can_undo( app ) ? "Undo the last install" : NULL;
	draw_box( to, 0, 0, SCREEN_W, SCREEN_H, MASK );
	draw_line( app, to );
	draw_board( to, LEFT, BOARD, RIGHT - LEFT, BOARD_H, 36, DEEP, MASK );
	draw_text( to, RIGHT - text_width( SMALL, "Vita Setup " VERSION ), BOARD + BOARD_H + 24, 300, SMALL, DIM, "Vita Setup " VERSION );
	switch ( app->screen )
	{
		case SCREEN_LOOK:
			draw_look( app, to );
			draw_buttons( app, to, s->changes && !*s->blocked ? "Continue" : NULL, "Close", undo );
			break;
		case SCREEN_REFUSED:
			draw_refused( app, to );
			draw_buttons( app, to, NULL, "Close", undo );
			break;
		case SCREEN_CUT:
			draw_cut( app, to );
			draw_buttons( app, to, s->phase == PHASE_EMPTY ? "Remove it" : s->can_finish ? "Finish"
			                                                                             : "Undo",
			              "Close",
			              s->can_finish ? "Undo" : NULL );
			break;
		case SCREEN_NOTES:
			draw_notes( app, to );
			draw_buttons( app, to, "Install", "Back", NULL );
			break;
		case SCREEN_UNDO:
			draw_undo( app, to );
			draw_buttons( app, to, "Undo", "Back", NULL );
			break;
		case SCREEN_WORK:
			draw_work( app, to );
			break;
		case SCREEN_END:
			draw_end( app, to );
			draw_buttons( app, to, "Restart now", "Close", NULL );
			break;
		case SCREEN_FAILED:
			draw_failed( app, to );
			draw_buttons( app, to, undo ? "Undo" : NULL, "Close", NULL );
			break;
	}
}
