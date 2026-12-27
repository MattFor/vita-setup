// Drawing into a plain picture in memory, so that the console and the tests show the same screens.
#pragma once

#include <stdint.h>

enum
{
	SCREEN_W = 960,
	SCREEN_H = 544,
};

// The colours of vita.mattfor.com. Gold means one thing: live or chosen.
#define RGB( hex ) ( 0xFF000000u | ( ( hex ) & 0xFF ) << 16 | ( ( hex ) & 0xFF00 ) | ( ( hex ) >> 16 & 0xFF ) )
#define MASK RGB( 0x0f2a2eu )
#define DEEP RGB( 0x0a1e21u )
#define RAISED RGB( 0x17393eu )
#define LINE RGB( 0x2b555bu )
#define EDGE RGB( 0x4c868du )
#define SILK RGB( 0xe8efeau )
#define DIM RGB( 0x9db6b4u )
#define GOLD RGB( 0xe2b253u )
#define FAULT RGB( 0xff8a73u )

enum font
{
	SMALL,
	BODY,
	HEAD,
	TITLE,
	FONTS,
};

// Pixels are R, G, B, A in memory.
void draw_box( uint32_t* to, int x, int y, int w, int h, uint32_t colour );
void draw_disc( uint32_t* to, float x, float y, float radius, uint32_t colour );
// A box with its upper right corner cut off.
void draw_board( uint32_t* to, int x, int y, int w, int h, int cut, uint32_t colour, uint32_t around );
int  text_height( enum font font );
int  text_width( enum font font, const char* text );
// One line. Text that is wider than `max` ends in three dots.
void draw_text( uint32_t* to, int x, int y, int max, enum font font, uint32_t colour, const char* text );
// As many lines as it takes. Returns the y below them.
int draw_paragraph( uint32_t* to, int x, int y, int w, enum font font, uint32_t colour, const char* text );
