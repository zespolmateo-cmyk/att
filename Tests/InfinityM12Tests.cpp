// Etap M12: Analog Recall restarts the analog machine the same way whatever it played before
// (found by the system tests of M12: the drift value of the last sub-block survived a recall).
#include <algorithm>   // GCC 15: no longer included indirectly
#include "TestFramework.h"
#include "../Source/Core/Engine/AnalogEngine.h"

#include <cmath>
#include <random>
#include <vector>

using namespace mateo::engine;

namespace
{
    void play (AnalogEngine& e, std::mt19937& g, int blocks, std::vector<double>* out)
    {
        std::uniform_real_distribution<double> u (-0.25, 0.25);
        std::vector<double> l (512), r (512);
        double* ch[2] = { l.data(), r.data() };
        for (int b = 0; b < blocks; ++b)
        {
            for (int i = 0; i < 512; ++i) { l[static_cast<size_t> (i)] = u (g); r[static_cast<size_t> (i)] = u (g); }
            e.process (ch, 2, 512);
            if (out != nullptr) out->insert (out->end(), l.begin(), l.end());
        }
    }
}

MTEST (M12_AnalogRecallIgnoresHistory)
{
    for (double drift : { 0.2, 1.0 })
    {
        EngineParams p;
        p.drift = drift;
        p.noise = 1.0;
        AnalogEngine used, fresh;
        used.prepare (48000.0, 512);
        used.setParams (p);
        fresh.prepare (48000.0, 512);
        fresh.setParams (p);
        std::mt19937 history (1);
        play (used, history, 600, nullptr);              // 6.4 s of something else before
        used.recall (42);
        fresh.recall (42);
        std::vector<double> a, b;
        std::mt19937 g1 (7), g2 (7);
        play (used, g1, 100, &a);
        play (fresh, g2, 100, &b);
        double worst = 0.0;
        for (size_t i = 0; i < a.size(); ++i) worst = std::max (worst, std::abs (a[i] - b[i]));
        mtest::report ("Analog Recall after 6.4 s of other audio, drift " + std::to_string (drift) + ": largest difference to a new engine", worst);
        CHECK (worst == 0.0);
    }
}
