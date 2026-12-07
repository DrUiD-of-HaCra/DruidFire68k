#pragma once
#include <algorithm>
// Pixel geometry is shared by drawing and hit testing, including tiny lists.
struct Scrollbar {
    int x = 864, y = 0, w = 16, h = 0, total = 0, page = 0, value = 0, grab = 0;
    bool dragging = false;

    // Calculate the highest allowed scroll offset.
    int maximum( ) const
    {
        return std::max( 0, total - page );
    }

    // Calculate the size of a scrollbar arrow.
    int arrowSize( ) const
    {
        return std::min( w, std::max( 1, h / 3 ) );
    }

    // Return the top of the scrollbar track.
    int trackY( ) const
    {
        return y + arrowSize( );
    }

    // Calculate the height of the scrollbar track.
    int trackHeight( ) const
    {
        return std::max( 1, h - 2 * arrowSize( ) );
    }

    // Calculate the scrollbar thumb height.
    int thumbHeight( ) const
    {
        return maximum( ) ? std::min( trackHeight( ),
                                       std::max( w + 4, trackHeight( ) * page / std::max( 1, total ) ) )
                          : trackHeight( );
    }

    // Map the scroll offset to the thumb position.
    int thumbY( ) const
    {
        return trackY( ) + (maximum( ) ? (trackHeight( )-thumbHeight( )) * value / maximum( ) : 0);
    }

    // Set the scrollbar range and geometry.
    void configure( int top, int height, int count, int visible, int position )
    {
        y = top;
        h = height;
        total = count;
        page = visible;
        value = std::max( 0, std::min( maximum( ), position ) );
    }

    // Check whether the pointer is inside the scrollbar.
    bool hit( int px, int py ) const
    {
        return px >= x && px < x + w && py >= y && py < y + h;
    }

    // Handle a press on a scrollbar arrow, track, or thumb.
    bool press( int px, int py )
    {
        if ( !hit( px, py ) )
            return false;
        if ( py < y + arrowSize( ) )
            value--;
        else if ( py >= y + h - arrowSize( ) )
            value++;
        else if ( py < thumbY( ) )
            value -= page;
        else if ( py >= thumbY( ) + thumbHeight( ) )
            value += page;
        else if ( maximum( ) )
        {
            dragging = true;
            grab = py - thumbY( );
        }
        value = std::max( 0, std::min( maximum( ), value ) );
        return true;
    }

    // Update the scroll offset during a drag.
    bool move( int py )
    {
        if ( !dragging )
            return false;
        int old = value;
        int travel = trackHeight( ) - thumbHeight( );
        if ( travel > 0 )
            value = std::max( 0, std::min( maximum( ), (py-grab-trackY( )) * maximum( ) / travel ) );
        return old != value;
    }
};
