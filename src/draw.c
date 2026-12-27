#include "draw.h"

#include <math.h>
#include <string.h>

__asm__( ".section .rodata\n.balign 4\n.global font_data\nfont_data:\n.incbin \"assets/font.bin\"\n.byte 0\n.previous\n" );
extern const uint8_t font_data[];

struct glyph
{
	uint8_t  w, h;
	int8_t   left, top;
	uint16_t advance;
};

struct face
{
	int            height;
	const uint8_t* glyphs;
	const uint8_t* pixels[95];
};

static struct face faces[FONTS];

static struct glyph glyph_of( const struct face* face, char c, int* number )
{
	*number           = c >= ' ' && c <= '~' ? c - ' ' : '?' - ' ';
	const uint8_t* at = face->glyphs + 6 * *number;
	return ( struct glyph ){ at[0], at[1], ( int8_t )at[2], ( int8_t )at[3], at[4] | at[5] << 8 };
}

static const struct face* face_of( enum font font )
{
	const uint8_t* at = font_data;
	for ( int i = 0; !faces[FONTS - 1].glyphs && i < FONTS; i++ )
	{
		uint32_t     size     = at[2] | at[3] << 8 | at[4] << 16 | ( uint32_t )at[5] << 24;
		struct face* face     = &faces[i];
		face->height          = at[0] | at[1] << 8;
		face->glyphs          = at + 6;
		const uint8_t* pixels = face->glyphs + 6 * 95;
		at                    = pixels + size;
		for ( int c = 0; c < 95; c++ )
		{
			face->pixels[c] = pixels;
			pixels += face->glyphs[6 * c] * face->glyphs[6 * c + 1];
		}
	}
	return &faces[font];
}

static uint32_t blend( uint32_t under, uint32_t over, uint32_t part )
{
	uint32_t odd  = ( ( under & 0xFF00FF ) * ( 255 - part ) + ( over & 0xFF00FF ) * part + 0x800080 ) >> 8 & 0xFF00FF;
	uint32_t even = ( ( under >> 8 & 0xFF ) * ( 255 - part ) + ( over >> 8 & 0xFF ) * part + 0x80 ) & 0xFF00;
	return part == 255 ? over : 0xFF000000 | odd | even;
}

static void dot( uint32_t* to, int x, int y, uint32_t colour, float part )
{
	if ( x >= 0 && x < SCREEN_W && y >= 0 && y < SCREEN_H && part > 0 )
	{
		uint32_t* at = to + y * SCREEN_W + x;
		*at          = blend( *at, colour, part >= 1 ? 255 : ( uint32_t )( part * 255 ) );
	}
}

void draw_box( uint32_t* to, int x, int y, int w, int h, uint32_t colour )
{
	int right = x + w < SCREEN_W ? x + w : SCREEN_W, end = y + h < SCREEN_H ? y + h : SCREEN_H;
	for ( int row = y < 0 ? 0 : y; row < end; row++ )
	{
		for ( int column = x < 0 ? 0 : x; column < right; column++ )
		{
			to[row * SCREEN_W + column] = colour;
		}
	}
}

void draw_disc( uint32_t* to, float x, float y, float radius, uint32_t colour )
{
	for ( int row = y - radius - 1; row <= y + radius + 1; row++ )
	{
		for ( int column = x - radius - 1; column <= x + radius + 1; column++ )
		{
			float dx = column + 0.5f - x, dy = row + 0.5f - y;
			dot( to, column, row, colour, radius + 0.5f - sqrtf( dx * dx + dy * dy ) );
		}
	}
}

void draw_board( uint32_t* to, int x, int y, int w, int h, int cut, uint32_t colour, uint32_t around )
{
	draw_box( to, x, y, w, h, colour );
	for ( int row = 0; row < cut; row++ )
	{
		draw_box( to, x + w - cut + row + 1, y + row, cut - row - 1, 1, around );
		dot( to, x + w - cut + row, y + row, around, 0.5f );
	}
}

int text_height( enum font font )
{
	return face_of( font )->height;
}

static int width_of( enum font font, const char* text, int len )
{
	const struct face* face  = face_of( font );
	int                width = 0, number;
	for ( int i = 0; i < len; i++ )
	{
		width += glyph_of( face, text[i], &number ).advance;
	}
	return ( width + 63 ) / 64;
}

int text_width( enum font font, const char* text )
{
	return width_of( font, text, strlen( text ) );
}

static int put_text( uint32_t* to, int x, int y, enum font font, uint32_t colour, const char* text, int len )
{
	const struct face* face = face_of( font );
	int                pen  = x * 64;
	for ( int i = 0; i < len; i++ )
	{
		int            number;
		struct glyph   glyph = glyph_of( face, text[i], &number );
		const uint8_t* from  = face->pixels[number];
		int            left = ( pen + 32 ) / 64 + glyph.left, top = y + glyph.top;
		for ( int row = 0; row < glyph.h; row++ )
		{
			for ( int column = 0; column < glyph.w; column++, from++ )
			{
				int at_x = left + column, at_y = top + row;
				if ( *from && at_x >= 0 && at_x < SCREEN_W && at_y >= 0 && at_y < SCREEN_H )
				{
					uint32_t* at = to + at_y * SCREEN_W + at_x;
					*at          = blend( *at, colour, *from );
				}
			}
		}
		pen += glyph.advance;
	}
	return ( pen + 63 ) / 64;
}

void draw_text( uint32_t* to, int x, int y, int max, enum font font, uint32_t colour, const char* text )
{
	int len = strlen( text );
	if ( width_of( font, text, len ) <= max )
	{
		put_text( to, x, y, font, colour, text, len );
		return;
	}
	int dots = width_of( font, "...", 3 );
	while ( len && width_of( font, text, len ) + dots > max )
	{
		len--;
	}
	put_text( to, put_text( to, x, y, font, colour, text, len ), y, font, colour, "...", 3 );
}

int draw_paragraph( uint32_t* to, int x, int y, int w, enum font font, uint32_t colour, const char* text )
{
	while ( *text )
	{
		if ( *text == '\n' )
		{
			y += text_height( font ) / 2;
			text++;
			continue;
		}
		int fits = 0, len = 0;
		// Up to the last space that fits. A word that is too long for the line is broken.
		for ( ;; )
		{
			int next = len + ( text[len] == ' ' );
			while ( text[next] && text[next] != ' ' && text[next] != '\n' )
			{
				next++;
			}
			if ( width_of( font, text, next ) > w )
			{
				break;
			}
			fits = len = next;
			if ( !text[len] || text[len] == '\n' )
			{
				break;
			}
		}
		while ( !fits || ( !len && width_of( font, text, fits + 1 ) <= w ) )
		{
			fits++;
		}
		put_text( to, x, y, font, colour, text, fits );
		y += text_height( font );
		text += fits;
		text += *text == ' ' || *text == '\n';
	}
	return y;
}
