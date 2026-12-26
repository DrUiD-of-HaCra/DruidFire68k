#include "platform.h"
#include <SDL/SDL_video.h>
#include <proto/icon.h>
#include <exec/execbase.h>
#include <exec/memory.h>
#include <libraries/configvars.h>
#include <devices/timer.h>
#include <proto/exec.h>
#include <inline/macros.h>
#include <proto/dos.h>
#include <proto/timer.h>
#include <proto/expansion.h>
#include <proto/Picasso96.h>
#include <proto/ahi.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <graphics/displayinfo.h>
#include <graphics/gfxbase.h>
#include <proto/cybergraphics.h>
#include <cybergraphx/cybergraphics.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

struct Library *P96Base, *AHIBase;

// Call URL_OpenA through the optional OpenURL library.
int open_results_viewer( void )
{
    struct Library *base = OpenLibrary( ( STRPTR ) "openurl.library", 0 );
    ULONG opened;
    if ( !base )
    {
        return 0;
    }
    opened = LP2( 30, ULONG, URL_OpenA, const char *, RESULT_VIEWER_URL, a0, APTR, NULL, a1, , base );
    CloseLibrary( base );
    return opened != 0;
}

// Create the result directory if necessary.
int ensure_results_directory( const char *path )
{
    BPTR lock = Lock( (STRPTR)path, ACCESS_READ );
    if ( !lock )
        lock = CreateDir( (STRPTR)path );
    if ( !lock )
        return 0;
    UnLock( lock );
    return 1;
}

// Publish a completed temporary results file.
int publish_results_file( const char *temporary, const char *destination )
{
    /* AmigaDOS Rename refuses an existing destination. */
    return Rename( (STRPTR)temporary, (STRPTR)destination ) != 0;
}

// Build the operating system identification string.
static void system_description( char *text, unsigned capacity )
{
    char workbench[48] = "unknown", kickstart[32] = "unknown";
    struct Library *version = OpenLibrary( ( STRPTR ) "version.library", 0 );
    if ( version )
    {
        unsigned v = version->lib_Version;
        const char *release = v == 40   ? "3.1"
                              : v == 44 ? "3.5"
                              : v == 45 ? "3.9"
                              : v == 46 ? "3.1.4"
                              : v == 47 ? "3.2"
                              : v == 39 ? "3.0"
                                        : 0;
        snprintf( workbench, sizeof( workbench ), "%u.%u", v, version->lib_Revision );
        if ( release )
            snprintf( workbench, sizeof( workbench ), "%u.%u (AmigaOS %s)", v, version->lib_Revision,
                       release );
        CloseLibrary( version );
    }
    if ( GetVar( ( STRPTR ) "Kickstart", kickstart, sizeof( kickstart ), 0 ) <= 0 )
        strcpy( kickstart, "unknown" );
    snprintf( text, capacity, "Workbench %s | Kickstart %s | Exec %u.%u", workbench, kickstart,
               SysBase->LibNode.lib_Version, SysBase->LibNode.lib_Revision );
}

// Return the Intuition window associated with the SDL display.
extern struct Window *SDL_AmigaWindowAddr( void );

// Register the two-plane tool image from the executable's Workbench icon.
void window_load_icon( void )
{
    struct Library *IconBase = OpenLibrary( "icon.library", 37 );
    if ( !IconBase )
    {
        return;
    }
    struct DiskObject *tool = GetDiskObject( "PROGDIR:DruidFire" );
    if ( tool )
    {
        struct Image *im = (struct Image *)tool->do_Gadget.GadgetRender;
        if ( (tool->do_Gadget.Flags & GFLG_GADGIMAGE) && im && im->Depth == 2 &&
             im->PlanePick == 3 && im->ImageData && im->Width > 0 && im->Height > 0 )
        {
            SDL_Surface *s = SDL_CreateRGBSurface( 0, im->Width, im->Height, 8, 0, 0, 0, 0 );
            if ( s )
            {
                SDL_Color pens[4] = { {0,0,0,0}, {0,0,0,0}, {255,255,255,0}, {0,0,255,0} };
                int x, y, stride = (im->Width+15) / 16;
                SDL_SetColors( s, pens, 0, 4 );
                for ( y = 0; y < s->h; ++y )
                {
                    Uint8 *row = (Uint8 *)s->pixels + y * s->pitch;
                    for ( x = 0; x < s->w; ++x )
                    {
                        const UWORD *word = im->ImageData + y * stride + x / 16;
                        UWORD bit = 0x8000 >> (x%16);
                        row[x] = ((word[0] & bit) != 0) + 2 * ((word[stride * s->h] & bit) != 0);
                    }
                }
                SDL_SetColorKey( s, SDL_SRCCOLORKEY, 0 );
                SDL_WM_SetIcon( s, NULL );
                SDL_FreeSurface( s );
            }
        }
        FreeDiskObject( tool );
    }
    CloseLibrary( IconBase );
}

static struct Gadget iconify;
static WORD iconify_minus[4] = { 4, 0, 13, 0 };
static WORD iconify_edge[4] = { 0, 0, 0, 0 };
static struct Border iconify_stroke = { 0, 0, 1, 0, JAM1, 2, iconify_minus, NULL };
static struct Border iconify_symbol = { 0, 0, 1, 0, JAM1, 2, iconify_edge, &iconify_stroke };

// Put the minus button immediately to the left of the system title-bar gadgets.
void window_add_iconify( void )
{
    struct Window *w = SDL_AmigaWindowAddr( );
    struct Gadget *g;
    WORD right = 0;
    if ( !w )
    {
        return;
    }
    for ( g = w->FirstGadget; g; g = g->NextGadget )
    {
        if ( g == &iconify )
        {
            return;
        }
        if ( (g->Flags & GFLG_RELRIGHT) && !(g->Flags & GFLG_RELBOTTOM) && g->LeftEdge < right )
        {
            right = g->LeftEdge;
        }
    }
    memset( &iconify, 0, sizeof( iconify ) );
    iconify.Width = 18;
    iconify.Height = w->BorderTop;
    iconify.LeftEdge = right - iconify.Width;
    iconify.Flags = GFLG_RELRIGHT | GFLG_GADGHCOMP;
    iconify.Activation = GACT_TOPBORDER | GACT_RELVERIFY | GACT_TOGGLESELECT;
    iconify.GadgetType = GTYP_BOOLGADGET | GTYP_GZZGADGET;
    iconify.GadgetRender = &iconify_symbol;
    iconify_edge[3] = iconify.Height - 2;
    iconify_stroke.TopEdge = iconify.Height / 2;
    AddGadget( w, &iconify, 0 );
    ModifyIDCMP( w, w->IDCMPFlags | IDCMP_GADGETUP );
    RefreshGList( &iconify, w, NULL, 1 );
}

// SDL forwards the IDCMP class; the toggle bit identifies this particular gadget.
int window_iconify_clicked( unsigned long message_class )
{
    if ( message_class != IDCMP_GADGETUP || !(iconify.Flags & GFLG_SELECTED) )
    {
        return 0;
    }
    iconify.Flags &= ~GFLG_SELECTED;
    return 1;
}

// Read the desktop area available to the application window.
static struct IBox work_area( struct Screen *s )
{
    struct IBox box = { 0, s->BarHeight + 1, s->Width, s->Height };
    struct DimensionInfo dims;
    ULONG id = GetVPModeID( &s->ViewPort );
    /* Workbench can pan a 640-pixel desktop across a 320-pixel RTG mode. */
    if ( CyberGfxBase && IsCyberModeID( id ) &&
         GetDisplayInfoData( NULL, (UBYTE *)&dims, sizeof( dims ), DTAG_DIMS, id ) )
    {
        int width = dims.Nominal.MaxX - dims.Nominal.MinX + 1;
        int height = dims.Nominal.MaxY - dims.Nominal.MinY + 1;
        if ( width > 0 && width < box.Width )
            box.Width = width;
        if ( height > box.Top && height < box.Height )
            box.Height = height;
    }
    box.Height -= box.Top;
    return box;
}
static struct IBox compact_box;

// Set the zoom geometry for the application window.
void window_prepare_zoom( int maximized )
{
    struct Screen *s = LockPubScreen( NULL );
    struct IBox box;
    if ( !s )
    {
        SDL_AmigaSetWindowZoomBox( NULL );
        return;
    }
    box = work_area( s );
    if ( maximized )
    {
        if ( compact_box.Width > 0 && compact_box.Width <= box.Width && compact_box.Height <= box.Height )
            box = compact_box;
        else
        {
            box.Left += box.Width / 8;
            box.Top += box.Height / 8;
            box.Width = box.Width * 3 / 4;
            box.Height = box.Height * 3 / 4;
        }
    }
    SDL_AmigaSetWindowZoomBox( &box );
    UnlockPubScreen( NULL, s );
}

// Check whether the application window is maximized.
int window_is_maximized( void )
{
    struct Window *w = SDL_AmigaWindowAddr( );
    struct IBox box = work_area( w->WScreen );
    return w->LeftEdge == box.Left && w->TopEdge == box.Top && w->Width == box.Width &&
           w->Height == box.Height;
}

// Remember the current window dimensions for restoration.
int window_remember_size( void )
{
    struct Window *w = SDL_AmigaWindowAddr( );
    if ( window_is_maximized( ) )
        return 1;
    compact_box.Left = w->LeftEdge;
    compact_box.Top = w->TopEdge;
    compact_box.Width = w->Width;
    compact_box.Height = w->Height;
    return 0;
}

// Apply the client size limits to the window.
void window_size_limits( void )
{
    struct Window *w = SDL_AmigaWindowAddr( );
    struct IBox box = work_area( w->WScreen );
    int bordersX = w->BorderLeft + w->BorderRight, bordersY = w->BorderTop + w->BorderBottom;
    WindowLimits( w, 280 + bordersX, 180 + bordersY, box.Width, box.Top + box.Height );
}

// Expand the application window to its maximum size.
int window_maximize( void )
{
    struct Window *w = SDL_AmigaWindowAddr( );
    struct IBox box = work_area( w->WScreen );
    int i;
    if ( !window_is_maximized( ) )
        ChangeWindowBox( w, box.Left, box.Top, box.Width, box.Height );
    for ( i = 0; i < 50 && !window_is_maximized( ); i++ )
        Delay( 1 );
    return window_is_maximized( );
}

// Toggle between the normal and zoomed window sizes.
void window_toggle_zoom( void )
{
    ZipWindow( SDL_AmigaWindowAddr( ) );
}

// Read the current window palette into RGB entries.
int window_read_palette( unsigned *rgb )
{
    struct Window *w = SDL_AmigaWindowAddr( );
    ULONG components[3 * 256];
    unsigned i;
    if ( !w || !CyberGfxBase || !GetCyberMapAttr( w->WScreen->RastPort.BitMap, CYBRMATTR_ISCYBERGFX ) ||
         GetCyberMapAttr( w->WScreen->RastPort.BitMap, CYBRMATTR_DEPTH ) != 8 )
        return 0;
    GetRGB32( w->WScreen->ViewPort.ColorMap, 0, 256, components );
    for ( i = 0; i < 256; i++ )
        rgb[i] = (components[3 * i]>>24) << 16 | (components[3 * i + 1]>>24) << 8 |
                 (components[3 * i + 2]>>24);
    return 1;
}

// Read the width and height of the window client area.
void window_client_size( int *width, int *height )
{
    struct Window *w = SDL_AmigaWindowAddr( );
    *width = w ? w->Width - w->BorderLeft - w->BorderRight : 0;
    *height = w ? w->Height - w->BorderTop - w->BorderBottom : 0;
}

// Read the dimensions of the public screen.
void public_screen_size( int *width, int *height )
{
    struct Screen *s = LockPubScreen( NULL );
    /* Benchmarks use a framed, non-resizable GimmeZeroZero client. A title
    and the normal Workbench borders consume part of the public screen. */
    *width = s ? s->Width - s->WBorLeft - s->WBorRight : 0;
    *height = s ? s->Height - s->WBorTop - s->WBorBottom : 0;
    if ( s )
        UnlockPubScreen( NULL, s );
}

// Copy ARGB pixels into the application window.
int window_upload_argb( const unsigned *argb, int width, int height )
{
    struct Window *w = SDL_AmigaWindowAddr( );
    if ( !w || !CyberGfxBase || !GetCyberMapAttr( w->WScreen->RastPort.BitMap, CYBRMATTR_ISCYBERGFX ) )
        return 0;
    return WritePixelArray( (APTR)argb, 0, 0, width * 4, w->RPort, 0, 0, width, height, RECTFMT_ARGB ) ==
           (unsigned)(width*height);
}
/* libnix supplies ExpansionBase; SDL supplies TimerBase after SDL_Init. */

// Append a formatted line to the hardware information section.
static void line( Hardware *h, int tab, const char *fmt, ... )
{
    va_list args;
    int i = h->count[tab];
    if ( i >= 96 )
        return;
    va_start( args, fmt );
    vsnprintf( h->lines[tab][i], 112, fmt, args );
    va_end( args );
    h->count[tab]++;
}
/* WinUAE's uae.resource GetFunc(name in A0) returns a callable guest entry.
   uaelib_demux operation 81 reads a single key from the UAE configuration. */
typedef ULONG ( *UaeCall )( ULONG, ULONG, const char *, char *, ULONG, ULONG );

// Locate the UAE query entry point.
static UaeCall uae_query_entry( struct Library *resource )
{
    register struct Library *base __asm( "a6" ) = resource;
    register const char *name __asm( "a0" ) = "uaelib_demux";
    register UaeCall entry __asm( "d0" );
    __asm volatile( "jsr %/a6@(-6:W)"
                     : "=d"( entry ), "+a"( name )
                     : "a"( base )
                     : "d1", "a1", "cc", "memory" );
    return entry;
}

// Collect the CPU settings reported by the emulator.
static void emulator_cpu_info( Hardware *h )
{
    struct Library *resource = (struct Library *)OpenResource( ( STRPTR ) "uae.resource" );
    UaeCall query;
    unsigned i;
    const struct {
        const char *key, *caption, *unit;
    } settings[] = { { "cpu_speed", "CPU speed mode", "" },
                     { "cachesize", "JIT cache", " KiB" },
                     { "cpu_cycle_exact", "Cycle-exact CPU", "" },
                     { "cpu_24bit_addressing", "24-bit addressing", "" } };
    if ( !resource )
        return;
    line( h, INFO_CPU, "Emulator: %s", resource->lib_IdString ? (char *)resource->lib_IdString : "UAE" );
    if ( resource->lib_NegSize < LIB_VECTSIZE )
        return;
    query = uae_query_entry( resource );
    if ( !query )
        return;
    for ( i = 0; i < sizeof( settings ) / sizeof( settings[0] ); i++ )
    {
        char value[48] = { 0 };
        if ( query( 81, 0, settings[i].key, value, sizeof( value ) - 1, 0 ) && value[0] )
            line( h, INFO_CPU, "  %s: %s%s", settings[i].caption, value, settings[i].unit );
    }
}

// Return the name of the detected graphics board.
static void board_name( Hardware *h, unsigned manufacturer, unsigned product )
{
    FILE *f = fopen( "S:SysInfo.boards", "r" );
    char buf[256], maker[64], name[64];
    unsigned m, p;
    int matches = 0;
    if ( !f )
        return;
    while ( fgets( buf, sizeof( buf ), f ) )
        if ( sscanf( buf, "%u %63s %u %63s", &m, maker, &p, name ) == 4 && m == manufacturer &&
             p == product )
        {
            line( h, INFO_MEMORY, "  Database match: %s / %s (IDs can be shared)", maker, name );
            if ( ++matches == 3 )
                break;
        }
    fclose( f );
}

// Collect information about the active display.
static void display_info( Hardware *h )
{
    struct Window *window = SDL_AmigaWindowAddr( );
    struct Screen *screen = window ? window->WScreen : 0;
    struct NameInfo name;
    struct BitMap *bitmap;
    ULONG id;
    if ( !screen || !GfxBase )
    {
        line( h, INFO_SYSTEM, "Current display mode unavailable" );
        return;
    }
    bitmap = screen->RastPort.BitMap;
    id = GetVPModeID( &screen->ViewPort );
    line( h, INFO_SYSTEM, "Screen: %d x %d, bitmap depth %lu bits", screen->Width, screen->Height,
           GetBitMapAttr( bitmap, BMA_DEPTH ) );
    if ( id != INVALID_ID )
    {
        memset( &name, 0, sizeof( name ) );
        GetDisplayInfoData( NULL, (UBYTE *)&name, sizeof( name ), DTAG_NAME, id );
        line( h, INFO_SYSTEM, "Display mode: %.*s (ID %08lx)", (int)sizeof( name.Name ),
               name.Name[0] ? (char *)name.Name : "unnamed", id );
    }
    if ( CyberGfxBase && GetCyberMapAttr( bitmap, CYBRMATTR_ISCYBERGFX ) )
    {
        static const char *const formats[] = {
            "LUT8 (indexed)", "RGB555",    "BGR555", "RGB555 PC", "BGR555 PC", "RGB565", "BGR565",
            "RGB565 PC",      "BGR565 PC", "RGB24",  "BGR24",     "ARGB32",    "BGRA32", "RGBA32" };
        ULONG format = GetCyberMapAttr( bitmap, CYBRMATTR_PIXFMT );
        line( h, INFO_SYSTEM, "Screen pixel format: %s, %lu bytes/pixel (CGX %lu)",
               format < sizeof( formats ) / sizeof( formats[0] ) ? formats[format] : "unknown",
               GetCyberMapAttr( bitmap, CYBRMATTR_BPPIX ), format );
    }
    else
        line( h, INFO_SYSTEM, "Screen pixel format: not reported by CGX" );
}

// Measure the public memory blocks available for allocation.
void public_memory_blocks( unsigned *bytes, unsigned blocks[MEMORY_BLOCK_COUNT] )
{
    struct MemHeader *mh;
    *bytes = 0;
    memset( blocks, 0, MEMORY_BLOCK_COUNT * sizeof( *blocks ) );
    Forbid( );
    for ( mh = (struct MemHeader *)SysBase->MemList.lh_Head; mh->mh_Node.ln_Succ;
          mh = (struct MemHeader *)mh->mh_Node.ln_Succ )
    {
        struct MemChunk *c;
        if ( !(mh->mh_Attributes&MEMF_PUBLIC) )
            continue;
        *bytes += mh->mh_Free;
        for ( c = mh->mh_First; c; c = c->mc_Next )
        {
            unsigned n = c->mc_Bytes;
            int i = MEMORY_BLOCK_COUNT - 1;
            if ( n <= blocks[i] )
                continue;
            while ( i > 0 && n > blocks[i - 1] )
            {
                blocks[i] = blocks[i - 1];
                --i;
            }
            blocks[i] = n;
        }
    }
    Permit( );
}
// Check for a break request from the console.
int console_break_requested( void )
{
    return (SetSignal( 0, SIGBREAKF_CTRL_C )&SIGBREAKF_CTRL_C) != 0;
}

// Read the benchmark clock in seconds.
double bench_now( void )
{
    struct EClockVal v;
    ULONG hz = ReadEClock( &v );
    return ((double)v.ev_hi*4294967296.0+v.ev_lo) / (double)hz;
}

// Check for the Lisa chip and the graphics.library version required by SDL.
int aga_available( void )
{
    struct GfxBase *gfx = (struct GfxBase *)OpenLibrary( "graphics.library", 40 );
    int available = gfx && (gfx->ChipRevBits0&GFXF_AA_LISA);
    if ( gfx )
    {
        CloseLibrary( (struct Library *)gfx );
    }
    return available;
}

// Collect the system information stored with benchmark results.
void hardware_read( Hardware *h )
{
    unsigned f = SysBase->AttnFlags;
    int i;
    memset( h, 0, sizeof( *h ) );
    h->cpu_flags = f;
    strcpy( h->cpu, f & AFF_68060   ? "68060"
                     : f & AFF_68040 ? "68040"
                     : f & AFF_68030 ? "68030"
                     : f & AFF_68020 ? "68020"
                     : f & AFF_68010 ? "68010"
                                     : "68000" );
    system_description( h->system, sizeof( h->system ) );
    line( h, INFO_SYSTEM, "%s", h->system );
    h->chip_kib = AvailMem( MEMF_CHIP | MEMF_TOTAL ) / 1024;
    h->fast_kib = AvailMem( MEMF_FAST | MEMF_TOTAL ) / 1024;
    display_info( h );
    {
        SDL_Surface *surface = SDL_GetVideoSurface( );
        if ( surface && surface->format )
        {
            SDL_PixelFormat *f = surface->format;
            char layout[5] = "XXXX";
            const char *description = f->palette ? "indexed" : "direct color";
            if ( f->BytesPerPixel == 4 && !f->Rloss && !f->Gloss && !f->Bloss &&
                 !(f->Rshift%8||f->Gshift%8||f->Bshift%8) &&
                 (!f->Amask||(!f->Aloss&&!(f->Ashift%8))) )
            {
                layout[3 - f->Rshift / 8] = 'R';
                layout[3 - f->Gshift / 8] = 'G';
                layout[3 - f->Bshift / 8] = 'B';
                if ( f->Amask )
                    layout[3 - f->Ashift / 8] = 'A';
                description = layout;
            }
            line( h, INFO_SYSTEM, "SDL %s: %u bpp, %s",
                   surface->flags & SDL_FULLSCREEN ? "fullscreen" : "window", f->BitsPerPixel, description );
            line( h, INFO_SYSTEM, "SDL masks: R %08lx G %08lx B %08lx A %08lx", (ULONG)f->Rmask,
                   (ULONG)f->Gmask, (ULONG)f->Bmask, (ULONG)f->Amask );
        }
    }
    line( h, INFO_SYSTEM, "Exec %u.%u   AttnFlags: 0x%04x", SysBase->LibNode.lib_Version,
           SysBase->LibNode.lib_Revision, f );
    line( h, INFO_SYSTEM, "CPU: %s", h->cpu );
    {
        struct EClockVal ec;
        ULONG hz = ReadEClock( &ec );
        line( h, INFO_SYSTEM, "EClock %lu Hz; counter resolution %.3f microseconds", hz, 1000000.0 / hz );
    }
    line( h, INFO_CPU, "Processor: Motorola %s compatible (Exec)", h->cpu );
    line( h, INFO_CPU, "Exec AttnFlags: 0x%04x", f );
    line( h, INFO_CPU, "68k flags:%s%s%s%s%s", f & AFF_68010 ? " 68010" : "", f & AFF_68020 ? " 68020" : "",
           f & AFF_68030 ? " 68030" : "", f & AFF_68040 ? " 68040" : "", f & AFF_68060 ? " 68060" : "" );
    line( h, INFO_CPU, "FPU flags: 68881=%s  68882=%s  on-chip=%s", f & AFF_68881 ? "yes" : "no",
           f & AFF_68882 ? "yes" : "no", f & AFF_FPU40 ? "yes" : "no" );
    h->cache_flags = CacheControl( 0, 0 );
    line( h, INFO_CPU, "Exec cache flags: 0x%08lx", (ULONG)h->cache_flags );
    line( h, INFO_CPU, "Instruction cache: %s   Data cache: %s",
           h->cache_flags & CACRF_EnableI ? "on" : "off", h->cache_flags & CACRF_EnableD ? "on" : "off" );
    line( h, INFO_CPU, "Burst flags: instruction=%s  data=%s", h->cache_flags & CACRF_IBE ? "on" : "off",
           h->cache_flags & CACRF_DBE ? "on" : "off" );
    emulator_cpu_info( h );
    for ( i = 0; i < 2; i++ )
    {
        ULONG flag = i ? MEMF_FAST : MEMF_CHIP;
        line( h, INFO_MEMORY, "%s: total %lu KiB | free %lu KiB | largest %lu KiB",
               i ? "Fast RAM" : "Chip RAM", AvailMem( flag | MEMF_TOTAL ) / 1024, AvailMem( flag ) / 1024,
               AvailMem( flag | MEMF_LARGEST ) / 1024 );
    }
    {
        struct {
            ULONG lo, hi, free, attr;
        } m[24];
        int n = 0;
        struct MemHeader *mh;
        Forbid( );
        for ( mh = (struct MemHeader *)SysBase->MemList.lh_Head; mh->mh_Node.ln_Succ && n < 24;
              mh = (struct MemHeader *)mh->mh_Node.ln_Succ )
        {
            m[n].lo = (ULONG)mh->mh_Lower;
            m[n].hi = (ULONG)mh->mh_Upper;
            m[n].free = mh->mh_Free;
            m[n++].attr = mh->mh_Attributes;
        }
        Permit( );
        for ( i = 0; i < n; i++ )
            line( h, INFO_MEMORY, "%08lx-%08lx   free %lu KiB   attributes %04lx", m[i].lo, m[i].hi,
                   m[i].free / 1024, m[i].attr );
    }
    {
        const char *names[] = { "graphics.library", "Picasso96API.library", "cybergraphics.library",
                                "68060.library",    "68040.library",        "mmu.library" };
        for ( i = 0; i < 6; i++ )
        {
            if ( i >= 3 )
            {
                /* Merely inspecting another CPU's support library must not initialize it. */
                unsigned version = 0, revision = 0;
                struct Library *l;
                Forbid( );
                l = (struct Library *)FindName( &SysBase->LibList, (STRPTR)names[i] );
                if ( l )
                {
                    version = l->lib_Version;
                    revision = l->lib_Revision;
                }
                Permit( );
                if ( version )
                    line( h, INFO_SYSTEM, "%s  %u.%u (already loaded)", names[i], version, revision );
            }
            else
            {
                struct Library *l = OpenLibrary( (STRPTR)names[i], 0 );
                if ( l )
                {
                    line( h, INFO_SYSTEM, "%s  %u.%u", names[i], l->lib_Version, l->lib_Revision );
                    CloseLibrary( l );
                }
            }
        }
    }
    strcpy( h->graphics, "No P96 board data" );
    P96Base = OpenLibrary( ( STRPTR ) "Picasso96API.library", 2 );
    if ( P96Base )
    {
        ULONG count = 0;
        struct TagItem tags[] = { { P96RD_NumberOfBoards, (ULONG)&count }, { TAG_DONE, 0 } };
        p96GetRTGDataTagList( tags );
        line( h, INFO_GRAPHICS, "Picasso96 API %u.%u; %lu RTG board(s)", P96Base->lib_Version,
               P96Base->lib_Revision, count );
        for ( i = 0; i < (int)count && i < 16; i++ )
        {
            char *name = 0, *chip = 0;
            ULONG total = 0, free = 0, formats = 0;
            struct TagItem t[] = { { P96BD_BoardName, (ULONG)&name },     { P96BD_ChipName, (ULONG)&chip },
                                   { P96BD_TotalMemory, (ULONG)&total },  { P96BD_FreeMemory, (ULONG)&free },
                                   { P96BD_RGBFormats, (ULONG)&formats }, { TAG_DONE, 0 } };
            if ( p96GetBoardDataTagList( i, t ) >= 0 )
            {
                if ( i == 0 )
                {
                    snprintf( h->graphics, sizeof( h->graphics ), "%s / %s", name ? name : "?",
                               chip ? chip : "?" );
                    h->vram_kib = total / 1024;
                }
                line( h, INFO_GRAPHICS, "Board %d: %s / %s", i, name ? name : "?", chip ? chip : "?" );
                line( h, INFO_GRAPHICS, "  VRAM total %lu KiB; free %lu KiB; format mask %08lx",
                       total / 1024, free / 1024, formats );
            }
        }
        CloseLibrary( P96Base );
        P96Base = 0;
    }
    if ( aga_available( ) )
    {
        line( h, INFO_GRAPHICS, "AGA: 8-bit fullscreen, chunky-to-planar conversion." );
    }
    if ( CyberGfxBase )
    {
        line( h, INFO_GRAPHICS, "RTG: native raster pixels -> SDL surface -> CGX/P96 bitmap." );
    }
    line( h, INFO_GRAPHICS, "8-bit output uses a fixed RGB332 palette; 16/32 use SDL masks." );
    line( h, INFO_GRAPHICS, "Window depth is a surface depth; Workbench may remain 32-bit." );
    line( h, INFO_GRAPHICS, "Fullscreen opens an Amiga screen; WinUAE stays windowed." );
    line( h, INFO_GRAPHICS, "3D: software rasterizer. Optional MiniGL tests require RTG." );
    if ( ExpansionBase )
    {
        struct ConfigDev *cd = 0;
        line( h, INFO_MEMORY, "Expansion boards (manufacturer/product IDs from Autoconfig):" );
        while ( (cd = FindConfigDev( cd, -1, -1 )) )
        {
            line( h, INFO_MEMORY, "ID %u:%u  serial %lu  base %08lx  size %lu KiB",
                   cd->cd_Rom.er_Manufacturer, cd->cd_Rom.er_Product, cd->cd_Rom.er_SerialNumber,
                   (ULONG)cd->cd_BoardAddr, cd->cd_BoardSize / 1024 );
            board_name( h, cd->cd_Rom.er_Manufacturer, cd->cd_Rom.er_Product );
        }
    }
    strcpy( h->audio, "AHI unavailable" );
    {
        struct MsgPort *mp = CreateMsgPort( );
        struct AHIRequest *rq = mp ? (struct AHIRequest *)CreateIORequest( mp, sizeof( *rq ) ) : 0;
        if ( rq )
        {
            rq->ahir_Version = 4;
            if ( !OpenDevice( (STRPTR)AHINAME, AHI_NO_UNIT, (struct IORequest *)rq, 0 ) )
            {
                ULONG id = AHI_INVALID_ID;
                int modes = 0;
                AHIBase = (struct Library *)rq->ahir_Std.io_Device;
                snprintf( h->audio, sizeof( h->audio ), "AHI %u.%u / default unit", AHIBase->lib_Version,
                           AHIBase->lib_Revision );
                line( h, INFO_AUDIO, "%s; actual output opened during playback test", h->audio );
                {
                    FILE *prefs = fopen( "ENV:Sys/ahi.prefs", "rb" );
                    unsigned char head[12], chunk[8];
                    if ( prefs && fread( head, 1, 12, prefs ) == 12 && !memcmp( head, "FORM", 4 ) &&
                         !memcmp( head + 8, "PREF", 4 ) )
                    {
                        while ( fread( chunk, 1, 8, prefs ) == 8 )
                        {
                            ULONG len = ((ULONG)chunk[4]<<24) | ((ULONG)chunk[5]<<16) |
                                        ((ULONG)chunk[6]<<8) | chunk[7];
                            if ( len > 65536 )
                                break;
                            if ( !memcmp( chunk, "AHIU", 4 ) && len >= 12 )
                            {
                                unsigned char data[12];
                                if ( fread( data, 1, 12, prefs ) != 12 )
                                    break;
                                if ( data[0] == 0 )
                                {
                                    ULONG mode = ((ULONG)data[4]<<24) | ((ULONG)data[5]<<16) |
                                                 ((ULONG)data[6]<<8) | data[7];
                                    ULONG freq = ((ULONG)data[8]<<24) | ((ULONG)data[9]<<16) |
                                                 ((ULONG)data[10]<<8) | data[11];
                                    char name[64] = { 0 };
                                    struct TagItem t[] = { { AHIDB_BufferLen, 64 },
                                                           { AHIDB_Name, (ULONG)name },
                                                           { TAG_DONE, 0 } };
                                    AHI_GetAudioAttrsA( mode, 0, t );
                                    line( h, INFO_AUDIO, "ENV preference unit 0: %08lx / %s / %lu Hz", mode,
                                           name, freq );
                                    snprintf( h->audio, sizeof( h->audio ),
                                               "AHI unit 0 preference: %08lx %s %lu Hz", mode, name, freq );
                                }
                                fseek( prefs, (long)((len+1)&~1UL) - 12, SEEK_CUR );
                            }
                            else
                                fseek( prefs, (long)((len+1)&~1UL), SEEK_CUR );
                        }
                    }
                    if ( prefs )
                        fclose( prefs );
                }
                line( h, INFO_AUDIO, "Installed AHI modes describe drivers; not proof of physical boards." );
                while ( (id = AHI_NextAudioID( id )) != AHI_INVALID_ID && modes++ < 40 )
                {
                    char name[64] = { 0 };
                    ULONG bits = 0, channels = 0, lo = 0, hi = 0, stereo = 0, record = 0;
                    struct TagItem t[] = { { AHIDB_BufferLen, 64 },
                                           { AHIDB_Name, (ULONG)name },
                                           { AHIDB_Bits, (ULONG)&bits },
                                           { AHIDB_MaxChannels, (ULONG)&channels },
                                           { AHIDB_MinMixFreq, (ULONG)&lo },
                                           { AHIDB_MaxMixFreq, (ULONG)&hi },
                                           { AHIDB_Stereo, (ULONG)&stereo },
                                           { AHIDB_Record, (ULONG)&record },
                                           { TAG_DONE, 0 } };
                    if ( AHI_GetAudioAttrsA( id, 0, t ) )
                    {
                        line( h, INFO_AUDIO, "%08lx  %s", id, name );
                        line( h, INFO_AUDIO, "  %lu bit; %lu-%lu Hz; %lu voices; stereo %lu; record %lu",
                               bits, lo, hi, channels, stereo, record );
                    }
                }
                CloseDevice( (struct IORequest *)rq );
                AHIBase = 0;
            }
            DeleteIORequest( (struct IORequest *)rq );
        }
        if ( mp )
            DeleteMsgPort( mp );
    }
}
