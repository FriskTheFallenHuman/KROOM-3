/*
===========================================================================

Doom 3 BFG Edition GPL Source Code
Copyright (C) 1993-2012 id Software LLC, a ZeniMax Media company.

This file is part of the Doom 3 BFG Edition GPL Source Code ("Doom 3 BFG Edition Source Code").

Doom 3 BFG Edition Source Code is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Doom 3 BFG Edition Source Code is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Doom 3 BFG Edition Source Code.  If not, see <http://www.gnu.org/licenses/>.

In addition, the Doom 3 BFG Edition Source Code is also subject to certain additional terms. You should have received a copy of these additional terms immediately following the terms and conditions of the GNU General Public License which accompanied the Doom 3 BFG Edition Source Code.  If not, please request a copy in writing from id Software at the address below.

If you have questions concerning this license or the applicable additional terms, you may contact in writing id Software LLC, c/o ZeniMax Media Inc., Suite 120, Rockville, Maryland 20850 USA.

===========================================================================
*/

#include "precompiled.h"
#pragma hdrstop

#include "../../sys/stub/sys_stub.h"

#include <vector>
#include <map>
#include <algorithm>

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "imgui/imstb_truetype.h"

idCVar font_distance( "font_distance", "0", CVAR_SYSTEM | CVAR_BOOL, "Build a distance font instead of a coverage font" );
idCVar font_potSquare( "font_potSquare", "0", CVAR_SYSTEM | CVAR_BOOL, "Build a font using power of two square textures (and 36 Size Font)" );

// these must MATCH FONT_INFO_VERSION in Font_local.cpp!
static const int	FONT_INFO_VERSION = 42;
static const int	FONT_INFO_MAGIC = ( FONT_INFO_VERSION | ( 'i' << 24 ) | ( 'd' << 16 ) | ( 'f' << 8 ) );

static const int	FONT_POINT_SIZE = 48;			// the size idFontLocal::LoadFont asserts on
static const int	FONT_POINT_SIZE_POT = 36;
static const int	DISTANCE_SPREAD = 8;			// pixels around the glyph that hold distance information
static const int	DISTANCE_OVERSAMPLE = 4;		// coverage is rendered this much larger and then measured
static const int	GLYPH_GAP = 2;					// empty pixels between glyphs in the image, the renderer samples half a texel outside a glyph
static const int	MAX_IMAGE_SIZE = 8192;

struct exportGlyph_t
{
	int					glyphIndex;
	int					width;
	int					height;
	int					top;					// from the base line up to the top of the bitmap
	int					left;					// from the pen to the left side of the bitmap
	int					xSkip;
	int					s;
	int					t;
	std::vector<byte>	bitmap;					// width * height, 8 bit coverage or distance
};

struct exportChar_t
{
	uint32				codePoint;
	int					glyph;					// index into the glyph array
};

/*
========================
ReadWholeFile
========================
*/
static bool ReadWholeFile( const char* name, std::vector<byte>& out )
{
	idStr path = name;
	path.BackSlashesToSlashes();

	idFile* f = fileSystem->OpenFileRead( path.c_str() );
	if( f == NULL )
	{
		// maybe it is a real OS path
		f = fileSystem->OpenExplicitFileRead( name );
	}
	if( f == NULL )
	{
		return false;
	}

	out.resize( f->Length() );
	if( out.size() > 0 )
	{
		f->Read( &out[0], ( int )out.size() );
	}
	delete f;
	return true;
}

/*
========================
CollectCharacters

Every character the font has to be able to draw: ASCII plus everything that is used by the strings of the language.
========================
*/
static void CollectCharacters( const char* lang, std::vector<uint32>& chars )
{
	for( uint32 c = 32; c < 127; c++ )
	{
		chars.push_back( c );
	}

	idStr langFile;
	langFile.Format( "strings/%s.lang", lang );

	std::vector<byte> data;
	if( !ReadWholeFile( langFile.c_str(), data ) )
	{
		common->Warning( "Could not read %s, only exporting ASCII", langFile.c_str() );
	}
	else
	{
		data.push_back( 0 );
		int idx = 0;
		const int len = ( int )data.size() - 1;
		while( idx < len )
		{
			uint32 c = idStr::UTF8Char( &data[0], idx );
			// skip control characters, DEL, C1 controls and the byte order mark
			if( c < 32 || ( c >= 127 && c < 160 ) || c == 0xFEFF )
			{
				continue;
			}
			chars.push_back( c );
		}
	}

	std::sort( chars.begin(), chars.end() );
	chars.erase( std::unique( chars.begin(), chars.end() ), chars.end() );
}

/*
========================
RenderCoverageGlyph
========================
*/
static void RenderCoverageGlyph( const stbtt_fontinfo& font, float scale, exportGlyph_t& g )
{
	int x0, y0, x1, y1;
	stbtt_GetGlyphBitmapBoxSubpixel( &font, g.glyphIndex, scale, scale, 0.0f, 0.0f, &x0, &y0, &x1, &y1 );

	g.width = x1 - x0;
	g.height = y1 - y0;
	g.left = x0;
	g.top = -y0;
	g.bitmap.assign( ( size_t )g.width * g.height, 0 );

	if( g.width > 0 && g.height > 0 )
	{
		stbtt_MakeGlyphBitmap( &font, &g.bitmap[0], g.width, g.height, g.width, scale, scale, g.glyphIndex );
	}
}

/*
========================
RenderDistanceGlyph

Renders the glyph large, then measures for every output pixel the distance to the nearest outline.
128 is the outline, > 128 is inside, the range is +-DISTANCE_SPREAD pixels.
========================
*/
static void RenderDistanceGlyph( const stbtt_fontinfo& font, float scale, exportGlyph_t& g )
{
	const int hi = DISTANCE_OVERSAMPLE;
	const float hiScale = scale * hi;

	int hx0, hy0, hx1, hy1;
	stbtt_GetGlyphBitmapBoxSubpixel( &font, g.glyphIndex, hiScale, hiScale, 0.0f, 0.0f, &hx0, &hy0, &hx1, &hy1 );
	const int hw = hx1 - hx0;
	const int hh = hy1 - hy0;

	if( hw <= 0 || hh <= 0 )
	{
		g.width = g.height = g.left = g.top = 0;
		g.bitmap.clear();
		return;
	}

	std::vector<byte> cover( ( size_t )hw * hh, 0 );
	stbtt_MakeGlyphBitmap( &font, &cover[0], hw, hh, hw, hiScale, hiScale, g.glyphIndex );

	// outline points: the middle between every inside / outside pair of neighbouring pixels, in oversampled pixel units
	struct point_t
	{
		float x, y;
	};
	std::vector<point_t> edge;
	for( int y = 0; y < hh; y++ )
	{
		for( int x = 0; x < hw; x++ )
		{
			const bool in = cover[y * hw + x] >= 128;
			if( x + 1 < hw && in != ( cover[y * hw + x + 1] >= 128 ) )
			{
				edge.push_back( { x + 1.0f, y + 0.5f } );
			}
			if( y + 1 < hh && in != ( cover[( y + 1 ) * hw + x] >= 128 ) )
			{
				edge.push_back( { x + 0.5f, y + 1.0f } );
			}

			// the bitmap box is tight, ink that touches its border continues as empty space outside of it
			if( in )
			{
				if( x == 0 )
				{
					edge.push_back( { 0.0f, y + 0.5f } );
				}
				if( x == hw - 1 )
				{
					edge.push_back( { ( float )hw, y + 0.5f } );
				}
				if( y == 0 )
				{
					edge.push_back( { x + 0.5f, 0.0f } );
				}
				if( y == hh - 1 )
				{
					edge.push_back( { x + 0.5f, ( float )hh } );
				}
			}
		}
	}

	const int ox0 = ( int )floorf( hx0 / ( float )hi ) - DISTANCE_SPREAD;
	const int oy0 = ( int )floorf( hy0 / ( float )hi ) - DISTANCE_SPREAD;
	const int ox1 = ( int )ceilf( hx1 / ( float )hi ) + DISTANCE_SPREAD;
	const int oy1 = ( int )ceilf( hy1 / ( float )hi ) + DISTANCE_SPREAD;

	g.width = ox1 - ox0;
	g.height = oy1 - oy0;
	g.left = ox0;
	g.top = -oy0;
	g.bitmap.assign( ( size_t )g.width * g.height, 0 );

	const float maxDist = ( float )DISTANCE_SPREAD * hi;

	for( int y = 0; y < g.height; y++ )
	{
		for( int x = 0; x < g.width; x++ )
		{
			// centre of this output pixel in oversampled pixels relative to the origin of the oversampled bitmap
			const float cx = ( ox0 + x + 0.5f ) * hi - hx0;
			const float cy = ( oy0 + y + 0.5f ) * hi - hy0;

			const int ix = ( int )floorf( cx );
			const int iy = ( int )floorf( cy );
			const bool inside = ix >= 0 && iy >= 0 && ix < hw && iy < hh && cover[iy * hw + ix] >= 128;

			float best = maxDist * maxDist;
			for( size_t e = 0; e < edge.size(); e++ )
			{
				const float dx = edge[e].x - cx;
				const float dy = edge[e].y - cy;
				const float d2 = dx * dx + dy * dy;
				if( d2 < best )
				{
					best = d2;
				}
			}

			float dist = sqrtf( best ) / maxDist;			// 0 .. 1
			float v = inside ? 0.5f + 0.5f * dist : 0.5f - 0.5f * dist;
			int value = ( int )( v * 255.0f + 0.5f );
			g.bitmap[y * g.width + x] = ( byte )Max( 0, Min( 255, value ) );
		}
	}
}

/*
========================
PackGlyphs

Shelf packing, tallest glyphs first. Returns the used height or -1 if it does not fit in maxHeight.
========================
*/
static int PackGlyphs( std::vector<exportGlyph_t>& glyphs, const std::vector<int>& order, int width, int maxHeight )
{
	int x = GLYPH_GAP / 2;
	int y = GLYPH_GAP / 2;
	int shelfHeight = 0;

	for( size_t i = 0; i < order.size(); i++ )
	{
		exportGlyph_t& g = glyphs[order[i]];
		if( g.width <= 0 || g.height <= 0 )
		{
			g.s = g.t = 0;
			continue;
		}

		if( x + g.width + GLYPH_GAP > width )
		{
			x = GLYPH_GAP / 2;
			y += shelfHeight + GLYPH_GAP;
			shelfHeight = 0;
		}
		if( g.width + GLYPH_GAP > width || y + g.height + GLYPH_GAP > maxHeight )
		{
			return -1;
		}

		g.s = x;
		g.t = y;
		x += g.width + GLYPH_GAP;
		shelfHeight = Max( shelfHeight, g.height );
	}
	return y + shelfHeight + GLYPH_GAP / 2;
}

static int NextPow2( int v )
{
	int p = 1;
	while( p < v )
	{
		p <<= 1;
	}
	return p;
}

/*
========================
WriteTGA

32 bit uncompressed, bottom-left origin. RGB is white, alpha holds the coverage / distance.
========================
*/
static bool WriteTGA( const char* name, const std::vector<byte>& alpha, int width, int height )
{
	std::vector<byte> out( 18 + ( size_t )width * height * 4 );
	memset( &out[0], 0, 18 );
	out[2] = 2;											// uncompressed true color
	out[12] = ( byte )( width & 255 );
	out[13] = ( byte )( width >> 8 );
	out[14] = ( byte )( height & 255 );
	out[15] = ( byte )( height >> 8 );
	out[16] = 32;
	out[17] = 8;										// 8 alpha bits, bottom-left origin

	byte* dst = &out[18];
	for( int y = height - 1; y >= 0; y-- )
	{
		for( int x = 0; x < width; x++ )
		{
			*dst++ = 255;
			*dst++ = 255;
			*dst++ = 255;
			*dst++ = alpha[y * width + x];
		}
	}

	idFile* f = fileSystem->OpenFileWrite( name, "fs_basepath" );
	if( f == NULL )
	{
		return false;
	}
	f->Write( &out[0], ( int )out.size() );
	delete f;
	return true;
}

/*
========================
WriteDat

Layout read by idFontLocal::LoadFont():
	uint32 BE	magic
	short  BE	point size, ascender, descender, number of glyphs
	numGlyphs *	{ byte width, height; schar top, left; byte xSkip; byte pad; uint16 LE s, t }   10 bytes
	numGlyphs * uint32 LE	character index, sorted
========================
*/
static bool WriteDat( const char* name, int pointSize, int ascender, int descender,
					  const std::vector<exportChar_t>& chars, const std::vector<exportGlyph_t>& glyphs )
{
	idFile* f = fileSystem->OpenFileWrite( name, "fs_basepath" );
	if( f == NULL )
	{
		return false;
	}

	f->WriteBig( ( uint32 )FONT_INFO_MAGIC );
	f->WriteBig( ( short )pointSize );
	f->WriteBig( ( short )ascender );
	f->WriteBig( ( short )descender );
	f->WriteBig( ( short )chars.size() );

	for( size_t i = 0; i < chars.size(); i++ )
	{
		const exportGlyph_t& g = glyphs[chars[i].glyph];
		byte rec[10];
		rec[0] = ( byte )g.width;
		rec[1] = ( byte )g.height;
		rec[2] = ( byte )( signed char )g.top;
		rec[3] = ( byte )( signed char )g.left;
		rec[4] = ( byte )g.xSkip;
		rec[5] = 0;
		rec[6] = ( byte )( g.s & 255 );
		rec[7] = ( byte )( g.s >> 8 );
		rec[8] = ( byte )( g.t & 255 );
		rec[9] = ( byte )( g.t >> 8 );
		f->Write( rec, sizeof( rec ) );
	}

	for( size_t i = 0; i < chars.size(); i++ )
	{
		const uint32 c = chars[i].codePoint;
		byte rec[4] = { ( byte )( c & 255 ), ( byte )( ( c >> 8 ) & 255 ), ( byte )( ( c >> 16 ) & 255 ), ( byte )( ( c >> 24 ) & 255 ) };
		f->Write( rec, sizeof( rec ) );
	}

	delete f;
	return true;
}

/*
========================
ExportFont
========================
*/
static bool ExportFont( const char* ttfName, const char* lang )
{
	std::vector<byte> ttf;
	if( !ReadWholeFile( ttfName, ttf ) )
	{
		common->Printf( "Could not find file %s\n", ttfName );
		return false;
	}

	stbtt_fontinfo font;
	if( !stbtt_InitFont( &font, &ttf[0], stbtt_GetFontOffsetForIndex( &ttf[0], 0 ) ) )
	{
		common->Printf( "RegisterFont: Unable to read font file\n" );
		return false;
	}

	const bool distance = font_distance.GetBool();
	const bool potSquare = font_potSquare.GetBool();
	const int pointSize = potSquare ? FONT_POINT_SIZE_POT : FONT_POINT_SIZE;
	const float scale = stbtt_ScaleForMappingEmToPixels( &font, ( float )pointSize );

	// the loader asks for "newfonts/<name>/", it also maps ' ' and '-' to '_'
	idStr name = ttfName;
	name.BackSlashesToSlashes();
	name.StripPath();
	name.StripFileExtension();
	name.Replace( " ", "_" );
	name.Replace( "-", "_" );

	std::vector<uint32> codePoints;
	CollectCharacters( lang, codePoints );
	common->Printf( "%d total unique characters\n", ( int )codePoints.size() );

	// map characters to glyphs, several characters can share one glyph
	std::vector<exportGlyph_t> glyphs;
	std::vector<exportChar_t> chars;
	std::map<int, int> glyphSlot;

	for( size_t i = 0; i < codePoints.size(); i++ )
	{
		const int gi = stbtt_FindGlyphIndex( &font, ( int )codePoints[i] );
		if( gi == 0 )
		{
			continue;	// not in the font, the renderer falls back to '*'
		}

		std::map<int, int>::iterator it = glyphSlot.find( gi );
		int slot;
		if( it == glyphSlot.end() )
		{
			slot = ( int )glyphs.size();
			glyphSlot[gi] = slot;

			exportGlyph_t g;
			g.glyphIndex = gi;
			g.s = g.t = 0;

			int advance, lsb;
			stbtt_GetGlyphHMetrics( &font, gi, &advance, &lsb );
			g.xSkip = ( int )floorf( advance * scale + 0.5f );

			if( distance )
			{
				RenderDistanceGlyph( font, scale, g );
			}
			else
			{
				RenderCoverageGlyph( font, scale, g );
			}

			if( g.width > 255 || g.height > 255 || g.xSkip > 255 || g.top > 127 || g.top < -128 || g.left > 127 || g.left < -128 )
			{
				common->Warning( "glyph for character %u does not fit the 8 bit metrics of the .dat format, skipping it", codePoints[i] );
				glyphSlot.erase( gi );
				continue;
			}
			glyphs.push_back( g );
		}
		else
		{
			slot = it->second;
		}

		exportChar_t c;
		c.codePoint = codePoints[i];
		c.glyph = slot;
		chars.push_back( c );
	}

	if( chars.size() == 0 || chars.size() > 32767 )
	{
		common->Printf( "No usable characters ( %d )\n", ( int )chars.size() );
		return false;
	}

	common->Printf( "%d characters map to a glyph\n", ( int )chars.size() );
	common->Printf( "%d total unique glyphs\n", ( int )glyphs.size() );

	// pack, tallest first
	std::vector<int> order( glyphs.size() );
	long long usedArea = 0;
	for( size_t i = 0; i < glyphs.size(); i++ )
	{
		order[i] = ( int )i;
		usedArea += ( long long )glyphs[i].width * glyphs[i].height;
	}
	std::stable_sort( order.begin(), order.end(), [&glyphs]( int a, int b )
	{
		return glyphs[a].height > glyphs[b].height;
	} );

	int imageWidth = 0;
	int imageHeight = 0;
	long long bestArea = 0;
	for( int w = 64; w <= MAX_IMAGE_SIZE; w <<= 1 )
	{
		int h = PackGlyphs( glyphs, order, w, MAX_IMAGE_SIZE );
		if( h < 0 )
		{
			continue;
		}
		if( potSquare )
		{
			// square: the width has to hold the height too
			const int n = NextPow2( Max( w, h ) );
			if( n != w )
			{
				continue;
			}
			h = n;
		}
		else
		{
			h = ( h + 3 ) & ~3;
		}
		const long long area = ( long long )w * h;
		if( bestArea == 0 || area < bestArea )
		{
			bestArea = area;
			imageWidth = w;
			imageHeight = h;
		}
	}
	if( bestArea == 0 )
	{
		common->Printf( "Glyphs do not fit in a %d x %d image\n", MAX_IMAGE_SIZE, MAX_IMAGE_SIZE );
		return false;
	}
	// the packing of the chosen size is the one that has to be stored in the glyphs
	PackGlyphs( glyphs, order, imageWidth, MAX_IMAGE_SIZE );

	common->Printf( "Rendering to a %d x %d image with %g%% wasted space\n", imageWidth, imageHeight,
					100.0 * ( 1.0 - ( double )usedArea / ( ( double )imageWidth * imageHeight ) ) );

	std::vector<byte> image( ( size_t )imageWidth * imageHeight, 0 );
	for( size_t i = 0; i < glyphs.size(); i++ )
	{
		const exportGlyph_t& g = glyphs[i];
		for( int y = 0; y < g.height; y++ )
		{
			memcpy( &image[( size_t )( g.t + y ) * imageWidth + g.s], &g.bitmap[( size_t )y * g.width], g.width );
		}
	}

	idStr base;
	base.Format( "newfonts/%s/%i", name.c_str(), pointSize );

	idStr tgaName = base + ".tga";
	idStr datName = base + ".dat";

	int fontAscent, fontDescent, fontLineGap;
	stbtt_GetFontVMetrics( &font, &fontAscent, &fontDescent, &fontLineGap );
	const int ascender = ( int )ceilf( fontAscent * scale );
	const int descender = ( int )floorf( fontDescent * scale );

	if( !WriteTGA( tgaName.c_str(), image, imageWidth, imageHeight ) )
	{
		common->Printf( "Could not open %s\n", tgaName.c_str() );
		return false;
	}
	common->Printf( "Wrote %s\n", tgaName.c_str() );

	if( !WriteDat( datName.c_str(), pointSize, ascender, descender, chars, glyphs ) )
	{
		common->Printf( "Could not open %s\n", datName.c_str() );
		return false;
	}
	common->Printf( "Wrote %s\n", datName.c_str() );
	return true;
}

/*
========================
main

idFont <ttf> [-sys_lang <language>] [-fs_basepath <path>] [-fs_savepath <path>] [-font_distance [0|1]] [-font_potSquare [0|1]]
========================
*/
int main( int argc, char** argv )
{
	idStr ttf;
	idStr lang = ID_LANG_ENGLISH;

	for( int i = 1; i < argc; i++ )
	{
		const char* a = argv[i];
		if( a[0] == '-' || a[0] == '+' )
		{
			if( idStr::Icmp( a, "+set" ) == 0 )
			{
				i += 2;
				continue;
			}
			if( idStr::Icmp( a + 1, "sys_lang" ) == 0 && i + 1 < argc )
			{
				lang = argv[++i];
				continue;
			}
			if( i + 1 < argc && argv[i + 1][0] != '-' && argv[i + 1][0] != '+' )
			{
				i++;
			}
			continue;
		}
		if( ttf.IsEmpty() )
		{
			ttf = a;
		}
	}

	Tool_InitFramework( argc, argv, "fontconvert" );

	if( ttf.IsEmpty() )
	{
		common->Printf( "Usage: idFont <ttf> [-sys_lang <language>] [-fs_basepath <path>] [-fs_savepath <path>] [-font_distance [0|1]] [-font_potSquare [0|1]]\n" );
		Tool_ShutdownFramework();
		return 1;
	}

	const bool ok = ExportFont( ttf.c_str(), lang.c_str() );

	Tool_ShutdownFramework();
	return ok ? 0 : 1;
}
