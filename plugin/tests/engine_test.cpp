// Offline test: runs a mono float32 raw file through the engine.
// usage: engine_test in.f32 out.f32 amount [shape tone gate lowcut]
#include "../Source/SmplLvlDSP.h"
#include <cstdio>
#include <cstdlib>
#include <vector>

int main (int argc, char** argv)
{
    if (argc < 4) { std::fprintf (stderr, "usage: %s in.f32 out.f32 amount [shape tone gate lowcut]\n", argv[0]); return 1; }
    FILE* f = std::fopen (argv[1], "rb");
    if (! f) return 1;
    std::vector<float> x;
    float buf[4096];
    size_t r;
    while ((r = std::fread (buf, 4, 4096, f)) > 0) x.insert (x.end(), buf, buf + r);
    std::fclose (f);

    smpl::Params p;
    p.amount = (float) std::atof (argv[3]);
    p.gateDb = -43;
    if (argc > 4) p.shape = (float) std::atof (argv[4]);
    if (argc > 5) p.tone = std::atoi (argv[5]);
    if (argc > 6) p.gateDb = (float) std::atof (argv[6]);
    if (argc > 7) p.lowCutHz = (float) std::atof (argv[7]);

    smpl::Engine e;
    e.prepare (48000);
    std::fprintf (stderr, "cal %.2f\n", e.calibration());
    for (size_t i = 0; i < x.size(); i += 480)   // odd block size on purpose
    {
        float* ch[1] = { x.data() + i };
        e.process (ch, 1, (int) std::min<size_t> (480, x.size() - i), p);
    }
    FILE* o = std::fopen (argv[2], "wb");
    std::fwrite (x.data(), 4, x.size(), o);
    std::fclose (o);
}
