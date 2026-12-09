#pragma once
// Files of `expresspp init --template minimal`. {{name}} is replaced with the project name.
namespace cli::templates {

inline const char *manifest = R"JSON({
  "name": "{{name}}",
  "version": "0.1.0",
  "description": "",
  "main": "src/main.cc",
  "scripts": {
    "configure": "cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug",
    "build": "cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug && cmake --build build -j",
    "start": "./build/server",
    "test": "cmake --build build -j && ctest --test-dir build --output-on-failure",
    "release": "cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release && cmake --build build-release -j"
  },
  "dependencies": {},
  "devDependencies": {},
  "nodemonpp": {
    "watch": ["src", "CMakeLists.txt", ".env"],
    "ext": ["cc", "hpp", "h", "txt", "env"],
    "exec": "./build/server"
  }
}
)JSON";

inline const char *cmake = R"CMAKE(cmake_minimum_required(VERSION 3.16)
project({{cname}} VERSION 0.1.0 LANGUAGES CXX)
include(${CMAKE_SOURCE_DIR}/.expresspp/deps.cmake OPTIONAL)  # packages from `expresspp install`

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Debug)
endif()

if(NOT TARGET expresspp_deps)
  message(FATAL_ERROR "Packages are not installed yet. Run:  expresspp install")
endif()

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS src/*.cc)
add_executable(server ${SOURCES})
target_link_libraries(server PRIVATE expresspp_deps)   # every package from expresspp.json
)CMAKE";

inline const char *mainCc = R"CPP(// {{name}}: Express++ server.   expresspp dev  (rebuild + restart on save)
#include <express/express.hpp>

int main() {
    express::env::load();  // .env
    int port = static_cast<int>(express::env::getInt("PORT", 3000));

    express::App app;
    app.use(express::logger("dev"));
    app.use(express::cors());
    app.use(express::json());

    app.get("/", [](express::Req, express::Res res) {
        res.json(express::obj("message", "Hello from {{name}} 👋"));
    });

    app.get("/users/:id", [](express::Req req, express::Res res) {
        res.json(express::obj("id", req.param("id")));
    });

    // a fast route: no middleware, about pure-Drogon speed
    app.fastGet("/health", [](express::FastReq, express::FastRes res) { res.type("text").send("ok"); });

    app.listen(port, "0.0.0.0", [port] { std::printf("🚀 http://localhost:%d\n", port); });
}
)CPP";

inline const char *env = R"(PORT=3000
NODE_ENV=development
)";

inline const char *gitignore = R"(build*/
.expresspp/
.cache/
compile_commands.json
.env
)";

inline const char *readme = R"(# {{name}}

```bash
expresspp install     # packages from expresspp.json (versions locked in expresspp-lock.json)
expresspp dev         # build + run, rebuild/restart on every save
expresspp build && expresspp start
expresspp add axiospp nodemailerpp   # more packages
```
)";

}  // namespace cli::templates
