#pragma once
#include <SDL/SDL.h>
#include <algorithm>

// SDL owns the pixels. Intuition expose, resize and mode restoration repaint
// the complete client from application state.
struct UISurface {
    SDL_Surface *surface = nullptr;
    int w = 0, h = 0;
    Uint32 lastRGB = ~0u, lastValue = 0;

    // Bind the drawing target and update its cached dimensions.
    void attach( SDL_Surface *s )
    {
        lastRGB = ~0u;
        surface = s;
        w = s ? s->w : 0;
        h = s ? s->h : 0;
    }

    // Release the resources held by the drawing target.
    void release( )
    {
        attach( nullptr );
    }

    // Lock the drawing surface when required.
    bool begin( )
    {
        return surface && (!SDL_MUSTLOCK( surface )||SDL_LockSurface( surface )==0);
    }

    // Unlock and update the drawing surface.
    void end( )
    {
        if ( SDL_MUSTLOCK( surface ) )
            SDL_UnlockSurface( surface );
        SDL_UpdateRect( surface, 0, 0, 0, 0 );
    }

    // Map an RGB value to the surface pixel format.
    Uint32 map( Uint32 rgb )
    {
        if ( rgb != lastRGB )
        {
            lastRGB = rgb;
            lastValue = SDL_MapRGB( surface->format, rgb >> 16, rgb >> 8, rgb );
        }
        return lastValue;
    }

    // Fill the specified rectangle.
    void rect( int x, int y, int width, int height, Uint32 rgb )
    {
        int endX = std::min( w, x + width ), endY = std::min( h, y + height );
        x = std::max( 0, x );
        y = std::max( 0, y );
        if ( x >= endX || y >= endY )
            return;
        const int bytes = surface->format->BytesPerPixel;
        Uint32 value = map( rgb );
        for ( ; y < endY; ++y )
        {
            auto *p = (Uint8 *)surface->pixels + y * surface->pitch + x * bytes;
            switch ( bytes )
            {
            case 1:
                memset( p, value, endX - x );
                break;
            case 2:
                std::fill_n( (Uint16 *)p, endX - x, Uint16( value ) );
                break;
            case 3:
                for ( int i = x; i < endX; ++i )
                {
                    *p++ = value >> 16;
                    *p++ = value >> 8;
                    *p++ = value;
                }
                break;
            case 4:
                std::fill_n( (Uint32 *)p, endX - x, value );
                break;
            }
        }
    }

    // Fill the drawing target with the background value.
    void clear( Uint32 rgb )
    {
        rect( 0, 0, w, h, rgb );
    }

    // Draw the supplied text at the given position.
    void text( int x, int y, const char *s, Uint32 rgb )
    {
        for ( ; *s; ++s, x += 8 )
        {
            unsigned ch = (unsigned char)*s;
            if ( ch < 32 || ch > 126 )
                continue;
            for ( int j = 0; j < 12; ++j )
                for ( int i = 0; i < 8; ++i )
                    if ( font[ch - 32][j] & (128>>i) )
                        rect( x + i, y + j, 1, 1, rgb );
        }
    }

    // Read a native pixel from the UI surface.
    Uint32 pixel( int x, int y ) const
    {
        int bytes = surface->format->BytesPerPixel;
        const Uint8 *p = (Uint8 *)surface->pixels + y * surface->pitch + x * bytes;
        switch ( bytes )
        {
        case 1:
            return *p;
        case 2:
            return *(const Uint16 *)p;
        case 3:
            return (Uint32( p[0] )<<16) | (p[1]<<8) | p[2];
        default:
            return *(const Uint32 *)p;
        }
    }
};
