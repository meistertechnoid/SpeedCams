// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#pragma once
#include "cluster/hudterm_junction.hpp"
#include "cluster/6wb/6wb_shield_bitmap.hpp"

namespace nbt { namespace hudterm { namespace wb {
enum { SignSize = 40, SignInner = 30, SignBitmapX = SignSize + 6 };

// Rounded numerals on a 20 x 32 grid. White contours open the counters.
// Округлые цифры на сетке 20 x 32. Внутренние просветы закрашиваются белым.
struct SignContour { unsigned digit, colour, count; uint8_t xy[64]; };
inline void signDigits(Picture& out, int limit, int scale, int side = SignSize) {
    static const SignContour contours[] = {
        {0,3,16,{8,0,12,0,16,2,18,4,20,10,20,22,18,28,16,30,12,32,8,32,4,30,2,28,0,22,0,10,2,4,4,2}},
        {0,4,12,{8,5,12,5,14,7,15,11,15,21,14,25,12,27,8,27,6,25,5,21,5,11,6,7}},
        {1,3,9,{3,6,7,5,10,3,11,0,16,0,16,32,10,32,10,10,3,12}},
        {2,3,23,{0,10,1,5,4,2,7,0,14,0,18,3,20,7,20,12,18,16,8,25,7,27,20,27,20,32,0,32,1,26,4,22,12,15,14,12,14,8,12,5,8,5,6,7,6,10}},
        {3,3,30,{0,9,2,4,5,1,10,0,15,1,19,5,19,11,16,15,19,18,20,22,19,27,15,31,10,32,5,31,1,27,0,22,6,22,7,25,10,27,13,26,14,23,13,19,8,18,8,13,12,12,13,9,12,6,9,5,6,7,6,9}},
        {4,3,11,{11,0,17,0,17,20,20,20,20,25,17,25,17,32,11,32,11,25,0,25,0,19}},
        {4,4,3,{11,9,11,20,5,20}},
        {5,3,24,{2,0,19,0,19,5,7,5,6,12,10,10,15,11,19,14,20,20,19,26,16,30,10,32,4,31,1,27,0,23,6,23,8,26,12,26,14,23,14,18,12,16,8,16,6,18,0,18}},
        {6,3,24,{20,8,14,8,13,6,10,5,7,6,5,10,5,15,8,12,14,12,18,14,20,18,20,25,18,29,14,32,6,32,2,29,0,24,0,10,2,5,5,2,8,0,14,0,18,3,19,5}},
        {6,4,12,{8,16,12,16,14,18,15,20,15,23,14,25,12,27,8,27,6,25,5,23,5,20,6,18}},
        {7,3,10,{0,0,20,0,20,5,15,14,11,24,10,32,3,32,5,22,13,6,0,6}},
        {8,3,20,{10,0,15,1,19,5,19,11,16,15,19,18,20,23,19,27,15,31,10,32,5,31,1,27,0,23,1,18,4,15,1,11,1,6,4,2,6,1,8,0}},
        {8,4,8,{10,5,13,6,14,9,13,12,10,13,7,12,6,9,7,6}},
        {8,4,8,{10,17,13,18,14,22,13,26,10,27,7,26,6,22,7,18}}
    };
    const int count = limit >= 100 ? 3 : limit >= 10 ? 2 : 1;
    // Keep the numerals proportional when the same sign is drawn at different sizes.
    const int zoom=side>=80 ? (side/42>2 ? side/42 : 2) : (side>=60 ? 2 : 1);
    const int width = (count == 3 ? 7 : 10)*zoom, height = (count == 3 ? 12 : 16)*zoom;
    const int span = count*width + (count-1)*2;
    for (int col=count-1; col>=0; --col, limit/=10) {
        const unsigned digit = limit%10;
        for (size_t j=0; j<sizeof(contours)/sizeof(*contours); ++j) {
            const SignContour& path = contours[j];
            if (path.digit != (digit == 9 ? 6 : digit)) continue;
            Item item;
            item.colour = path.colour;
            item.poly.type = kPolygon;
            for (unsigned i=0; i<path.count; ++i) {
                int x = path.xy[2*i], y = path.xy[2*i+1];
                if (digit == 9) { x = 20-x; y = 32-y; }
                const int left = (side-span)*scale/2 + col*(width+2)*scale;
                const int top = (side-height)*scale/2;
                const int px = left + (x*(width*scale-1)+10)/20;
                const int py = top + (y*(height*scale-1)+16)/32;
                item.poly.pts.push_back(shapes::pt(px,py));
            }
            out.push_back(item);
        }
    }
}

inline Picture cameraSignPicture(int limit) {
    Picture picture;
    for (int ring=0; ring<2; ++ring) {
        Item disc;
        disc.colour = ring ? 4 : 5;
        disc.poly.type = kPolygon;
        // Convex pixel boundaries mirrored around (19.5, 19.5).
        // Выпуклые контуры пикселей с центром (19,5; 19,5).
        static const Point outer[] = {{0,16},{1,13},{3,9},{5,6},{6,5},{9,3},{13,1},{16,0}};
        static const Point inner[] = {{5,17},{6,14},{7,12},{9,9},{12,7},{14,6},{17,5}};
        const Point* edge = ring ? inner : outer;
        for (int q=0; q<4; ++q) for (int i=0; i<(ring ? 7 : 8); ++i) {
            Point pt = edge[i];
            for (int turn=0; turn<q; ++turn) pt = shapes::pt(39-pt.y, pt.x);
            disc.poly.pts.push_back(pt);
        }
        picture.push_back(disc);
    }
    signDigits(picture,limit,1);
    return picture;
}

// Four samples per axis, transparent corners, one RLE32 tile.
// Четыре отсчёта по каждой оси, прозрачные углы, одна плитка RLE32.
inline Raster cameraSignBitmap(int limit, int size = SignSize) {
    const int scale = 4, side = size*scale, inner = (size-10)*scale;
    Raster mask(side,side), image(size,size);
    Picture digits;
    signDigits(digits,limit,scale,size);
    for (size_t i=0; i<digits.size(); ++i)
        mask.polygon(digits[i].poly, digits[i].colour == 3 ? 1 : 0);
    for (int y=0; y<size; ++y) for (int x=0; x<size; ++x) {
        int opaque=0, red=0, ink=0;
        for (int j=y*scale; j<(y+1)*scale; ++j) for (int i=x*scale; i<(x+1)*scale; ++i) {
            const int dx=2*i+1-side, dy=2*j+1-side, d=dx*dx+dy*dy;
            if (d>=side*side) continue;
            ++opaque;
            if (d>=inner*inner) ++red;
            else if (mask.pixels[j*side+i]) ++ink;
        }
        if (!opaque) continue;
        const unsigned alpha=(opaque*255+8)/16;
        const uint32_t colour = red ? shieldtext::blend(0xffffffffu,0xffe32636u,red*255/opaque)
                                    : shieldtext::blend(0xffffffffu,0xff202124u,ink*255/opaque);
        image.dot(x,y,(alpha<<24)|(colour&0xffffffu));
    }
    return image;
}

inline void addCameraSignBitmap(Batch& batch,int handle,int limit) {
    uint8_t id = 0;
    addShieldBitmap(batch,handle,cameraSignBitmap(limit),0,SignSize,id,SignBitmapX,0);
}
} } }
