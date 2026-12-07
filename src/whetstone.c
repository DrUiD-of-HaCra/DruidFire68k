#include <math.h>
#ifdef WHET_SINGLE
#define SPDP float
#define WHET_RUN whet_run_single
#else
#define SPDP double
#define WHET_RUN whet_run
#endif

// Read the Amiga benchmark clock in seconds.
extern double bench_now( void );

static double Check, TimeUsed, checks[9], section_times[9];

// Supply the upstream workload with double-precision timestamps.
static double dtime( void )
{
    return bench_now( );
}

// Transform the first four array elements in the original workload.
static void pa( SPDP e[4], SPDP t, SPDP t2 );

// Perform the upstream array-indexing workload.
static void po( SPDP e[4], long j, long k, long l );

// Perform the upstream procedure-call workload.
static void p3( SPDP *x, SPDP *y, SPDP *z, SPDP t, SPDP t1, SPDP t2 );

// Collect each section's measurement and result.
static void pout( char *title, float ops, int type, double value, double seconds, int cal, int section )
{
    checks[section] = value;
    section_times[section] = seconds;
    Check += value;
    TimeUsed += seconds;
}

// Run the upstream implementation in this precision.
static void whetstones( long xtra, long x100, int calibrate );

#include "whet-kernel.inc"

// Run the eight sections in the selected precision and validate their results.
int WHET_RUN( long passes, double *weighted_seconds, double *checksum )
{
    int i;
    TimeUsed = 0;
    whetstones( passes, 100, 1 );
    *weighted_seconds = TimeUsed;
    *checksum = Check;
    for ( i = 1; i <= 8; ++i )
    {
        if ( !isfinite( checks[i] ) || section_times[i] < 0 )
        {
            return 0;
        }
    }
    return checks[3] == 1.0 && checks[4] == 12.0 && checks[7] == 3.0
        && checks[6] > 0.9 && checks[6] < 1.1;
}
