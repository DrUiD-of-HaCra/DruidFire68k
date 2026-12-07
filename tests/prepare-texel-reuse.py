"""Build the experimental texel-reuse renderer from the production scan converter."""

from pathlib import Path
from textwrap import dedent, indent

root = Path( __file__ ).resolve( ).parents[1]
source = (root/'src/render-int.h').read_text( )
body = source[source.index( 'struct Renderer {' ) : source.rindex( '\n}' )]
body = body.replace( 'struct Renderer {', 'template <int Reuse> struct Renderer {', 1 )

# Locate each insertion by its source text and retain the indentation of the original line.
def insert_before( text, marker, snippet ):
    assert text.count( marker ) == 1, marker
    position = text.index( marker )
    start = text.rfind( '\n', 0, position ) + 1
    padding = text[start:position]
    assert not padding.strip( )
    return text[:start] + indent( dedent( snippet ).strip( '\n' ), padding ) + '\n' + text[start:]


body = insert_before(
    body, 'for ( int x = xl; x < xr; )',
    '''
    int cacheKey = -1, cacheRed = 0, cacheGreen = 0, cacheBlue = 0;
    uint32_t cachedColor = 0;
    int validUntil = -1;
    unsigned cachedChecker = 0;
    '''
)

branch = 'if constexpr ( Span == 0 )'
body = insert_before(
    body, branch,
    '''
    if constexpr ( Reuse >= 2 && Span == 1 )
    {
        if ( x >= validUntil )
        {
            int ix = u / z, iy = v / z;
            cachedChecker = ((ix>>6)+(iy>>6)) & 1;
            int last = xr - x - 1;
            if ( u < 0 || v < 0 || z <= 0 )
            {
                last = 0;
            }
            else
            {
                constexpr int cell = Reuse == 2 ? 1 : 64;
                int loU = (ix/cell) * cell, loV = (iy/cell) * cell;
                reuse::linearLimit( last, z, zp.dx, 1 );
                reuse::linearLimit( last, u - loU * z, up.dx - loU * zp.dx, 0 );
                reuse::linearLimit( last, (loU+cell) * z - u, (loU+cell) * zp.dx - up.dx, 1 );
                reuse::linearLimit( last, v - loV * z, vp.dx - loV * zp.dx, 0 );
                reuse::linearLimit( last, (loV+cell) * z - v, (loV+cell) * zp.dx - vp.dx, 1 );
            }
            validUntil = x + last + 1;
        }
        checker = cachedChecker;
    }
    '''
)
body = body.replace( branch, 'else ' + branch, 1 )

# Wrap just the material lookup so depth tests and blending still run for cache hits.
lookup = body.index( 'uint32_t t = materialRGB[checker];' )
start = body.rindex( 'if constexpr ( Style == 5 )', 0, lookup )
start = body.rindex( '\n', 0, start ) + 1
end = body.index( 'color = shades[checker][255];', lookup ) + len( 'color = shades[checker][255];' )
lookup = body[start:end]
padding = lookup[:len( lookup ) - len( lookup.lstrip( ) )]
cached_lookup = """\
bool hit = false;
int key = int( checker );
if constexpr ( Reuse == 1 )
{
    if constexpr ( Style >= 6 )
        key = (key<<8) | std::max( 0, std::min( 255, l >> 16 ) );
    hit = key == cacheKey;
    if constexpr ( Style == 5 )
        hit = hit && red == cacheRed && green == cacheGreen && blue == cacheBlue;
}
if ( hit )
{
    color = cachedColor;
}
else
{
"""
store_color = """\
    if constexpr ( Reuse == 1 )
    {
        cacheKey = key;
        cachedColor = color;
        cacheRed = red;
        cacheGreen = green;
        cacheBlue = blue;
    }
}"""
body = body[:start] + indent( cached_lookup, padding ) + indent( lookup, '    ' ) + '\n' + indent( store_color, padding ) + body[end:]

# The production header undefines its raster attribute after the class definition.
attribute = 'DRUIDFIRE_RASTER_NOINLINE'
start = source.rindex( '#if ', 0, source.index( '#define ' + attribute ) )
end = source.index( '#endif', start ) + len( '#endif' )
destination = root / 'build/texel-reuse'
destination.mkdir( exist_ok=True )
(destination/'renderer.h').write_text(
    '#pragma once\n#include "../../tests/texel_reuse.h"\n'
    + source[start:end] + '\nnamespace trial {\nusing namespace fast;\n'
    + body + '\n}\n#undef ' + attribute + '\n'
)
print( 'Prepared isolated renderer: final-color cache, texel runs, constant-color tile runs.' )
