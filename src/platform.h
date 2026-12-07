#pragma once
#define AB_STRING1( x ) #x
#define AB_STRING( x ) AB_STRING1( x )
#define BENCH_TARGET AB_STRING( BENCH_CPU )
#ifdef __cplusplus
extern "C" {
#endif
enum {
    INFO_SYSTEM,
    INFO_CPU,
    INFO_MEMORY,
    INFO_GRAPHICS,
    INFO_AUDIO,
    INFO_SECTIONS
};
typedef struct {
    int count[INFO_SECTIONS];
    char lines[INFO_SECTIONS][96][112];
    unsigned cpu_flags, cache_flags;
    char cpu[32];
    char graphics[80];
    char audio[80];
    char system[128];
    unsigned chip_kib, fast_kib;
} Hardware;
/* Measurement-time system information, also persisted with benchmark rows. */

// Create the result directory if necessary.
int ensure_results_directory( const char *path );

// Publish a completed temporary results file.
int publish_results_file( const char *temporary, const char *destination );

// Collect the system information stored with benchmark results.
void hardware_read( Hardware *h );

// Read the benchmark clock in seconds.
double bench_now( void );

// Check for a break request from the console.
int console_break_requested( void );

// Report free memory and the largest available block.
void memory_available( unsigned *free_bytes, unsigned *largest_block );
enum {
    MEMORY_BLOCK_COUNT = 16
};

// Measure the public memory blocks available for allocation.
void public_memory_blocks( unsigned *bytes, unsigned blocks[MEMORY_BLOCK_COUNT] );
typedef struct {
    unsigned chip, chip_largest, fast, fast_largest;
} MemorySnapshot;

// Record free and contiguous Chip and Fast RAM.
void memory_snapshot( MemorySnapshot *out );

// Initialize stack usage measurement.
int stack_probe_start( void );

// Report the observed stack use.
unsigned stack_probe_used( void );

// Return the capacity of the probed stack.
unsigned stack_probe_capacity( void );

// Check whether the application window is maximized.
int window_is_maximized( void );

// Set the zoom geometry for the application window.
void window_prepare_zoom( int maximized );

// Remember the current window dimensions for restoration.
int window_remember_size( void );

// Apply the client size limits to the window.
void window_size_limits( void );

// Expand the application window to its maximum size.
int window_maximize( void );

// Toggle between the normal and zoomed window sizes.
void window_toggle_zoom( void );

// Read the current window palette into RGB entries.
int window_read_palette( unsigned *rgb );

// Read window pixels into an ARGB buffer.
int window_readback( unsigned *argb, int width, int height );

// Copy ARGB pixels into the application window.
int window_upload_argb( const unsigned *argb, int width, int height );

// Read the width and height of the window client area.
void window_client_size( int *width, int *height );

// Read the dimensions of the public screen.
void public_screen_size( int *width, int *height );

// Measure the requested Dhrystone iterations.
int dhry_run( int runs, double *elapsed );

// Measure the double-precision Whetstone workload.
int whet_run( long passes, double *weighted_seconds, double *checksum );

// Measure the single-precision Whetstone workload.
int whet_run_single( long passes, double *weighted_seconds, double *checksum );
#ifdef __cplusplus
}
#endif
