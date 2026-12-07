#pragma once
#include <SDL/SDL.h>
#include <memory>
#include <new>
#include "platform.h"
#include "render.h"

struct PresentTiming {
    double setup = 0, convert = 0, upload = 0;
};

// Diagnostic path: fresh SDL surface versus the cached wrapper used by the UI.
static bool freshSurfacePresent( ab::Canvas &c, SDL_Surface *display, PresentTiming *timing = 0 )
{
    double a = bench_now( );
    SDL_Surface *src = SDL_CreateRGBSurfaceFrom( c.p, c.w, c.h, 32, c.w * 4, c.rmask, c.gmask, c.bmask, 0 );
    if ( !src )
        return false;
    double b = bench_now( );
    int status = SDL_BlitSurface( src, 0, display, 0 );
    double d = bench_now( );
    SDL_FreeSurface( src );
    if ( status < 0 )
        return false;
    SDL_UpdateRect( display, 0, 0, 0, 0 );
    double e = bench_now( );
    if ( timing )
    {
        timing->setup = b - a;
        timing->convert = d - b;
        timing->upload = e - d;
    }
    return true;
}
class Presenter {
    SDL_Surface *source = 0;

  public:

    // Discard cached presentation state.
    void invalidate( )
    {
        if ( source )
            SDL_FreeSurface( source );
        source = 0;
    }

    // Copy the rendered frame to the display.
    bool present( ab::Canvas &c, SDL_Surface *display, PresentTiming *timing = 0 )
    {
        if ( !display || display->w != c.w || display->h != c.h )
            return false;
        double a = timing ? bench_now( ) : 0, b = a, d = a;
        if ( c.outputBytes < 4 )
        {
            if ( c.outputBytes != display->format->BytesPerPixel )
                return false;
            if ( SDL_MUSTLOCK( display ) && SDL_LockSurface( display ) < 0 )
                return false;
            for ( int y = 0; y < c.h; y++ )
            {
                const uint32_t *pixels = c.p + y * c.w;
                Uint8 *row = (Uint8 *)display->pixels + y * display->pitch;
                if ( c.outputBytes == 1 )
                    for ( int x = 0; x < c.w; x++ )
                        row[x] = (Uint8)pixels[x];
                else
                    for ( int x = 0; x < c.w; x++ )
                        ((Uint16 *)row)[x] = (Uint16)pixels[x];
            }
            if ( SDL_MUSTLOCK( display ) )
                SDL_UnlockSurface( display );
            d = timing ? bench_now( ) : 0;
            SDL_UpdateRect( display, 0, 0, 0, 0 );
            if ( timing )
            {
                timing->setup = 0;
                timing->convert = d - a;
                timing->upload = bench_now( ) - d;
            }
            return true;
        }
        if ( !source || source->pixels != c.p || source->w != c.w || source->h != c.h ||
             source->format->Rmask != c.rmask || source->format->Gmask != c.gmask ||
             source->format->Bmask != c.bmask )
        {
            invalidate( );
            source = SDL_CreateRGBSurfaceFrom( c.p, c.w, c.h, 32, c.w * 4, c.rmask, c.gmask, c.bmask, 0 );
        }
        if ( !source )
            return false;
        b = timing ? bench_now( ) : 0;
        if ( SDL_BlitSurface( source, 0, display, 0 ) < 0 )
            return false;
        d = timing ? bench_now( ) : 0;
        SDL_UpdateRect( display, 0, 0, 0, 0 );
        if ( timing )
        {
            timing->setup = b - a;
            timing->convert = d - b;
            timing->upload = bench_now( ) - d;
        }
        return true;
    }
};

// SDL12-RTG presents RGB565 on an RGBX desktop through a 32-bit shadow
// conversion. Keep its logical surface available for readback and redraw.
class DemoWindow565 {
    std::unique_ptr<unsigned[]> argb;
    SDL_Surface *surface = nullptr;
    int width = 0, height = 0;

  public:

    // Prepare the resources required by the selected workload.
    void prepare( SDL_Surface *s )
    {
        argb.reset( );
        if ( !s || (s->flags&SDL_FULLSCREEN) || SDL_MUSTLOCK( s ) )
            return;
        const auto *src = s->format, *dst = SDL_GetVideoInfo( )->vfmt;
        if ( src->BitsPerPixel != 16 || src->Rmask != 0xf800 || src->Gmask != 0x07e0 || src->Bmask != 0x001f )
            return;
        if ( !dst || dst->BitsPerPixel != 32 || dst->Rmask != 0xff000000 || dst->Gmask != 0xff0000 ||
             dst->Bmask != 0xff00 || dst->Amask )
            return;
        surface = s;
        width = s->w;
        height = s->h;
        argb.reset( new ( std::nothrow ) unsigned[width * height] );
    }

    // Report whether the presentation target is available.
    bool active( ) const
    {
        return bool( argb );
    }

    // Copy the rendered frame to the display.
    bool present( const ab::Canvas &c, SDL_Surface *s )
    {
        if ( !argb )
            return false;
        if ( s != surface || c.outputBytes != 2 || c.w != width || c.h != height || s->w != width ||
             s->h != height )
        {
            argb.reset( );
            return false;
        }
        for ( int y = 0; y < c.h; y++ )
        {
            auto *logical = reinterpret_cast<Uint16 *>( static_cast<Uint8 *>( s->pixels ) + y * s->pitch );
            auto *rgb = argb.get( ) + y * c.w;
            const auto *src = c.p + y * c.w;
            for ( int x = 0; x < c.w; x++ )
            {
                unsigned v = src[x];
                logical[x] = Uint16( v );
                // SDL 1.2's RGB565 -> RGBX path shifts each channel into the high bits.
                rgb[x] = ((v&0xf800)<<8) | ((v&0x07e0)<<5) | ((v&31)<<3);
            }
        }
        if ( window_upload_argb( argb.get( ), c.w, c.h ) )
            return true;
        argb.reset( );
        return false;
    }
};
