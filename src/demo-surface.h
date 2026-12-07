#pragma once
#include <SDL/SDL.h>
#include "render.h"

// The demo redraws the entire frame immediately after attaching. Restore the
// Canvas and its final image before the benchmark closes or replaces the mode.
class DemoSurface32 {
    ab::Canvas &canvas;
    SDL_Surface *surface = nullptr;
    uint32_t *ownedPixels = nullptr;

  public:

    // Initialize the demo presentation surface.
    explicit DemoSurface32( ab::Canvas &c ) : canvas( c )
    {
    }

    // Prevent copying resources owned by this instance.
    DemoSurface32( const DemoSurface32 & ) = delete;

    // Bind the drawing target and update its cached dimensions.
    void attach( SDL_Surface *s )
    {
        if ( surface || !s || !s->pixels || !canvas.p || canvas.p == s->pixels || SDL_MUSTLOCK( s ) ||
             (s->flags&(SDL_HWSURFACE|SDL_OPENGL|SDL_DOUBLEBUF)) )
            return;
        const auto *format = s->format;
        if ( !format || format->BytesPerPixel != 4 || canvas.outputBytes != 4 ||
             format->Rmask != canvas.rmask || format->Gmask != canvas.gmask ||
             format->Bmask != canvas.bmask || s->w != canvas.w || s->h != canvas.h ||
             s->pitch != canvas.w * 4 || (reinterpret_cast<uintptr_t>( s->pixels )&3) )
            return;
        surface = s;
        ownedPixels = canvas.p;
        canvas.p = static_cast<uint32_t *>( s->pixels );
    }

    // Report whether the presentation target is available.
    bool active( ) const
    {
        return surface != nullptr;
    }

    // Copy the rendered frame to the display.
    bool present( ) const
    {
        if ( !surface )
            return false;
        SDL_UpdateRect( surface, 0, 0, 0, 0 );
        return true;
    }

    // Release the SDL presentation surface.
    ~DemoSurface32( )
    {
        if ( !surface )
            return;
        memcpy( ownedPixels, canvas.p, canvas.w * canvas.h * sizeof( *ownedPixels ) );
        canvas.p = ownedPixels;
    }
};
