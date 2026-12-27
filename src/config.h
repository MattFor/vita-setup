// taiHEN's config.txt: what it loads, and new lines at its end. Portable, no console calls.
#pragma once

#include <stdbool.h>
#include <stdint.h>

enum
{
	CONFIG_MAX  = 1 << 20, // a real one has a few KiB
	CONFIG_ROOM = CONFIG_MAX + 4096,
	LINE_BYTES  = 256, // taiHEN stops reading at a line of this many bytes
};

enum part
{
	COMPANION_KERNEL,
	COMPANION_USER,
	STREAM,
	PARTS,
};

extern const char* const part_name[PARTS];

enum line_kind
{
	LINE_SECTION,
	LINE_HALT, // *!NAME: taiHEN reads no further for that title
	LINE_PATH,
	LINE_COMMENT,
	LINE_BROKEN, // not UTF-8
	LINE_END,    // taiHEN reads nothing from here on
};

struct line
{
	enum line_kind kind;
	int            number;
	const char*    text; // without the spaces around it, and without * or *!
	int            len;
};

struct config_reader
{
	const char *at, *end;
	int         number;
};

bool config_next( struct config_reader* reader, struct line* line );

struct config_facts
{
	const char* unclear; // why the file is not understood, or NULL
	int         unclear_line;
	int         bad_lines; // lines that taiHEN cannot use
	int         first_bad;
	struct
	{
		int  line;       // 0: no line loads it
		int  off_line;   // a line that has it behind a #
		int  wrong_line; // a line of another section that loads it
		bool elsewhere;  // the line names another place than ur0:tai
		bool halted;     // a *! ends the file for its section
		char path[LINE_BYTES];
	} part[PARTS];
	int  rival_line; // udcd_uvc, or another build of vitastream
	char rival[LINE_BYTES];
	int  mount_line; // a plugin that mounts a card
	char mount[LINE_BYTES];
	char last_section[LINE_BYTES];
	bool crlf;
	bool open_end; // the last line has no line end
};

void config_look( const char* text, int len, struct config_facts* facts );

// Whether taiHEN can use the line, by the rules of `vita check-config`. `section` is NULL above the first section.
bool config_line_ok( const struct line* line, const char* section, int section_len );

// Writes the old text and a line for each wanted part to `out`, which has CONFIG_ROOM bytes. Returns the length.
int config_add( const char* old, int len, const bool want[PARTS], char* out );
