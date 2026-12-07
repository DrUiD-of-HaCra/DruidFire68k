#pragma once
namespace ab {
constexpr unsigned animationHz = 50;

// Integer renderers sample a PAL tick and its Q16 fraction once per frame.
struct AnimationPose {
    unsigned tick, fraction;

    // Store the whole PAL tick and its fractional part.
    constexpr AnimationPose( unsigned tick, unsigned fraction = 0 ) : tick( tick ), fraction( fraction )
    {
    }

    // Convert elapsed seconds to PAL ticks and a Q16 fraction.
    static AnimationPose atSeconds( float seconds )
    {
        float ticks = seconds * animationHz;
        unsigned whole = unsigned( ticks );
        unsigned part = unsigned( (ticks-whole) * 65536.0f + 0.5f );
        return { whole + (part>>16), part & 65535 };
    }

    // Scale the animation time by the requested phase rate.
    unsigned phase( unsigned rate ) const
    {
        return tick * rate + (rate>>16) * fraction + (((rate&65535)*fraction)>>16);
    }
};
}
