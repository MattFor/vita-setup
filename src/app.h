// The screens and the way between them. Portable: src/main.c feeds it buttons and shows its pictures.
#pragma once

#include "setup.h"

enum screen
{
	SCREEN_LOOK,
	SCREEN_REFUSED,
	SCREEN_CUT,
	SCREEN_NOTES,
	SCREEN_UNDO,
	SCREEN_WORK,
	SCREEN_END,
	SCREEN_FAILED,
};

enum key
{
	KEY_YES,
	KEY_NO,
	KEY_UP,
	KEY_DOWN,
	KEY_UNDO,
};

enum wish
{
	WISH_NONE,
	WISH_CLOSE,
	WISH_RESTART,
};

struct app
{
	struct setup setup;
	enum screen  screen;
	const char*  refusal; // from the platform, before anything is read
	bool         stream;  // the second choice
	bool         cross_is_yes;
	bool         undoing;
	char         log[12][40]; // the steps of the work so far
	int          logged;
	float        line;           // how far the line is lit, in pads
	void ( *show )( void* ctx ); // shows the screen while the app works
	void* show_ctx;
};

void      app_start( struct app* app );
enum wish app_key( struct app* app, enum key key );
// Moves the line on by one frame. Returns whether the picture changed.
bool app_move( struct app* app );
void app_draw( const struct app* app, uint32_t* to );

enum
{
	DIFF_LINES = 4,
};

// Counts the lines of `a` that `b` does not have, and writes the first ones to `out`.
int app_only_in( const char* a, int a_len, const char* b, int b_len, char out[DIFF_LINES][100] );
