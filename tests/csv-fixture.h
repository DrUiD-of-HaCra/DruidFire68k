// Private CSVs exercise the same file-backed readers as the interactive UI.
struct TestCsv {
    std::string path;

    // Initialize the temporary results fixture.
    TestCsv( )
    {
        char s[48];
        snprintf( s, sizeof( s ), "RAM:DruidFire-%08lx.csv", (unsigned long)this );
        path = s;
    }

    // Remove the temporary CSV fixture.
    ~TestCsv( )
    {
        remove( path.c_str( ) );
    }

    // Write the fixture data and read back its result rows.
    CsvRows write( const Rows &rows ) const
    {
        FILE *f = fopen( path.c_str( ), "w" );
        if ( !f )
            return {};
        fputs( result_header( ), f );
        for ( const Record &r : rows )
        {
            for ( size_t i = 0; i < r.size( ); ++i )
            {
                if ( i )
                    fputc( ',', f );
                fputs( csvquote( r[i] ).c_str( ), f );
            }
            fputc( '\n', f );
        }
        if ( fclose( f ) )
            return {};
        return read_results( path.c_str( ) );
    }
};

// Collect the decoded rows from the fixture.
static Rows testRows( const CsvRows &file )
{
    Rows rows;
    file.scan( [&]( long, const Record &row )
        {
        rows.push_back( row );
    } );
    return rows;
}

// Collect the file offsets of the fixture rows.
static std::vector<long> testOffsets( const CsvRows &file )
{
    std::vector<long> offsets;
    file.scan( [&]( long offset, const Record & )
        {
        offsets.push_back( offset );
    } );
    return offsets;
}
