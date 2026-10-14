// Render the GUI offline (default sound) and write a PPM for comparison with the original
#include "../src/gui/Gui.h"
#include <cstdio>
#include <cstdlib>
struct NullHost : probe::gui::HostIface {
    void editParam(int, bool) override {}
    void setParam(int i, int v) override { printf("setParam %d %d\n", i, v); }
    void sendMidi(uint8_t, uint8_t, uint8_t) override {}
    void command(int c) override { printf("command %d\n", c); }
    void setMwaBlock(int, const int32_t*) override {}
    void setSoundName(const std::string&) override {}
};
int main(int argc, char** argv) {
    NullHost h;
    probe::gui::Gui g(&h);
    if (argc > 2) g.setBackground(argv[2]);
    g.setSoundName("Untitled");
    const probe::gui::Image& im = g.render();
    FILE* f = fopen(argc > 1 ? argv[1] : "gui.ppm", "wb");
    fprintf(f, "P6\n%d %d\n255\n", im.w, im.h);
    for (uint32_t p : im.px) { unsigned char c[3] = {(unsigned char)(p >> 16), (unsigned char)(p >> 8), (unsigned char)p}; fwrite(c, 1, 3, f); }
    fclose(f);
    return 0;
}
