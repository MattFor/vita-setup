// The file calls of the console. A call that the storage did not take is a failed call.
#include "files.h"

#include <psp2/io/devctl.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>

enum
{
	ERROR_NO_FILE  = 0x80010002,
	ERROR_EXISTS   = 0x80010011,
	ERROR_NO_SPACE = 0x8001001C,
	DEVICE_INFO    = 0x3001,
};

static int meaning( int error )
{
	return error >= 0 ? error : error == ( int )ERROR_NO_FILE ? FS_MISSING
	                  : error == ( int )ERROR_EXISTS          ? FS_EXISTS
	                  : error == ( int )ERROR_NO_SPACE        ? FS_FULL
	                                                          : FS_ERROR;
}

static bool is_there( const char* path )
{
	SceIoStat stat;
	return meaning( sceIoGetstat( path, &stat ) ) != FS_MISSING;
}

static int fs_read( void* ctx, const char* path, uint32_t at, void* to, uint32_t len )
{
	( void )ctx;
	SceUID file = sceIoOpen( path, SCE_O_RDONLY, 0 );
	if ( file < 0 )
	{
		return meaning( file );
	}
	uint32_t done  = 0;
	SceOff   moved = sceIoLseek( file, at, SCE_SEEK_SET );
	int      got   = moved == ( SceOff )at ? 1 : FS_ERROR;
	while ( got > 0 && done < len )
	{
		got = sceIoRead( file, ( char* )to + done, len - done );
		done += got > 0 ? got : 0;
	}
	sceIoClose( file );
	return got < 0 ? FS_ERROR : ( int )done;
}

// Opens a file for writing, gives it to the storage at once and closes it.
static int put( const char* path, int flags, uint32_t at, const void* from, uint32_t len )
{
	SceUID file = sceIoOpen( path, SCE_O_WRONLY | flags, 0777 );
	if ( file < 0 )
	{
		return meaning( file );
	}
	int got = sceIoLseek( file, at, SCE_SEEK_SET ) == ( SceOff )at ? 0 : FS_ERROR;
	for ( uint32_t done = 0; got >= 0 && done < len; done += got )
	{
		got = sceIoWrite( file, ( const char* )from + done, len - done );
		got = got == 0 ? FS_FULL : got < 0 ? meaning( got )
		                                   : got;
	}
	int synced = sceIoSyncByFd( file, 0 ), closed = sceIoClose( file );
	return got < 0 ? got : synced < 0 ? meaning( synced )
	             : closed < 0         ? meaning( closed )
	                                  : 0;
}

static int fs_create( void* ctx, const char* path )
{
	( void )ctx;
	return is_there( path ) ? FS_EXISTS : put( path, SCE_O_CREAT | SCE_O_EXCL, 0, NULL, 0 );
}

static int fs_write( void* ctx, const char* path, uint32_t at, const void* from, uint32_t len )
{
	( void )ctx;
	return put( path, 0, at, from, len );
}

// Brings a change of the folder to the storage.
static int settle( int got )
{
	int synced = sceIoSync( "ur0:", 0 );
	return got < 0 ? meaning( got ) : synced < 0 ? meaning( synced )
	                                             : 0;
}

static int fs_resize( void* ctx, const char* path, uint32_t len )
{
	( void )ctx;
	SceIoStat stat = { .st_size = len };
	return settle( sceIoChstat( path, &stat, SCE_CST_SIZE ) );
}

static int fs_rename( void* ctx, const char* from, const char* to )
{
	( void )ctx;
	return is_there( to ) ? FS_EXISTS : settle( sceIoRename( from, to ) );
}

static int fs_remove( void* ctx, const char* path )
{
	( void )ctx;
	return settle( sceIoRemove( path ) );
}

static int64_t fs_space( void* ctx )
{
	( void )ctx;
	SceIoDevInfo info = { 0 };
	return sceIoDevctl( "ur0:", DEVICE_INFO, NULL, 0, &info, sizeof( info ) ) < 0 ? -1 : info.free_size;
}

const struct fs console_files = { NULL, fs_read, fs_create, fs_write, fs_resize, fs_rename, fs_remove, fs_space };
