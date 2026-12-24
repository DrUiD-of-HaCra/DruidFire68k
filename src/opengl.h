#pragma once

// SDL12-RTG exposes a fixed-function OpenGL subset through the MiniGL driver.
namespace glbench {

// One band fits Classic MiniGL's immediate and indexed paths.
struct Band {
    static constexpr int columns = 32, stride = columns + 1, batch = columns * 6;
    Uint16 order[batch];

    // Join adjacent rows with a consistent outward winding.
    void buildIndices( )
    {
        int n = 0;
        for ( int i = 0; i < columns; ++i )
        {
            int next = i + stride;
            for ( int index : { i, i + 1, next, next, i + 1, next + 1 } )
                order[n++] = index;
        }
    }

    // Submit two contiguous rows of positions and texture coordinates.
    void submit( const GLfloat (*xyz)[3], const GLfloat (*uv)[2] ) const
    {
        glVertexPointer( 3, GL_FLOAT, 0, xyz );
        glTexCoordPointer( 2, GL_FLOAT, 0, uv );
        glDrawElements( GL_TRIANGLES, batch, GL_UNSIGNED_SHORT, order );
    }
};

#include "gl-canyon.h"

struct Torus : Band {
    static constexpr int sides = 16, vertices = stride * (sides+1);
    GLfloat xyz[vertices][3], uv[2][vertices][2];
    float ringX[stride], ringY[stride], tubeR[sides + 1], tubeZ[sides + 1];

    // Close both seams exactly and mirror the checker rows on alternate bands.
    void build( )
    {
        buildIndices( );
        for ( int x = 0; x <= columns; ++x )
        {
            float a = 6.2831853f * (x%columns) / columns;
            ringX[x] = cosf( a );
            ringY[x] = sinf( a );
        }
        for ( int y = 0; y <= sides; ++y )
        {
            float b = 6.2831853f * (y%sides) / sides;
            tubeR[y] = cosf( b );
            tubeZ[y] = sinf( b );
            float radius = 1.15f + .46f * tubeR[y];
            for ( int x = 0; x <= columns; ++x )
            {
                int i = y * stride + x;
                xyz[i][0] = radius * ringX[x];
                xyz[i][1] = radius * ringY[x];
                xyz[i][2] = .46f * tubeZ[y];
                uv[0][i][1] = float( x ) / columns;
                uv[1][i][1] = 1 - uv[0][i][1];
            }
        }
    }

    // Inverse-rotate the eye-space light once, then dot it with the unit tube normals.
    void shade( float pitch, float yaw )
    {
        float sx = sinf( pitch ), cx = cosf( pitch ), sy = sinf( yaw ), cy = cosf( yaw );
        float ly = .48f * cx + .8f * sx, z = .8f * cx - .48f * sx;
        float lx = -.36f * cy - z * sy, lz = z * cy - .36f * sy;
        for ( int x = 0; x <= columns; ++x )
        {
            float radial = ringX[x] * lx + ringY[x] * ly;
            for ( int y = 0; y <= sides; ++y )
            {
                int i = y * stride + x;
                float dot = radial * tubeR[y] + lz * tubeZ[y];
                float u = .5f + .49f * dot;
                uv[0][i][0] = u;
                uv[1][i][0] = u;
            }
        }
    }

    // Keep each MiniGL submission to one band of 64 triangles in both paths.
    void draw( bool indexed ) const
    {
        for ( int y = 0; y < sides; ++y )
        {
            int base = y * stride;
            const auto &coords = uv[(y/4)&1];
            if ( indexed )
            {
                submit( xyz + base, coords + base );
                continue;
            }
            glBegin( GL_TRIANGLES );
            for ( Uint16 offset : order )
            {
                int i = base + offset;
                glTexCoord2f( coords[i][0], coords[i][1] );
                glVertex3f( xyz[i][0], xyz[i][1], xyz[i][2] );
            }
            glEnd( );
        }
    }
};

// Verify that an occluded red triangle cannot overwrite a nearer green one.
static bool checkDepth( int w, int h )
{
    glDepthMask( GL_TRUE );
    glLoadIdentity( );
    // Wazp3D can return the previous frame. Draw the same small probe twice.
    float half = 16.f / h;
    for ( int pass = 0; pass < 2; ++pass )
    {
        glClear( GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT );
        for ( int z : { -2, -3 } )
        {
            glColor3f( z == -3, z == -2, 0 );
            glBegin( GL_TRIANGLES );
            glVertex3f( -half, -half, z );
            glVertex3f( half, -half, z );
            glVertex3f( 0, half, z );
            glEnd( );
        }
        if ( pass == 0 )
            SDL_GL_SwapBuffers( );
    }
    GLubyte pixel[4] = {};
    glReadPixels( w / 2, h / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel );
    if ( pixel[1] > 200 && pixel[0] < 40 )
        return true;
    SDL_SetError( "MiniGL depth check expected green, got %d,%d,%d", pixel[0], pixel[1], pixel[2] );
    return false;
}

// Match the software reference's focal length, pose, face order and UVs.
static void tetrahedron( float degrees, bool textured )
{
    glTranslatef( 0, 0, -4.5f );
    glScalef( .9f, .9f, -.9f );
    glRotatef( degrees * .73f, 1, 0, 0 );
    glRotatef( degrees, 0, 1, 0 );
    for ( int face = 0; face < 4; ++face )
    {
        if ( !textured )
        {
            glColor3f( (face%3==0 ? 240 : 70) / 255.f, (face%3==1 ? 220 : 85) / 255.f,
                       (face%3==2 ? 235 : 110) / 255.f );
        }
        glBegin( GL_TRIANGLES );
        for ( int j = 0; j < 3; ++j )
        {
            const V3 &v = tetraVertices[tetraFaces[face][j]];
            if ( textured )
                glTexCoord2f( j == 2 ? .5f : float( j ), j == 2 );
            glVertex3f( v.x, v.y, v.z );
        }
        glEnd( );
    }
}

// Redraw one translucent panel and upload only its dirty rectangle.
static bool drawPanel( float phase )
{
    SDL_Rect panel = { 8, 8, 192, 32 };
    Uint32 background = SDL_MapRGBA( display->format, 10, 28, 54, 210 );
    Uint32 ink = SDL_MapRGBA( display->format, 76, 238, 204, 255 );
    if ( SDL_FillRect( display, &panel, background ) < 0 )
        return false;
    for ( int i = 0; i < 24; ++i )
    {
        int h = 15 + int( 10 * sinf( phase * 3 + i * .45f ) );
        SDL_Rect bar = { Sint16( 10 + i * 8 ), Sint16( 37 - h ), 5, Uint16( h ) };
        if ( SDL_FillRect( display, &bar, ink ) < 0 )
            return false;
    }
    SDL_UpdateRects( display, 1, &panel );
    return true;
}

struct Scene {
    GLuint texture = 0, sky = 0;
    bool wazp3D = false;
    RenderArray<Torus> torus;
    RenderArray<Canyon> canyon;
    RenderArray<Uint32> pixels;

    // Release client arrays and the texture before SDL replaces the context.
    ~Scene( )
    {
        if ( torus || canyon )
        {
            glDisableClientState( GL_TEXTURE_COORD_ARRAY );
            glDisableClientState( GL_VERTEX_ARRAY );
        }
        if ( texture )
            glDeleteTextures( 1, &texture );
        if ( sky )
            glDeleteTextures( 1, &sky );
    }

    // Upload the current RGBA buffer without requiring mipmaps.
    bool upload( GLuint &name, int side, GLint filter = GL_NEAREST )
    {
        glGenTextures( 1, &name );
        if ( !name )
            return false;
        glBindTexture( GL_TEXTURE_2D, name );
        glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter );
        glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter );
        glTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA, side, side, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.get( ) );
        return true;
    }

    // Build RGBA texels once, outside both the draw timer and the transfer test.
    bool prepare( int id, int w, int h )
    {
        glViewport( 0, 0, w, h );
        glClearColor( .06f, .11f, .19f, 1 );
        glMatrixMode( GL_PROJECTION );
        glLoadIdentity( );
        double scale = (id == glCanyon ? 1.5 : 1.8) * std::min( w, h );
        glFrustum( -w / scale, w / scale, -h / scale, h / scale, 1, id == glCanyon ? 128 : 20 );
        glMatrixMode( GL_MODELVIEW );
        glEnable( GL_DEPTH_TEST );
        glDepthFunc( GL_LESS );
        glDisable( GL_CULL_FACE );
        if ( !checkDepth( w, h ) )
            return false;
        glColor4f( 1, 1, 1, 1 );
        if ( id == glDepth )
            return true;
        const auto *renderer = reinterpret_cast<const char *>( glGetString( GL_RENDERER ) );
        wazp3D = renderer && strstr( renderer, "Wazp3D" );
        glEnable( GL_TEXTURE_2D );
        if ( id == glCanyon )
        {
            canyon = renderArray<Canyon>( 1 );
            pixels = renderArray<Uint32>( Canyon::texels );
            if ( !canyon || !pixels )
                return false;
            canyon[0].build( );
            canyon[0].landscape( pixels.get( ) );
            if ( !upload( texture, Canyon::side, GL_LINEAR ) )
                return false;
            Canyon::horizon( pixels.get( ) );
            if ( !upload( sky, Canyon::side, GL_LINEAR ) )
                return false;
            pixels.reset( );
            glEnableClientState( GL_VERTEX_ARRAY );
            glEnableClientState( GL_TEXTURE_COORD_ARRAY );
            return true;
        }
        int side = id == glBoing ? 256 : 64;
        int texels = side * side;
        pixels = renderArray<Uint32>( id == glStream ? 2 * texels : texels );
        if ( !pixels )
            return false;
        for ( int y = 0; y < side; ++y )
        {
            for ( int x = 0; x < side; ++x )
            {
                // U indexes diffuse intensity. V selects the stripe, even when streaming.
                Uint32 color = (boingTexel( x, y )<<8) | 255;
                if ( id != glBoing )
                {
                    int light = 42 + x + std::max( 0, x - 30 ) * 4;
                    bool amber = (y&4) != 0;
                    color = amber ? rgb( light, light * 3 / 5, light / 4 ) : rgb( light / 4, light, light );
                    color = (color<<8) | (id == glLayers ? 64 : 255);
                }
                pixels[y * side + x] = color;
            }
        }
        if ( id == glStream )
            memcpy( pixels.get( ) + texels, pixels.get( ), texels * sizeof( Uint32 ) );
        if ( !upload( texture, side ) )
            return false;
        if ( id == glBoing )
            return true;
        torus = renderArray<Torus>( 1 );
        if ( !torus )
            return false;
        torus[0].build( );
        if ( id != glImmediate )
        {
            glEnableClientState( GL_VERTEX_ARRAY );
            glEnableClientState( GL_TEXTURE_COORD_ARRAY );
        }
        if ( id == glLayers )
        {
            glEnable( GL_BLEND );
            glBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
        }
        return true;
    }

    // Make Wazp3D submit the last texture before the swap without writing colour or depth.
    void finishTexturedBatch( ) const
    {
        if ( !wazp3D )
            return;
        glLoadIdentity( );
        glDisable( GL_TEXTURE_2D );
        glDepthMask( GL_FALSE );
        glBegin( GL_TRIANGLES );
        for ( int i = 0; i < 3; ++i )
            glVertex3f( 0, 0, -18 );
        glEnd( );
        glDepthMask( GL_TRUE );
        glEnable( GL_TEXTURE_2D );
    }

    // Draw the chosen workload at a wall-clock pose without presenting it.
    bool draw( int id, float seconds ) const
    {
        float phase = seconds * animationHz * .04f;
        float degrees = phase * 57.29578f;
        glClear( GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT );
        if ( id == glCanyon )
        {
            canyon[0].draw( seconds, texture, sky );
            finishTexturedBatch( );
            return true;
        }
        if ( id <= glBoing )
        {
            glLoadIdentity( );
            tetrahedron( degrees, id == glBoing );
            return true;
        }
        if ( id == glStream )
        {
            // Scroll the source by changing the upload pointer, with no CPU resampling.
            int row = int( seconds * animationHz * .25f ) & 63;
            glTexSubImage2D( GL_TEXTURE_2D, 0, 0, 0, 64, 64, GL_RGBA, GL_UNSIGNED_BYTE,
                             pixels.get( ) + row * 64 );
        }
        if ( id == glLayers )
            glDepthMask( GL_FALSE );
        int layers = id == glLayers ? 8 : 1;
        for ( int i = 0; i < layers; ++i )
        {
            glLoadIdentity( );
            glTranslatef( 0, 0, -4.5f - .22f * (layers-1-i) );
            float pitch = degrees * .73f + 12 * i;
            glRotatef( pitch, 1, 0, 0 );
            glRotatef( degrees, 0, 1, 0 );
            torus[0].shade( pitch / 57.29578f, phase );
            torus[0].draw( id != glImmediate );
        }
        if ( id == glLayers )
            glDepthMask( GL_TRUE );
        if ( id == glOverlay )
            return drawPanel( phase );
        finishTexturedBatch( );
        return true;
    }
};

// Keep unknown driver attributes distinct from a confirmed zero.
static std::string attribute( SDL_GLattr name )
{
    int value;
    return SDL_GL_GetAttribute( name, &value ) == 0 ? number( value ) : "unknown";
}

// Describe the implementation without inferring hardware acceleration.
static std::string driverName( GLenum name )
{
    const GLubyte *s = glGetString( name );
    return s && *s ? reinterpret_cast<const char *>( s ) : "unknown";
}

// Probe a horizontal strip through the warm-up object, outside timed frames.
static bool sampleScene( int id, Result &r )
{
    GLubyte bg[4] = {};
    glReadPixels( 2, 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, bg );
    bool visible = false;
    unsigned hash = 2166136261u;
    for ( int i = -6; i <= 6; ++i )
    {
        GLubyte pixel[4] = {};
        glReadPixels( r.aw / 2 + i * r.ah / 16, r.ah / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel );
        for ( int c = 0; c < 3; ++c )
        {
            visible |= abs( int( pixel[c] ) - bg[c] ) > 24;
            hash = (hash^pixel[c]) * 16777619u;
        }
    }
    r.checksum = hash;
    if ( id == glOverlay )
    {
        GLubyte bar[4] = {};
        glReadPixels( 12, r.ah - 32, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, bar );
        if ( bar[0] > 110 || bar[1] < 190 || bar[2] < 160 )
            return false;
    }
    return visible;
}
}

// Open a fresh MiniGL context and bind only after the mode switch succeeds.
static bool openGLMode( int id, Result &r )
{
    if ( !SDL_WasInit( SDL_INIT_VIDEO ) )
    {
        r.detail = "OpenGL requires SDL video";
        return false;
    }
    if ( SDL_GL_SetAttribute( SDL_GL_DEPTH_SIZE, 16 ) < 0 ||
         SDL_GL_SetAttribute( SDL_GL_DOUBLEBUFFER, 1 ) < 0 || SDL_GL_LoadLibrary( nullptr ) < 0 )
    {
        r.detail = SDL_GetError( );
        return false;
    }
    if ( display && (display->flags&SDL_RESIZABLE) )
        uiMaximized = window_remember_size( );
    framePresenter.invalidate( );
    ui.release( );
    Uint32 mode = id == glOverlay ? SDL_OPENGLBLIT : SDL_OPENGL;
    display = SDL_SetVideoMode( r.rw, r.rh, r.rb, mode | (fullscreen ? SDL_FULLSCREEN : 0) );
    if ( !display )
    {
        r.detail = SDL_GetError( );
        return false;
    }
    window_client_size( &r.aw, &r.ah );
    r.ab = SDL_GetVideoInfo( )->vfmt->BitsPerPixel;
    if ( (display->flags&SDL_OPENGLBLIT) != mode || bool( display->flags & SDL_FULLSCREEN ) != fullscreen ||
         display->w != r.rw || display->h != r.rh || r.aw != r.rw || r.ah != r.rh || r.ab != r.rb )
    {
        r.detail = "MiniGL substituted the requested mode or client size";
        return false;
    }
    if ( id == glOverlay && (!display->pixels||display->format->BitsPerPixel!=32||display->pitch<4*r.rw) )
    {
        r.detail = "Missing SDL_OPENGLBLIT RGBA surface";
        return false;
    }
    if ( SDL_MiniGL_Bind( ) != 0 )
    {
        r.detail = SDL_GetError( );
        return false;
    }
    SDL_WM_SetCaption( tests[id].name, nullptr );
    r.detail = std::string( "MiniGL " ) + glbench::driverName( GL_RENDERER ) +
               " / " + glbench::driverName( GL_VERSION ) + ", depth=" + glbench::attribute( SDL_GL_DEPTH_SIZE ) +
               ", double=" + glbench::attribute( SDL_GL_DOUBLEBUFFER );
    if ( id == glOverlay )
        r.detail += ", overlay=RGBA32";
    r.detail += ". ";
    r.detail += tests[id].description;
    return true;
}

// Time draw submission and swap separately, including a final drain in total FPS.
static void runOpenGL( int id, Result &r )
{
    if ( !openGLMode( id, r ) )
    {
        r.status = "SKIPPED";
        return;
    }
    glbench::Scene scene;
    SDL_ClearError( );
    bool prepared = scene.prepare( id, r.aw, r.ah );
    if ( id == glCanyon && scene.wazp3D )
        r.detail += " Wazp3D adds one zero-area triangle after the sky.";
    GLenum error = glGetError( );
    if ( !prepared || error )
    {
        r.status = "SKIPPED";
        r.detail += " Setup failed, GL error " + number( error ) + " ";
        r.detail += *SDL_GetError( ) ? SDL_GetError( ) : "Check texture and mesh memory";
        return;
    }
    for ( int i = 0; i < 2; ++i )
    {
        bool ok = scene.draw( id, 0 );
        if ( i && ok )
            ok = glbench::sampleScene( id, r );
        error = glGetError( );
        if ( !ok || error )
        {
            r.status = "ERROR";
            r.detail += " Warm-up or pixel check failed, GL error " + number( error );
            return;
        }
        SDL_GL_SwapBuffers( );
    }
    glFinish( );
    double start = bench_now( ), draw = 0, swap = 0;
    double captionTime = start;
    unsigned n = 0, captionFrame = 0;
    do
    {
        double before = bench_now( );
        if ( !scene.draw( id, float( before - start ) ) )
        {
            r.status = "ERROR";
            r.detail += SDL_GetError( );
            break;
        }
        double submitted = bench_now( );
        SDL_GL_SwapBuffers( );
        double presented = bench_now( );
        draw += submitted - before;
        swap += presented - submitted;
        ++n;
        if ( pollCancel( ) )
        {
            r.status = "CANCELLED";
            break;
        }
        if ( !fullscreen && presented - captionTime >= 1 )
        {
            char caption[96];
            snprintf( caption, sizeof( caption ), "%s [MiniGL | FPS: %.1f]", tests[id].name,
                       (n-captionFrame) / (presented-captionTime) );
            SDL_WM_SetCaption( caption, nullptr );
            captionTime = presented;
            captionFrame = n;
        }
    }
    while ( bench_now( ) - start < duration );
    glFinish( );
    r.seconds = bench_now( ) - start;
    r.iterations = n;
    error = glGetError( );
    if ( error || r.seconds <= 0 )
    {
        r.status = "ERROR";
        r.detail += " Invalid measurement, GL error " + number( error );
    }
    if ( n && r.status == "OK" )
    {
        r.render = 1000 * draw / n;
        r.present = 1000 * swap / n;
        r.value = n / r.seconds;
    }
}
