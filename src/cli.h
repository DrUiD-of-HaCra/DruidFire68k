// Console entry point, built against the same catalogue and measurements as the GUI.
#include <strings.h>

struct CliCategory {
    const char *name;
    int group;
};
static constexpr CliCategory cliCategories[] = { { "cpu", 0 },         { "memory", 1 },   { "audio", 2 },
                                                 { "2d", 3 },          { "3d", 4 },       { "demo", 6 },
                                                 { "visualizers", 7 }, { "graphics", 5 }, { "all", -1 },
                                                 { "opengl", 8 },      { "gl", 8 } };

// Print the available benchmark options.
static void cliHelp( )
{
    puts( "DruidFireCLI " DRUIDFIRE_VERSION " - Amiga 68k Benchmark Suite\n"
           "  --offline disables networking. --no-update-check skips only the startup check.\n"
           "  DruidFireCLI --list\n"
           "  DruidFireCLI --send FILE HOST PORT [/path/results.php]\n"
           "  DruidFireCLI --test ID | \"Test name\" [--resolution WIDTHxHEIGHT]\n"
           "  DruidFireCLI --category NAME [--resolution WIDTHxHEIGHT]\n"
           "Categories: cpu, memory, audio, 2d, 3d, demo, visualizers, graphics, all, opengl\n"
           "Examples:\n"
           "  DruidFireCLI --test \"Dhrystone 2.1\"\n"
           "  DruidFireCLI --category 3d --resolution 320x240 >RAM:3d.csv\n"
           "  DruidFireCLI --category opengl --resolution 320x200 >RAM:gl.csv\n"
           "  DruidFireCLI --test 62 --resolution 640x480 >RAM:canyon.csv\n"
           "Runs write CSV to standard output. Ctrl-C stops a run.\n"
           "Software graphics run offscreen (default 640x480). All and graphics exclude OpenGL.\n"
           "OpenGL uses the Workbench depth in a MiniGL window and includes presentation." );
    fputs( "Resolutions:", stdout );
    for ( const auto &size : sizes )
        printf( " %dx%d", size[0], size[1] );
    putchar( '\n' );
}

// Public IDs 48 and 49 belong to the withdrawn MK2 ports.
static int cliId( int index )
{
    return index + 1 + (index >= firstVisual ? 2 : 0);
}

// Run a benchmark selected on the command line.
static int cliTest( const char *arg )
{
    char *end = nullptr;
    long id = strtol( arg, &end, 10 );
    if ( end != arg && !*end )
    {
        for ( int i = 0; i < testCount; ++i )
            if ( cliId( i ) == id )
                return i;
        return -1;
    }
    for ( int i = 0; i < testCount; ++i )
        if ( !strcasecmp( arg, tests[i].name ) )
            return i;
    return -1;
}

// Parse command-line options and run the requested benchmarks.
int main( int argc, char **argv )
{
    bool offline = false, skipCheck = false;
    int kept = 1;
    for ( int i = 1; i < argc; ++i )
    {
        if ( !strcmp( argv[i], "--offline" ) )
        {
            offline = true;
        }
        else if ( !strcmp( argv[i], "--no-update-check" ) )
        {
            skipCheck = true;
        }
        else
        {
            argv[kept++] = argv[i];
        }
    }
    argc = kept;
    if ( !offline && !skipCheck )
    {
        startupUpdateCheck( );
    }
    if ( argc == 1 || (argc==2&&(!strcmp( argv[1], "--help" )||!strcmp( argv[1], "?" ))) )
    {
        cliHelp( );
        return 0;
    }
    if ( argc == 2 && !strcmp( argv[1], "--list" ) )
    {
        puts( "ID  Category            Test" );
        for ( int row = 0; row < testCount; ++row )
        {
            int i = testAtRow( row );
            printf( "%2d  %-18s  %s\n", cliId( i ), tests[i].category, tests[i].name );
        }
        return ferror( stdout ) ? 20 : 0;
    }
    if ( !strcmp( argv[1], "--send" ) )
    {
        if ( offline )
        {
            fputs( "--offline disables --send.\n", stderr );
            return 20;
        }
        if ( argc != 5 && argc != 6 )
        {
            fputs( "Usage: DruidFireCLI --send FILE HOST PORT [/path/results.php]\n", stderr );
            return 20;
        }
        CsvFile csv( fopen( argv[2], "rb" ) );
        const char *error = upload_result_file( csv.f, argv[3], argv[4], argc == 6 ? argv[5] : RESULT_UPLOAD_PATH );
        if ( error )
        {
            fprintf( stderr, "%s\n", error );
            return 20;
        }
        puts( "Server confirmed receipt." );
        return 0;
    }
    const char *test = nullptr, *categoryName = nullptr, *sizeArg = nullptr;
    for ( int i = 1; i < argc; i += 2 )
    {
        if ( i + 1 == argc )
        {
            fprintf( stderr, "Missing value for '%s'. Use --help.\n", argv[i] );
            return 20;
        }
        if ( !strcmp( argv[i], "--test" ) && !test && !categoryName )
            test = argv[i + 1];
        else if ( !strcmp( argv[i], "--category" ) && !test && !categoryName )
            categoryName = argv[i + 1];
        else if ( !strcmp( argv[i], "--resolution" ) && !sizeArg )
            sizeArg = argv[i + 1];
        else
        {
            fprintf( stderr, "Unexpected option '%s'. Use --help.\n", argv[i] );
            return 20;
        }
    }
    if ( sizeArg )
    {
        int index = 0;
        for ( const auto &size : sizes )
        {
            char mode[24];
            snprintf( mode, sizeof( mode ), "%dx%d", size[0], size[1] );
            if ( !strcasecmp( sizeArg, mode ) )
                break;
            ++index;
        }
        if ( index == sizeof( sizes ) / sizeof( sizes[0] ) )
        {
            fprintf( stderr, "Unsupported resolution '%s'. Use --help for supported sizes.\n", sizeArg );
            return 20;
        }
        resolution = index;
    }
    std::vector<int> selection;
    if ( test )
    {
        int id = cliTest( test );
        if ( id < 0 )
        {
            fprintf( stderr, "Unknown test '%s'. Use --list.\n", test );
            return 20;
        }
        selection.push_back( id );
    }
    else if ( categoryName )
    {
        const CliCategory *group = nullptr;
        for ( const auto &category : cliCategories )
        {
            if ( !strcasecmp( categoryName, category.name ) )
            {
                group = &category;
                break;
            }
        }
        for ( int row = 0; row < testCount; ++row )
        {
            int id = testAtRow( row );
            if ( group ? chosenTest( group->group, id ) : !strcasecmp( categoryName, tests[id].category ) )
                selection.push_back( id );
        }
        if ( selection.empty( ) )
        {
            fprintf( stderr, "Unknown category '%s'. Use --help.\n", categoryName );
            return 20;
        }
    }
    else
    {
        fputs( "Expected --list, --test ID or name, or --category NAME. Use --help.\n", stderr );
        return 20;
    }
    AppResources resources;
    if ( SDL_Init( SDL_INIT_TIMER ) < 0 )
    {
        fprintf( stderr, "Timer: %s\n", SDL_GetError( ) );
        return 20;
    }
    if ( glTest( selection.front( ) ) && SDL_InitSubSystem( SDL_INIT_VIDEO ) == 0 )
    {
        desktopDepth = SDL_GetVideoInfo( )->vfmt->BitsPerPixel;
        depthIndex = desktopDepth == 16 ? 1 : 2;
    }
    hardware_read( &hw );
    label = "DruidFireCLI";
    if ( fputs( result_header( ), stdout ) < 0 )
        return 20;
    int status = 0;
    for ( int i : selection )
    {
        Result result = runTest( i, true );
        if ( !write_result( stdout, result ) )
        {
            fputs( "Cannot write benchmark CSV.\n", stderr );
            return 20;
        }
        if ( cancel )
            return 5;
        if ( result.status == "ERROR" )
            status = 20;
        if ( result.status == "SKIPPED" && !status )
            status = 5;
    }
    return status;
}
