// The last rows extend past the loop so a single band never needs split positions.
struct Canyon : Band {
    static constexpr int period = 128, visible = 77, side = 256, texels = side * side;
    static constexpr float step = 6.2831853f / period;
    static_assert( visible * batch / 3 + 2 + 1 <= 5000, "Budget includes the sky and Wazp3D batch completion" );
    static_assert( side == columns * 8 && side == period * 2, "Each terrain cell maps to 8 by 2 texels" );
    GLfloat xyz[(period+visible) * stride][3], uv[(period+1) * stride][2];

    // Follow the same periodic river centre for the terrain and camera.
    static float river( float t )
    {
        return 5.2f * sinf( 2 * t ) + 2.4f * sinf( 3 * t + .9f ) + 1.3f * sinf( 5 * t + .3f );
    }

    // Shape the channel, beaches, terraces and cliff rims in cross sections.
    void build( )
    {
        static constexpr float across[] = { 0, .8f, 1.6f, 2.4f, 3.2f, 3.6f, 4.8f, 5.4f, 6.6f,
                                           7.4f, 7.9f, 9.6f, 10.1f, 11.4f, 12, 14.5f, 25 };
        static constexpr float height[] = { 0, 0, 0, 0, 0, .2f, .43f, 1.1f, 1.5f,
                                           3, 5.2f, 5.6f, 9, 9.4f, 12.5f, 13, 14 };
        buildIndices( );
        for ( int z = 0; z < period + visible; ++z )
        {
            float t = (z%period) * step;
            float centre = river( t );
            for ( int sign : { -1, 1 } )
            {
                float a = t + sign * .72f;
                float width = 1 + .14f * sinf( 4 * a ) + .09f * sinf( 7 * a );
                float mesa = 1 + .26f * sinf( 3 * a ) + .14f * sinf( 7 * a ) + .09f * cosf( 13 * a );
                for ( int k = 0; k <= columns / 2; ++k )
                {
                    int x = columns / 2 + sign * k, i = z * stride + x;
                    float rock = k > 6 ? .18f * sinf( 23 * a + k ) + .1f * sinf( 43 * a + 2 * k ) : 0;
                    xyz[i][0] = centre + sign * (across[k]*width+rock);
                    xyz[i][1] = height[k] * mesa + rock;
                    xyz[i][2] = -float( z );
                    if ( z <= period )
                    {
                        uv[i][0] = float( x ) / columns;
                        uv[i][1] = float( z ) / period;
                    }
                }
            }
        }
    }

    // Bake directional sunlight and bands of sandstone into a continuous river map.
    void landscape( Uint32 *pixels ) const
    {
        unsigned seed = 193;
        for ( int z = 0; z < period; ++z )
        {
            for ( int x = 0; x < columns; ++x )
            {
                const auto *v = xyz + z * stride + x;
                float dx = v[1][0] - v[0][0], dy = v[1][1] - v[0][1];
                float nz = dx * (v[stride][1]-v[0][1]) - dy * (v[stride][0]-v[0][0]);
                float sun = (.76f*dy+.55f*dx+.34f*nz) / sqrtf( dx * dx + dy * dy + nz * nz );
                int light = int( 82 * std::max( 0.f, sun ) );
                for ( int j = 0; j < side / period; ++j )
                {
                    int row = z * 2 + j;
                    float edge = v[0][1] + (.25f+.5f*j) * (v[stride][1]-v[0][1]);
                    for ( int i = 0; i < side / columns; ++i )
                    {
                        int col = x * 8 + i, bank = abs( col * 2 - 255 ) / 2;
                        seed = seed * 1664525u + 1013904223u;
                        int grain = int( seed >> 28 ) - 8;
                        Uint32 color;
                        if ( bank < 32 )
                        {
                            int foam = bank > 29 || (seed>>24) < 4 ? 55 : 0;
                            int ripple = grain + int( (seed>>20) & 15 ) + bank + foam;
                            color = rgb( 18 + ripple, 115 + ripple, 128 + ripple );
                        }
                        else if ( bank < 48 )
                        {
                            int sand = grain + light / 2;
                            color = rgb( 201 + sand, 154 + sand, 90 + sand );
                        }
                        else
                        {
                            int layer = int( (edge+dy*(i+.5f)/8)*5 ) & 15;
                            int value = light + grain + (layer == 0 ? 30 : layer < 5 ? 13 : layer < 9 ? -9 : 0);
                            color = rgb( 128 + value, 55 + value * 4 / 5, 58 + value / 3 );
                        }
                        pixels[row * side + col] = (color<<8) | 255;
                    }
                }
            }
        }
    }

    // Paint a pale sun and two distant mesas above a warm horizon.
    static void horizon( Uint32 *pixels )
    {
        for ( int x = 0; x < side; ++x )
        {
            int ridge = 129 + int( 3 * sinf( x * .29f ) + 2 * sinf( x * .71f ) );
            int mesa = 132 + int( 3 * sinf( x * .15f ) + 5 * std::min( .65f, sinf( x * .33f ) ) );
            for ( int y = 0; y < side; ++y )
            {
                int h = std::min( 32, std::max( 0, y - 130 ) );
                int r2 = (x-143) * (x-143) + (y-142) * (y-142);
                int glow = std::max( 0, 60 - r2 / 4 );
                Uint32 color = rgb( std::min( 255, 252 - h * 6 + glow ), 179 - h * 2 + glow, 105 + h * 2 );
                if ( r2 <= 36 )
                    color = rgb( 255, 246, 187 );
                if ( y <= mesa )
                    color = rgb( 182, 104, 104 );
                if ( y <= ridge )
                    color = rgb( 112, 78, 105 );
                pixels[y * side + x] = (color<<8) | 255;
            }
        }
    }

    // Bank into the next bend and travel one full river loop every ten seconds.
    void draw( float seconds, GLuint terrain, GLuint sky ) const
    {
        float laps = seconds * .1f + 47.f / period;
        float distance = (laps-int( laps )) * period;
        int first = int( distance );
        float t = distance * step, eye = river( t ), altitude = 5.2f + 1.5f * sinf( 2 * t + .4f );
        float ahead = river( t + 7 * step );
        float yaw = float( atan( (ahead-eye) / 7 ) );
        float roll = 2.3f * (ahead+river( t - 7 * step )-2*eye);
        float pitch = .19f + .06f * sinf( 3 * t );

        glLoadIdentity( );
        glRotatef( roll, 0, 0, 1 );
        glPushMatrix( );
        glRotatef( pitch * 57.29578f, 1, 0, 0 );
        glRotatef( yaw * 57.29578f, 0, 1, 0 );
        glTranslatef( -eye, -altitude, distance );
        glBindTexture( GL_TEXTURE_2D, terrain );
        for ( int z = first; z < first + visible; ++z )
            submit( xyz + z * stride, uv + (z%period) * stride );
        glPopMatrix( );

        // Draw the sky behind the terrain last. Wazp3D then completes the final indexed bands.
        glDepthMask( GL_FALSE );
        glBindTexture( GL_TEXTURE_2D, sky );
        glBegin( GL_TRIANGLE_FAN );
        for ( int corner : { 0, 1, 3, 2 } )
        {
            float x = corner & 1 ? 1.5f : -1.5f;
            float y = corner & 2 ? 1.f : -1.f;
            glTexCoord2f( .5f + .21f * (yaw+x), .5f + .21f * (y-pitch) );
            glVertex3f( x * 112, y * 112, -112 );
        }
        glEnd( );
        glDepthMask( GL_TRUE );
    }
};
