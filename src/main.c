// The console: buttons, screen, restart. Everything that decides is in the portable files.
#include "app.h"
#include "draw.h"
#include "files.h"

#include <psp2/apputil.h>
#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/io/devctl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/power.h>
#include <psp2/rtc.h>
#include <psp2/shellutil.h>
#include <psp2/system_param.h>

#include <stdio.h>
#include <string.h>

enum
{
	ERROR_NO_PERMISSION = 0x80010030,
	DEVICE_INFO         = 0x3001,
};

static struct app app;
static uint32_t   picture[SCREEN_W * SCREEN_H] __attribute__( ( aligned( 64 ) ) );
static void*      screens[2];
static int        shown;

static bool open_screen( void )
{
	for ( int i = 0; i < 2; i++ )
	{
		// The memory of the screen comes in blocks of 256 KiB.
		SceUID block = sceKernelAllocMemBlock( "screen", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, ( sizeof( picture ) + 0x3FFFF ) & ~0x3FFFFu, NULL );
		if ( block < 0 || sceKernelGetMemBlockBase( block, &screens[i] ) < 0 )
		{
			return false;
		}
	}
	return true;
}

static void show( void* ctx )
{
	( void )ctx;
	app_draw( &app, picture );
	shown = !shown;
	memcpy( screens[shown], picture, sizeof( picture ) );
	SceDisplayFrameBuf frame = {
		.size        = sizeof( frame ),
		.base        = screens[shown],
		.pitch       = SCREEN_W,
		.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8,
		.width       = SCREEN_W,
		.height      = SCREEN_H,
	};
	sceDisplaySetFrameBuf( &frame, SCE_DISPLAY_SETBUF_NEXTFRAME );
	sceDisplayWaitSetFrameBuf();
	// The console neither sleeps nor dims in the middle of the work.
	sceKernelPowerTick( SCE_KERNEL_POWER_TICK_DEFAULT );
}

static void set_stamp( char* to, int room )
{
	SceDateTime now = { 0 };
	sceRtcGetCurrentClockLocalTime( &now );
	snprintf( to, room, "%04u-%02u-%02u-%02u%02u%02u", now.year % 10000u, now.month % 100u, now.day % 100u, now.hour % 100u, now.minute % 100u, now.second % 100u );
}

static bool cross_is_yes( void )
{
	SceAppUtilInitParam init   = { 0 };
	SceAppUtilBootParam boot   = { 0 };
	int                 button = SCE_SYSTEM_PARAM_ENTER_BUTTON_CROSS;
	sceAppUtilInit( &init, &boot );
	sceAppUtilSystemParamGetInt( SCE_SYSTEM_PARAM_ID_ENTER_BUTTON, &button );
	return button != SCE_SYSTEM_PARAM_ENTER_BUTTON_CIRCLE;
}

// The ways out to the home screen and the power menu.
static void each_exit( int ( *lock )( SceShellUtilLockType ) )
{
	lock( SCE_SHELL_UTIL_LOCK_TYPE_PS_BTN );
	lock( SCE_SHELL_UTIL_LOCK_TYPE_QUICK_MENU );
	lock( SCE_SHELL_UTIL_LOCK_TYPE_POWEROFF_MENU );
}

int main( void )
{
	if ( !open_screen() )
	{
		sceKernelExitProcess( 1 );
	}
	sceShellUtilInitEvents( 0 );
	app.show         = show;
	app.setup.fs     = &console_files;
	app.cross_is_yes = cross_is_yes();
	set_stamp( app.setup.stamp, sizeof( app.setup.stamp ) );
	// A plain homebrew gets this answer (VitaShell, init.c).
	if ( sceIoDevctl( "ux0:", DEVICE_INFO, NULL, 0, NULL, 0 ) == ( int )ERROR_NO_PERMISSION )
	{
		app.refusal = "Unsafe homebrew is off, so the console keeps ur0:tai closed. To turn it on: Settings, HENkaku Settings, Enable Unsafe Homebrew.";
	}
	app_start( &app );
	show( NULL );

	const struct
	{
		uint32_t button;
		enum key key;
	} keys[] = {
		{ app.cross_is_yes ? SCE_CTRL_CROSS : SCE_CTRL_CIRCLE, KEY_YES },
		{ app.cross_is_yes ? SCE_CTRL_CIRCLE : SCE_CTRL_CROSS, KEY_NO },
		{ SCE_CTRL_UP, KEY_UP },
		{ SCE_CTRL_DOWN, KEY_DOWN },
		{ SCE_CTRL_SELECT, KEY_UNDO },
	};
	// A button that is down at the start is no press.
	uint32_t before = ~0u;
	for ( ;; )
	{
		SceCtrlData pad = { 0 };
		sceCtrlPeekBufferPositive( 0, &pad, 1 );
		uint32_t pressed = pad.buttons & ~before;
		before           = pad.buttons;
		bool redraw      = app_move( &app );
		for ( unsigned i = 0; i < sizeof( keys ) / sizeof( *keys ); i++ )
		{
			if ( !( pressed & keys[i].button ) )
			{
				continue;
			}
			each_exit( sceShellUtilLock );
			enum wish wish = app_key( &app, keys[i].key );
			each_exit( sceShellUtilUnlock );
			redraw = true;
			if ( wish == WISH_CLOSE )
			{
				sceKernelExitProcess( 0 );
			}
			if ( wish == WISH_RESTART )
			{
				scePowerRequestColdReset();
			}
			break;
		}
		if ( redraw )
		{
			show( NULL );
		}
		else
		{
			sceDisplayWaitVblankStart();
		}
	}
}
