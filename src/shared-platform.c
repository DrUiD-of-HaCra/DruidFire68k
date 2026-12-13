#include <devices/timer.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stabs.h>
#include <stdlib.h>

/* platform.c calls CGX and ReadEClock directly. Own their lifetime here. */
struct Library *CyberGfxBase;
struct Device *TimerBase;
static struct timerequest timer;

// Open the OS resources used by the benchmark outside SDL.
void druidfire_open_platform( void )
{
    CyberGfxBase = OpenLibrary( "cybergraphics.library", 40 );
    if ( OpenDevice( TIMERNAME, UNIT_MICROHZ, (struct IORequest *)&timer, 0 ) )
    {
        FPuts( Output( ), "DruidFire could not open timer.device\n" );
        exit( 20 );
    }
    TimerBase = timer.tr_node.io_Device;
}

// Release the benchmark's references when its runtime exits.
void druidfire_close_platform( void )
{
    if ( TimerBase )
    {
        CloseDevice( (struct IORequest *)&timer );
    }
    if ( CyberGfxBase )
    {
        CloseLibrary( CyberGfxBase );
    }
}

ADD2INIT( druidfire_open_platform, -75 );
ADD2EXIT( druidfire_close_platform, -75 );
