// PROBE plugin - embedded factory data
#pragma once
#include <cstddef>
namespace probe {
struct FactoryItem { const char* name; const unsigned char* data; size_t size; };
int factorySoundCount();
const FactoryItem& factorySound(int i);
int factoryMorphCount();
const FactoryItem& factoryMorph(int i);
}
