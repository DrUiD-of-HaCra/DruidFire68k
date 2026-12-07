#pragma once

// Original cubemap128-v1 background loops, retained as an independent oracle.
template <class Canvas> void referenceCubemapFixed( Canvas &c, int sy, int cy )
{
    const ab::CubeMap &map = ab::cubeMap( );
    const int sp = 2448, cp = 16200;
    int z = 9 * std::min( c.w, c.h );
    for ( int y = 0; y < c.h; y++ )
    {
        int ry = 5 * (c.h-2*y-1), py = (ry*cp+z*sp) / 16384,
            pz = (z*cp-ry*sp) / 16384;
        for ( int x = 0; x < c.w; x++ )
        {
            int rx = 5 * (2*x+1-c.w);
            c.p[y * c.w + x] =
                c.encode( map.sample( (rx*cy+pz*sy) / 16384, py, (pz*cy-rx*sy) / 16384 ) );
        }
    }
}

// Render the floating-point reference cube map.
template <class Canvas> void referenceCubemap( Canvas &c, float time )
{
    const ab::CubeMap &map = ab::cubeMap( );
    float sy = sinf( time * .2f ), cy = cosf( time * .2f ), sp = sinf( .15f ), cp = cosf( .15f );
    float z = 9.f * std::min( c.w, c.h );
    for ( int y = 0; y < c.h; y++ )
        for ( int x = 0; x < c.w; x++ )
        {
            float rx = 5.f * (2*x+1-c.w), ry = 5.f * (c.h-2*y-1);
            float py = ry * cp + z * sp, pz = z * cp - ry * sp;
            c.p[y * c.w + x] = c.encode( map.sample( rx * cy + pz * sy, py, pz * cy - rx * sy ) );
        }
}
