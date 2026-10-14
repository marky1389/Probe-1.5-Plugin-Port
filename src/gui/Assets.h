// PROBE GUI - embedded bitmaps (PNG)
#pragma once
#include <cstddef>
namespace probe { namespace gui {
struct BitmapAsset { int id; const unsigned char* data; size_t size; };
struct BackgroundAsset { const char* name; const unsigned char* data; size_t size; };
int bitmapAssetCount();
const BitmapAsset& bitmapAsset(int i);
int backgroundAssetCount();
const BackgroundAsset& backgroundAsset(int i);
}}
