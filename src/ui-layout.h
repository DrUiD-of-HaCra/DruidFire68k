#pragma once
#include <algorithm>
#include "version.h"
enum {
    TabAbout,
    TabSystem,
    TabBenchmarks = TabSystem + INFO_SECTIONS,
    TabResults,
    TabCount
};
constexpr int tabButtonBase = 100;
// All coordinates refer to SDL client pixels; no scale or border offset.
struct UILayout {
    int w, h, contentY = 54, tableY, listY, listH, rows, rowH = 18, footerY, detailY, detailH, creditY;
    int left = 8, listW, barX, barW = 16, resultControlStep, controlH = 22, controlStep = 26, tableH = 20,
        tabY, tabH;
    bool lowTop, small;

    // Select the small font for compact layouts.
    static bool usesSmallFont( int width )
    {
        return width <= 400;
    }

    // Check whether credits need the compact layout.
    static bool compactCredits( int width, int height )
    {
        return usesSmallFont( width ) || height < 250;
    }
    static constexpr char title[] = "DruidFire " DRUIDFIRE_VERSION " by Daniel 'DrUiD' Betke 2026";

    // Calculate the right boundary of the title area.
    int titleRight( int tab ) const
    {
        return w - (tab == TabResults ? (small ? 106 : 170) : 0);
    }

    // Wrap the title to the available width.
    bool wrapTitle( int tab ) const
    {
        return titleRight( tab ) - 16 < int( sizeof( title ) - 1 ) * 6;
    }

    // Calculate the line spacing used for credits.
    int creditPitch( ) const
    {
        return compactCredits( w, h ) ? 10 : 15;
    }

    // Calculate control positions for the given window size.
    UILayout( int width, int height, int tab, int creditLines = 0, bool catalogue = false ) : w( width ), h( height )
    {
        lowTop = h < 216 || (tab==TabResults&&h<268);
        if ( lowTop )
        {
            contentY = 44;
            rowH = 16;
        }
        if ( tab == TabResults && w < 580 )
            rowH = 30;
        footerY = h - (h < 216 ? 20 : 24);
        barX = w - 24;
        listW = w - 40;
        detailH = tab == TabAbout ? 0 : tab < TabBenchmarks ? 30 : (h >= 400 ? 64 : h >= 300 ? 36 : 0);
        resultControlStep = h < 190 ? 21 : 24;
        small = usesSmallFont( w );
        tabY = lowTop ? 22 : 28;
        tabH = lowTop ? 20 : 22;
        if ( small )
        {
            tabY = 14;
            tabH = 13;
            contentY = 29;
            controlH = 13;
            controlStep = resultControlStep = 15;
            tableH = 12;
            rowH = tab == TabResults ? 21 : 11;
            footerY = h - 20;
            barW = 10;
            barX = w - barW - 3;
            listW = barX - left - 2;
            detailH = tab == TabAbout ? 0 : tab < TabBenchmarks ? 17 : 12;
            if ( wrapTitle( tab ) )
            {
                tabY += 8;
                contentY += 8;
            }
        }
        if ( creditLines && small )
            detailH = 0;
        if ( creditLines && !small && h < 250 )
        {
            controlStep = 18;
            controlH = 16;
            tableH = 15;
        }
        if ( catalogue )
        {
            detailH = 0;
            tableH = small ? 15 : 24;
            resultControlStep += small ? 2 : h >= 216 ? 4 : 0;
        }
        creditY = footerY - creditLines * creditPitch( );
        if ( tab == TabBenchmarks )
        {
            int minimumRows = small && !creditLines ? 5 : 1;
            int toolbarRoom = creditY - detailH - 4 - minimumRows * rowH - tableH - contentY - 2;
            if ( 3 * controlStep + controlH > toolbarRoom )
            {
                controlH = std::max( small ? 10 : 13, std::min( controlH, (toolbarRoom-6) / 4 ) );
                controlStep = controlH + 2;
            }
        }
        tableY = tab == TabBenchmarks ? contentY + 3 * controlStep + controlH + 2
                 : tab == TabResults  ? contentY + (catalogue ? 2 : 3) * resultControlStep
                                      : contentY;
        listY = tab < TabBenchmarks ? contentY : tableY + tableH;
        rows = std::max( 1, (creditY-detailH-4-listY) / rowH );
        listH = rows * rowH;
        detailY = creditY - detailH;
    }

    // Calculate the horizontal position of a layout cell.
    int cellX( int i, int n ) const
    {
        int margin = small ? 3 : left;
        return margin + i * (w-2*margin) / n;
    }

    // Calculate the width of a layout cell.
    int cellW( int n ) const
    {
        return small ? (w-6) / n - 1 : (w-16) / n - 4;
    }
};
