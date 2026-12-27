// What is on the console, what an install would change, and the install itself. Portable: the console is behind `struct fs`.
#pragma once

#include "config.h"

// VitaCompanion uses the cable by itself only when this file is in ur0:tai (its src/usb.c, AUTO_FILE). It is empty.
#define USB_NAME "vitacompanion_usb.txt"

enum
{
	FS_MISSING = -1, // no such file
	FS_EXISTS  = -2, // the name is taken
	FS_FULL    = -3,
	FS_ERROR   = -4,
};

// Each call opens and closes the file. What `create` and `write` wrote is on the storage when they return. `sync` brings
// the changes of the folder there too.
struct fs
{
	void* ctx;
	int ( *read )( void* ctx, const char* path, uint32_t at, void* to, uint32_t len ); // bytes read; fewer only at the end
	int ( *create )( void* ctx, const char* path );                                    // refuses a name that exists
	int ( *write )( void* ctx, const char* path, uint32_t at, const void* from, uint32_t len );
	int ( *resize )( void* ctx, const char* path, uint32_t len );
	int ( *rename )( void* ctx, const char* from, const char* to ); // refuses a name that exists
	int ( *remove )( void* ctx, const char* path );
	int ( *sync )( void* ctx );
	int64_t ( *space )( void* ctx ); // free bytes of ur0:
};

struct pin
{
	const char* version;
	uint32_t    size;
	char        hash[65];
};

struct older
{
	enum part   part;
	const char* version;
	char        hash[65];
};

// From plugins.lock.json, by tools/plugins.py.
extern const struct pin   pins[PARTS];
extern const struct older olders[];
extern const int          older_count;

enum part_state
{
	PART_MISSING,
	PART_OLDER,
	PART_CURRENT,
	PART_OTHER,
	PART_UNREADABLE,
};

// One install, as its file ur0:tai/vita-setup-N.txt describes it.
struct record
{
	int  number;     // 0: there is none
	char backup[48]; // the name of the backup, empty when config.txt stays
	char old_config[65], new_config[65];
	bool line[PARTS]; // config.txt gets a line
	struct
	{
		char hash[65];   // empty: not part of this install
		char before[65]; // the file that was there, or empty
	} file[PARTS];
	bool usb; // the install makes USB_NAME, because it was not there
	bool ready, done, undo;
};

enum phase
{
	PHASE_NONE,    // no install on record
	PHASE_DONE,    // the last install is complete and can be undone
	PHASE_EMPTY,   // cut before anything changed
	PHASE_CUT,     // cut in the middle of an install
	PHASE_UNDO,    // cut in the middle of an undo
	PHASE_UNKNOWN, // there is a record, and it cannot be read or understood
};

// What config.txt holds, as it was read, measured against the last install on record.
enum config_state
{
	CONFIG_BEFORE, // the file of before, or an install that leaves config.txt alone
	CONFIG_PART,   // every line of before, and a part of the new ones
	CONFIG_NEW,
	CONFIG_OTHER, // none of these: something else changed it, or it is damaged
	CONFIG_EMPTY, // no byte in it: for taiHEN as bad as no file
	CONFIG_GONE,
	CONFIG_UNREADABLE,
};

struct setup
{
	const struct fs* fs;
	char             stamp[24]; // date and time for the name of a backup
	void ( *step )( void* ctx, const char* verb, const char* name );
	void* step_ctx;

	// What `setup_look` found.
	char                refuse[200]; // why nothing can be installed, or empty
	char                config[CONFIG_ROOM];
	int                 config_len;
	struct config_facts facts;
	struct
	{
		enum part_state state;
		const char*     version; // NULL when the file is missing or unknown
		char            hash[65];
	} part[PARTS];
	int               usb; // USB_NAME: FS_MISSING, FS_ERROR, 0 when it is empty, 1 when something is in it
	int64_t           space;
	struct record     last;
	enum phase        phase;
	enum config_state config_state;
	bool              no_sync; // the console does not confirm a sync
	bool              danger;  // config.txt may be damaged, so the next start of the console may fail
	bool              can_finish;
	char              before[CONFIG_ROOM]; // config.txt before the last install, from the backup
	int               before_len;          // -1: the backup is gone or was changed
	char              after[CONFIG_ROOM];  // the same with the lines of the last install
	int               after_len;

	// What `setup_plan` decided.
	bool stream;       // the choice: vitastream too
	char blocked[240]; // why this choice cannot be installed, or empty
	char note[240];    // what stays as it is although this app would have it otherwise, or empty
	bool copy[PARTS], line[PARTS];
	bool make_usb;
	int  changes;
	char next[CONFIG_ROOM];
	int  next_len;

	char why[240]; // what went wrong, or what `setup_undo` left alone
	char kept[48]; // the copy that `setup_undo` made of a changed config.txt
};

void setup_look( struct setup* s );
void setup_plan( struct setup* s, bool stream );

// These return false with the reason in `why`. All can be repeated after a cut.
bool setup_install( struct setup* s );
bool setup_finish( struct setup* s );
bool setup_undo( struct setup* s, bool even_if_changed );
