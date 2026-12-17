// Planche de vues de la voiture sur PC (feux allumés), pour vérifier le modèle : car_preview fichier.ppm
#include "../src/core/car3d.h"
#include <stdio.h>
#include <stdlib.h>

int main(int, char** argv) {
    const int W = 1024, H = 600, CW = 512, CH = 300;
    static Color img[W * H], bg[W * H];
    for (int i = 0; i < W * H; i++) bg[i] = img[i] = rgb(14, 18, 26);
    CarRenderer r;
    size_t px = 8192;
    r.init(malloc(px * 4), nullptr, px, malloc(CarRenderer::workSize()));
    bool open = argv[2] && argv[2][0] == 'o';
    // fermée : arrière, 3/4, côté, dessus ; « open » : face, 3/4 avant, tout ouvert, dessus ouvert
    const float closed[4][3] = {{0, 12, 9}, {45, 18, 9}, {90, 8, 10}, {0, 75, 11}};
    const float opened[4][3] = {{180, 12, 9}, {215, 20, 9}, {245, 28, 11}, {330, 45, 12}};
    const float (*views)[3] = open ? opened : closed;
    CarPose pose;
    pose.pos = true;
    pose.low = open;
    Canvas c(img, W, H);
    for (int i = 0; i < 4; i++) {
        Camera cam;
        cam.yaw = views[i][0]; cam.pitch = views[i][1]; cam.dist = views[i][2];
        if (open && i >= 2) for (float& o : pose.open) o = 1;
        r.render(c, Rect((i % 2) * CW, (i / 2) * CH, CW, CH), pose, cam, bg, rgb(255, 200, 0));
    }
    FILE* f = fopen(argv[1], "wb");
    fprintf(f, "P6 %d %d 255\n", W, H);
    for (int i = 0; i < W * H; i++) {
        Color v = img[i];
        unsigned char o[3] = {(unsigned char)((v >> 11) * 255 / 31), (unsigned char)(((v >> 5) & 63) * 255 / 63), (unsigned char)((v & 31) * 255 / 31)};
        fwrite(o, 1, 3, f);
    }
    fclose(f);
}
