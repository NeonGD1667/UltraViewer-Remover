
#include <iostream>
#include <string_view>

namespace UVR
{
    constexpr std::string_view APP_NAME = "UltraViewer Remover";
    constexpr std::string_view APP_VERSION = "0.1.0";

    void initialize()
    {
        std::cout << APP_NAME << '\n';
        std::cout << "Version: " << APP_VERSION << '\n';
        std::cout << "Initializing application...\n";
    }
}

int main()
{
    UVR::initialize();

    std::cout << "Application started successfully.\n";

    return 0;
}
