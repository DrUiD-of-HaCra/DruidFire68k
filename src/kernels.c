#include <stdint.h>
#include <string.h>
#include <math.h>

/* A compiler barrier retains every dependency; this is a workload comparison,
 * not a measurement of the CPU's instruction latency in clock cycles. */

// Run dependent or independent integer updates for the benchmark.
uint32_t integer_chain( unsigned iterations, int independent )
{
    uint32_t a = 1, b = 3, c = 5, d = 7;
    unsigned i;
#define UPDATE( v )                                                                                          \
    do                                                                                                       \
    {                                                                                                     \
        ( v ) = ( v ) * 1664525U + 1013904223U;                                                              \
        __asm__ volatile( "" : "+d"( v ) );                                                                 \
    }                                                                                                        \
    while ( 0 )
    for ( i = 0; i < iterations; i++ )
    {
        if ( independent )
        {
            UPDATE( a );
            UPDATE( b );
            UPDATE( c );
            UPDATE( d );
        }
        else
        {
            UPDATE( a );
            UPDATE( a );
            UPDATE( a );
            UPDATE( a );
        }
        __asm__ volatile( "" : "+d"( a ), "+d"( b ), "+d"( c ), "+d"( d ) );
    }
#undef UPDATE
    return a ^ b ^ c ^ d;
}

// Follow the indexed pointer chain and return the final position.
uint32_t pointer_walk( const uint32_t *p, unsigned count, uint32_t pos )
{
    unsigned i;
    for ( i = 0; i < count; i++ )
    {
        pos = p[pos];
        __asm__ volatile( "" : "+d"( pos ) : : "memory" );
    }
    return pos;
}

// Copy a benchmark block and keep the write visible to the compiler.
void copy_block( void *to, const void *from, unsigned bytes )
{
    memcpy( to, from, bytes );
    __asm__ volatile( "" ::: "memory" );
}
static int16_t wave[1024];
static unsigned phase[32];

// Initialize the waveform and starting phase of each voice.
void mixer_init( void )
{
    int i;
    for ( i = 0; i < 1024; i++ )
        wave[i] = (int16_t)(sin( i * 6.283185307179586 / 1024 )*20000);
    for ( i = 0; i < 32; i++ )
        phase[i] = i * 17;
}

// Mix the voices into interleaved stereo frames.
unsigned mix_block( int16_t *output, unsigned frames, int voices )
{
    unsigned i, sum = 0;
    int ch;
    for ( i = 0; i < frames; i++ )
    {
        int l = 0, r = 0;
        for ( ch = 0; ch < voices; ch++ )
        {
            int s = wave[(phase[ch]>>8) & 1023];
            phase[ch] += 1300 + ch * 67;
            l += s * (32-ch);
            r += s * (ch+1);
        }
        output[i * 2] = l / (32*voices);
        output[i * 2 + 1] = r / (32*voices);
        sum += (uint16_t)output[i * 2];
    }
    return sum;
}
