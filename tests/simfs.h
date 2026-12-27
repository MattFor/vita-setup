// A console's storage in memory: refuses a rename onto an existing name, cuts the power, runs full, fails to read.
#pragma once

#include "../src/setup.h"

#include <stdlib.h>
#include <string.h>
#include <strings.h>

enum
{
	SIM_FILES = 40,
	SIM_ENTRY = 32, // the bytes that a new name takes
};

enum cut
{
	CUT_BEFORE, // the call never came to the storage
	CUT_AFTER,  // it did, and nothing after it
	CUT_SHORT,  // a write: one byte came
	CUT_HALF,   // a write: half of the bytes
	CUT_ALMOST, // a write: all but one byte
	CUT_ZEROS,  // a write: the file has its new length, and zeros in place of new data
	CUT_LATE,   // a write: the second half came before the first
	CUTS,
};

// What becomes of config.txt when it is written: the call says that all is well, or not.
enum harm
{
	HARM_NONE,
	HARM_BYTES,  // other bytes at its start
	HARM_EMPTY,  // no byte at all
	HARM_SECTOR, // its last bytes are others
	HARM_GONE,
	HARM_READ, // no read of it works any more
	HARMS,
};

struct sim_file
{
	char     path[96];
	char*    data;
	uint32_t len;
};

struct sim
{
	struct sim_file file[SIM_FILES];
	int64_t         space, shown; // `shown`: what the console reports, when it is not the truth
	int             changes;      // calls that change something, so far
	int             cut_at;       // the number of the call that is cut, or 0
	enum cut        cut;
	int             fail_at;          // the number of the call that fails, or 0
	int             reads, fail_read; // the number of the read that fails, or 0
	int             no_resize;        // 1: a console that refuses to shorten files, 2: one that says yes and does nothing
	int             syncs, fail_sync; // the number of the sync that fails, or 0
	bool            no_sync;          // a console on which each sync fails
	bool            dead;
	enum harm       harm;
	const char*     unreadable; // the path of a file that cannot be read
};

static struct sim_file* sim_find( struct sim* sim, const char* path )
{
	for ( int i = 0; i < SIM_FILES; i++ )
	{
		// The storage of the console does not tell capitals from small letters.
		if ( sim->file[i].path[0] && strcasecmp( sim->file[i].path, path ) == 0 )
		{
			return &sim->file[i];
		}
	}
	return NULL;
}

static void sim_put( struct sim* sim, const char* path, const void* data, uint32_t len )
{
	struct sim_file* file = sim_find( sim, path );
	for ( int i = 0; !file && i < SIM_FILES; i++ )
	{
		file = sim->file[i].path[0] ? NULL : &sim->file[i];
	}
	if ( !file || strlen( path ) >= sizeof( file->path ) )
	{
		abort();
	}
	strcpy( file->path, path );
	free( file->data );
	file->data = malloc( len + 1 );
	memcpy( file->data, data, len );
	file->data[len] = 0;
	file->len       = len;
}

static void sim_text( struct sim* sim, const char* path, const char* text )
{
	sim_put( sim, path, text, strlen( text ) );
}

static void sim_clear( struct sim* sim )
{
	for ( int i = 0; i < SIM_FILES; i++ )
	{
		free( sim->file[i].data );
	}
	*sim = ( struct sim ){ 0 };
}

static void sim_copy( struct sim* to, const struct sim* from )
{
	sim_clear( to );
	*to = *from;
	for ( int i = 0; i < SIM_FILES; i++ )
	{
		if ( from->file[i].path[0] )
		{
			to->file[i].data = malloc( from->file[i].len + 1 );
			memcpy( to->file[i].data, from->file[i].data, from->file[i].len + 1 );
		}
		else
		{
			to->file[i].data = NULL;
		}
	}
}

// The empty file of VitaCompanion is only made and removed, and never with something in it. This watches every call.
static void sim_watch( struct sim* sim, const char* path, bool make_or_remove )
{
	struct sim_file* file = sim_find( sim, path );
	if ( strcasecmp( path, "ur0:tai/" USB_NAME ) == 0 && ( !make_or_remove || ( file && file->len ) ) )
	{
		abort();
	}
}

// Whether the call may go on. A cut call still does its part first, as `sim->cut` says.
static bool sim_goes( struct sim* sim, bool* last )
{
	*last = false;
	if ( sim->dead )
	{
		return false;
	}
	sim->changes++;
	if ( sim->changes == sim->fail_at )
	{
		return false;
	}
	if ( sim->changes == sim->cut_at )
	{
		sim->dead = *last = true;
		return sim->cut != CUT_BEFORE;
	}
	return true;
}

static int sim_read( void* ctx, const char* path, uint32_t at, void* to, uint32_t len )
{
	struct sim* sim = ctx;
	if ( sim->dead || ++sim->reads == sim->fail_read || ( sim->unreadable && strcmp( path, sim->unreadable ) == 0 ) )
	{
		return FS_ERROR;
	}
	struct sim_file* file = sim_find( sim, path );
	if ( !file )
	{
		return FS_MISSING;
	}
	uint32_t left = at < file->len ? file->len - at : 0;
	len           = len < left ? len : left;
	memcpy( to, file->data + ( len ? at : 0 ), len );
	return len;
}

static void sim_harm( struct sim* sim, struct sim_file* file )
{
	if ( !sim->harm || strcmp( file->path, "ur0:tai/config.txt" ) != 0 )
	{
		return;
	}
	uint32_t some = file->len < 40 ? file->len : 40;
	switch ( sim->harm )
	{
		case HARM_BYTES:
			memset( file->data, 'Z', some );
			break;
		case HARM_SECTOR:
			memset( file->data + file->len - some, 'Z', some );
			break;
		case HARM_EMPTY:
			file->len = file->data[0] = 0;
			break;
		case HARM_GONE:
			free( file->data );
			*file = ( struct sim_file ){ 0 };
			break;
		default:
			sim->unreadable = "ur0:tai/config.txt";
	}
	sim->harm = HARM_NONE;
}

static int sim_create( void* ctx, const char* path )
{
	struct sim* sim = ctx;
	bool        last;
	sim_watch( sim, path, true );
	if ( !sim_goes( sim, &last ) )
	{
		return FS_ERROR;
	}
	if ( sim_find( sim, path ) )
	{
		return FS_EXISTS;
	}
	if ( sim->space < SIM_ENTRY )
	{
		return last ? FS_ERROR : FS_FULL;
	}
	sim->space -= SIM_ENTRY;
	sim_put( sim, path, "", 0 );
	return last ? FS_ERROR : 0;
}

static int sim_write( void* ctx, const char* path, uint32_t at, const void* from, uint32_t len )
{
	struct sim*      sim = ctx;
	bool             last;
	struct sim_file* file = sim_find( sim, path );
	sim_watch( sim, path, false );
	if ( !sim_goes( sim, &last ) )
	{
		return FS_ERROR;
	}
	if ( !file || at > file->len )
	{
		return FS_MISSING;
	}
	uint32_t take = !last ? len : sim->cut == CUT_SHORT ? 1
	                    : sim->cut == CUT_HALF          ? len / 2
	                    : sim->cut == CUT_ALMOST        ? len - 1
	                                                    : len;
	bool     full = at + take > file->len && at + take - file->len > sim->space;
	if ( full )
	{
		take = 0;
	}
	uint32_t new_len = at + take > file->len ? at + take : file->len;
	if ( new_len > file->len )
	{
		sim->space -= new_len - file->len;
		file->data = realloc( file->data, new_len + 1 );
		memset( file->data + file->len, 0, new_len + 1 - file->len );
	}
	if ( last && sim->cut == CUT_ZEROS )
	{
		// What lay in the file stays; only the new length came, with nothing in it.
		take = 0;
	}
	uint32_t skip = last && sim->cut == CUT_LATE ? take / 2 : 0;
	memcpy( file->data + at + skip, ( const char* )from + skip, take - skip );
	file->len = new_len;
	sim_harm( sim, file );
	return last ? FS_ERROR : full ? FS_FULL
	                              : 0;
}

static int sim_resize( void* ctx, const char* path, uint32_t len )
{
	struct sim*      sim = ctx;
	bool             last;
	struct sim_file* file = sim_find( sim, path );
	sim_watch( sim, path, false );
	if ( !sim_goes( sim, &last ) || sim->no_resize || !file || len > file->len )
	{
		return !sim->dead && sim->no_resize == 2 ? 0 : FS_ERROR;
	}
	sim->space += file->len - len;
	file->len       = len;
	file->data[len] = 0;
	sim_harm( sim, file );
	return last ? FS_ERROR : 0;
}

static int sim_rename( void* ctx, const char* from, const char* to )
{
	struct sim*      sim = ctx;
	bool             last;
	struct sim_file* file = sim_find( sim, from );
	sim_watch( sim, from, false );
	sim_watch( sim, to, false );
	if ( !sim_goes( sim, &last ) )
	{
		return FS_ERROR;
	}
	if ( !file )
	{
		return FS_MISSING;
	}
	if ( sim_find( sim, to ) )
	{
		return FS_EXISTS;
	}
	strcpy( file->path, to );
	return last ? FS_ERROR : 0;
}

static int sim_remove( void* ctx, const char* path )
{
	struct sim*      sim = ctx;
	bool             last;
	struct sim_file* file = sim_find( sim, path );
	sim_watch( sim, path, true );
	if ( !file && !sim->dead )
	{
		return FS_MISSING;
	}
	if ( !sim_goes( sim, &last ) )
	{
		return FS_ERROR;
	}
	sim->space += file->len + SIM_ENTRY;
	free( file->data );
	*file = ( struct sim_file ){ 0 };
	return last ? FS_ERROR : 0;
}

static int64_t sim_space( void* ctx )
{
	struct sim* sim = ctx;
	return sim->shown ? sim->shown : sim->space;
}

static int sim_sync( void* ctx )
{
	struct sim* sim = ctx;
	return sim->dead || sim->no_sync || ++sim->syncs == sim->fail_sync ? FS_ERROR : 0;
}

static struct fs sim_fs( struct sim* sim )
{
	return ( struct fs ){ sim, sim_read, sim_create, sim_write, sim_resize, sim_rename, sim_remove, sim_sync, sim_space };
}
