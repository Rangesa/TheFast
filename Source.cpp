#include "cheatfile/application.hpp"

#include <utility>

int main(int argc, char** argv)
{
    Application app(parseApplicationConfig(argc, argv));
    return app.run();
}
