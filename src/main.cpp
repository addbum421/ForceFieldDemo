#include <exception>
#include <print>
#include <cstdio>

#include "runtime/ForceFieldApp.hpp"




int main()
{
    try
    {
        ffd::ForceFieldApp app;
        app.run();
    }
    catch (const std::exception& e)
    {
        std::println(stderr, "fatal: {}", e.what());
        return 1;
    }

    return 0;
}
