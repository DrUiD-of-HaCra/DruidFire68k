#pragma once
// Modified Amiga adaptations of Geiss, Nullsoft AVS/MilkDrop.
// See THIRD-PARTY.txt in the application package.
#include "render.h"
#include "milkdrop.h"
#include <SDL/SDL.h>
namespace vis {
using Pixel = Uint32;
enum Effect {
    Geiss,
    Avs,
    Milk1,
    Milk2,
    Count
};
static const char *names[] = { "geiss-warp", "avs-blur", "milk1-orbit-echo", "milk2-solar-ribbons" };

struct Tap {
    int index;
    Uint8 a, b, c, d;
};
struct Layout {
    int fw = 0, fh = 0;
    unsigned rgb, previous, texture, indexed, history, map, echoX, echoY, sampleX, sampleY, wave;

    // Calculate the buffers and dimensions for the visualizer.
    Layout( int w, int h, Effect fx )
    {
        unsigned pixels = unsigned( w * h );
        rgb = fx == Geiss ? 0 : pixels;
        previous = fx == Avs ? pixels : 0;
        if ( fx == Milk1 || fx == Milk2 )
        {
            int longest = std::max( w, h ), extent = std::min( 176, (longest+1) / 2 );
            fw = std::max( 2, w * extent / longest );
            fh = std::max( 2, h * extent / longest );
        }
        texture = fw * fh;
        if ( texture )
            previous = texture;
        indexed = history = map = fx == Geiss ? pixels : 0;
        echoX = fx == Milk1 ? fw : 0;
        echoY = fx == Milk1 ? fh : 0;
        sampleX = w;
        sampleY = texture ? h : 0;
        wave = 64 * 512;
    }

    // Account for the buffers needed by this renderer.
    template <class Budget> void budget( Budget &b ) const
    {
        for ( auto bytes :
              { rgb * 4, previous * 4, texture * 4, indexed, history, map * unsigned( sizeof( Tap ) ),
                echoX * 4, echoY * 4, sampleX * 4, sampleY * 2, wave, unsigned( fw ) * 4 } )
            b.add( bytes );
    }
};
struct Scene {
    int w, h;
    Effect effect;
    Layout layout;
    ab::RenderArray<Pixel> rgb, previous, texture, scanline;
    ab::RenderArray<Uint8> indexed, history;
    ab::RenderArray<Sint8> waves;
    ab::RenderArray<Tap> map;
    ab::RenderArray<int> echoX, echoY, sampleX;
    ab::RenderArray<Uint16> sampleY; // Texture row and five-bit interpolation weight.
    Pixel palette[256];
    Uint8 solar[256];
    bool blueFirst = false;
    unsigned paddingShift = 0;
    Pixel redMask = 0xff0000, greenMask = 0xff00, blueMask = 0xff;

    // Configure the visualizer for the requested size and effect.
    Scene( int width, int height, Effect fx, const SDL_PixelFormat *output = nullptr )
        : w( width ), h( height ), effect( fx ), layout( w, h, fx )
    {
        if ( fx == Geiss || !output || output->BytesPerPixel != 4 )
        {
            return;
        }
        unsigned pad = output->Gmask == 0xff0000 ? 8 : 0;
        Pixel high = 0xff0000u << pad;
        Pixel low = 0xffu << pad;
        if ( output->Gmask == (0xff00u<<pad) &&
             ((output->Rmask==high&&output->Bmask==low)||(output->Rmask==low&&output->Bmask==high)) )
        {
            blueFirst = output->Bmask == high;
            paddingShift = pad;
            redMask = output->Rmask;
            greenMask = output->Gmask;
            blueMask = output->Bmask;
        }
    }

    // Hash logical RGB in the same byte order on all display layouts.
    unsigned checksum( ) const
    {
        unsigned hash = 2166136261u;
        const auto *indices = static_cast<const Uint8 *>( pixels( ) );
        const auto *colors = static_cast<const Pixel *>( pixels( ) );
        for ( int i = 0; i < w * h; ++i )
        {
            if ( effect == Geiss )
            {
                hash = (hash^indices[i]) * 16777619u;
            }
            else
            {
                Pixel color = colors[i] >> paddingShift;
                hash *= 16777619u;
                hash = (hash^Uint8( color >> (blueFirst ? 0 : 16) )) * 16777619u;
                hash = (hash^Uint8( color >> 8 )) * 16777619u;
                hash = (hash^Uint8( color >> (blueFirst ? 16 : 0) )) * 16777619u;
            }
        }
        return hash;
    }

    // Allocate the working buffers for the visualizer.
    template <class T> static bool allocate( ab::RenderArray<T> &ptr, unsigned count )
    {
        if ( !count )
            return true;
        ptr = ab::renderArray<T>( count );
        return bool( ptr );
    }

    // Prepare the resources required by the selected workload.
    bool prepare( )
    {
        const auto &p = layout;
        if ( !allocate( rgb, p.rgb ) || !allocate( previous, p.previous ) ||
             !allocate( texture, p.texture ) || !allocate( indexed, p.indexed ) ||
             !allocate( history, p.history ) || !allocate( map, p.map ) || !allocate( echoX, p.echoX ) ||
             !allocate( echoY, p.echoY ) || !allocate( sampleX, p.sampleX ) ||
             !allocate( sampleY, p.sampleY ) || !allocate( waves, p.wave ) || !allocate( scanline, p.fw ) )
            return false;
        if ( previous )
            std::fill_n( previous.get( ), p.previous, 0 );
        if ( effect == Avs )
            std::fill_n( rgb.get( ), p.rgb, 0 );
        if ( history )
            std::fill_n( history.get( ), p.history, 0 );
        makeAudio( );
        Effect fx = effect;
        for ( int i = 0; i < 256; ++i )
        {
            palette[i] = (std::min( 255, i * 3 )<<16) | (i<<8) | ((i*i)/255);
            solar[i] = Uint8( (4*i*(255-i)+127) / 255 );
        }
        for ( int x = 0; x < w; ++x )
            sampleX[x] = p.texture ? std::min( x * (p.fw-1) * 256 / (w-1), (p.fw-1) * 256 - 1 )
                                   : x * 512 / w;
        for ( unsigned y = 0; y < p.sampleY; ++y )
            sampleY[y] =
                Uint16( std::min( int( y ) * (p.fh-1) * 32 / (h-1), (p.fh-1) * 32 - 1 ) );
        if ( fx == Geiss )
        {
            for ( int y = 0; y < h; ++y )
                for ( int x = 0; x < w; ++x )
                {
                    int dx = x - w / 2, dy = y - h / 2;
                    int u = std::clamp( x * 16 - dx / 3 + dy / 4, 0, (w-2) * 16 );
                    int v = std::clamp( y * 16 - dy / 3 - dx / 4, 0, (h-2) * 16 );
                    int a = u & 15, b = v & 15;
                    // Weights sum to 255 to fade feedback, including integer samples.
                    int wa = (16-a) * (16-b), wb = a * (16-b), wc = (16-a) * b, wd = a * b;
                    if ( wa )
                        --wa;
                    else if ( wb )
                        --wb;
                    else if ( wc )
                        --wc;
                    else
                        --wd;
                    map[y * w + x] = { (v/16) * w + u / 16, Uint8( wa ), Uint8( wb ), Uint8( wc ),
                                       Uint8( wd ) };
                }
        }
        if ( fx == Milk1 )
        {
            for ( int x = 0; x < p.fw; ++x )
                echoX[x] = p.fw - 1 - (p.fw/2+(x-p.fw/2)*4/5);
            for ( int y = 0; y < p.fh; ++y )
                echoY[y] = p.fh / 2 + (y-p.fh/2) * 4 / 5;
        }
        return true;
    }

    // Generate audio samples for the visualizer.
    void makeAudio( )
    {
        // 15*(0.53 + 0.47*sin(a))*sin(p) =
        // 7.95*sin(p) + 3.525*(cos(p-a) - cos(p+a)).
        // Build both Q20 waves once per bank. Q30 rotation advances by 2*pi/512.
        constexpr int unit = 1 << 20;
        constexpr int stepSin = 13176464, stepCos = 1073660973;
        int carrier[512], side[512];
        int s = 0, c = 1 << 30;
        for ( int i = 0; i <= 128; ++i )
        {
            int q22 = (s+128) >> 8;
            int a = (159*q22+40) / 80, b = (141*q22+80) / 160; // 7.95 and 3.525 in Q20
            carrier[i] = carrier[256 - i] = a;
            side[i] = side[256 - i] = b;
            carrier[(256+i) & 511] = carrier[(512-i) & 511] = -a;
            side[(256+i) & 511] = side[(512-i) & 511] = -b;
            int next = int( (int64_t( s )*stepCos+int64_t( c )*stepSin+(1<<29)) >> 30 );
            c = int( (int64_t( c )*stepCos-int64_t( s )*stepSin+(1<<29)) >> 30 );
            s = next;
        }
        static constexpr int bins[] = { 4, 9, 17, 26, 41, 63, 85, 111 };
        for ( int f = 0; f < 64; ++f )
        {
            int samples[512] = {};
            for ( int b = 0; b < 8; ++b )
            {
                int phase = f * 8 + b * 32, levelPhase = f * 8 + b * 72;
                for ( int x = 0; x < 512; ++x, phase += bins[b] )
                    samples[x] += carrier[phase & 511] + side[(phase+128-levelPhase) & 511] -
                                  side[(phase+128+levelPhase) & 511];
            }
            for ( int x = 0; x < 512; ++x )
                waves[f * 512 + x] = Sint8( samples[x] / unit );
        }
    }

    // Draw the oscilloscope waveform.
    template <typename T> void scope( ab::RenderArray<T> &pixels, T color, const Sint8 *wave )
    {
        int last = h / 2 + wave[0] * h / 256;
        for ( int x = 0; x < w; ++x )
        {
            int y = h / 2 + wave[sampleX[x]] * h / 256;
            for ( int row = std::min( last, y ); row <= std::max( last, y ); ++row )
                pixels[row * w + x] = color;
            last = y;
        }
    }

    // Warp the previous frame into the output buffer.
    void warp( const Sint8 *wave )
    {
        scope( history, Uint8( 255 ), wave );
        const size_t tapCount = layout.map;
        for ( size_t i = 0; i < tapCount; ++i )
        {
            const Tap &t = map[i];
            const Uint8 *p = history.get( ) + t.index;
            indexed[i] = (p[0]*t.a+p[1]*t.b+p[w]*t.c+p[w + 1]*t.d) >> 8;
        }
        indexed.swap( history );
    }

    // Blur the visualization buffer.
    void blur( const Sint8 *wave )
    {
        scope( previous, Pixel( blueFirst ? 0x66ccff : 0xffcc66 ) << paddingShift, wave );
        // AVS normal blur with rounding disabled. Hold a black one-pixel border.
        const int right = w - 1, bottom = h - 1;
        for ( int y = 1; y < bottom; ++y )
            for ( int x = 1; x < right; ++x )
            {
                const Pixel *p = &previous[y * w + x];
                rgb[y * w + x] = ((p[0]>>1)&0x7f7f7f7f) + ((p[-1]>>3)&0x1f1f1f1f) +
                                 ((p[1]>>3)&0x1f1f1f1f) + ((p[-w]>>3)&0x1f1f1f1f) +
                                 ((p[w]>>3)&0x1f1f1f1f);
            }
        for ( int y = 0; y < h; ++y )
            rgb[y * w] = rgb[y * w + w - 1] = 0;
        previous.swap( rgb );
    }

    // Combine the visualization layers.
    void composite( Effect fx, const Sint8 *wave, int frame )
    {
        int fw = layout.fw, fh = layout.fh, level = 0;
        for ( int i = 0; i < 512; i += 8 )
            level += abs( wave[i] );
        milk::warp( previous.get( ), texture.get( ), fw, fh, frame, level / 64, fx == Milk1 );
        milk::drawWave( texture.get( ), fw, fh, wave, frame, fx == Milk1, blueFirst );
        // The old feedback plane is now free for the display-only composite.
        for ( int y = 0; y < fh; ++y )
        {
            const Pixel *row = &texture[y * fw];
            Pixel *out = &previous[y * fw];
            if ( fx == Milk1 )
            {
                const Pixel *echo = &texture[echoY[y] * fw];
                for ( int x = 0; x < fw; ++x )
                    out[x] = milk::mix( row[x], echo[echoX[x]], 12 );
            }
            else
            {
                for ( int x = 0; x < fw; ++x )
                {
                    Pixel p = row[x];
                    out[x] = (solar[p >> 16]<<16) | (solar[(p>>8) & 255]<<8) | solar[p & 255];
                }
            }
        }
        for ( int y = 0; y < h; ++y )
        {
            int v = sampleY[y];
            const Pixel *row = &previous[(v>>5) * fw];
            for ( int x = 0; x < fw; ++x )
                scanline[x] = milk::mix( row[x], row[fw + x], v & 31 );
            for ( int x = 0; x < w; ++x )
            {
                int u = sampleX[x], col = u >> 8;
                rgb[y * w + x] = milk::mix( scanline[col], scanline[col + 1], (u>>3) & 31 ) << paddingShift;
            }
        }
        previous.swap( texture );
    }

    // Return the visualizer's output pixels.
    void *pixels( ) const
    {
        if ( effect == Geiss )
            return history.get( );
        return effect == Avs ? previous.get( ) : rgb.get( );
    }

    // Render the current workload frame.
    void render( int frame )
    {
        Effect fx = effect;
        int f = frame % 64;
        const Sint8 *wave = waves.get( ) + 512 * f;
        switch ( fx )
        {
        case Geiss:
            warp( wave );
            break;
        case Avs:
            blur( wave );
            break;
        case Milk1:
        case Milk2:
            composite( fx, wave, frame );
            break;
        default:
            break;
        }
    }
};

// Wrap the visualizer output in an SDL surface.
inline SDL_Surface *sourceSurface( Scene &scene )
{
    Effect fx = scene.effect;
    int w = scene.w, h = scene.h;
    SDL_Surface *src = SDL_CreateRGBSurfaceFrom( scene.pixels( ), w, h, fx == Geiss ? 8 : 32,
                                                  w * (fx == Geiss ? 1 : 4), fx == Geiss ? 0 : scene.redMask,
                                                  fx == Geiss ? 0 : scene.greenMask, fx == Geiss ? 0 : scene.blueMask, 0 );
    if ( !src )
        return nullptr;
    if ( fx == Geiss )
    {
        SDL_Color colors[256];
        for ( int i = 0; i < 256; ++i )
        {
            Pixel p = scene.palette[i];
            colors[i] = { Uint8( p >> 16 ), Uint8( p >> 8 ), Uint8( p ), 0 };
        }
        SDL_SetColors( src, colors, 0, 256 );
    }
    return src;
}
}
