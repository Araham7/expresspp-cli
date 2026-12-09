# expresspp CLI 📦: C++ ke liye npm

`expresspp` command se C++ (Express++ / Drogon) projects bilkul Node jaise bante aur chalte hain:

```bash
expresspp init my-app          # npx create-express-app my-app
cd my-app
expresspp add axiospp nevla    # npm install axios mongoose
expresspp dev                  # npm run dev (nodemon)
```

Packages tumhare GitHub (`Araham7/...`) ke **version tags** se aate hain, ek baar build hote hain, aur har project me exact versions `expresspp-lock.json` me lock rehte hain.

## Contents
- [Install](#install)
- [npm → expresspp](#npm--expresspp)
- [Naya project](#naya-project)
- [Packages add / remove / update](#packages)
- [expresspp.json aur expresspp-lock.json](#files)
- [CMake se kaise judta hai](#cmake)
- [Cache (store)](#cache)
- [doctor / setup](#doctor--setup)
- [Version ranges](#version-ranges)
- [Settings (env)](#settings)
- [Packages ki list](#packages-ki-list)

## Install

Ek line (git, cmake, g++ chahiye):
```bash
curl -fsSL https://raw.githubusercontent.com/Araham7/expresspp-cli/main/install.sh | bash
```
Ye `~/.local/bin/expresspp` daal deta hai. Ya haath se:
```bash
git clone https://github.com/Araham7/expresspp-cli.git && cd expresspp-cli
cmake -S . -B build && cmake --build build -j && sudo cmake --install build
```

Phir system libraries ek baar (Ubuntu / Debian):
```bash
expresspp doctor        # kya missing hai
expresspp setup         # sudo apt-get install ... (missing wale)
```

## npm → expresspp

| npm | expresspp |
|---|---|
| `npm init` / `npx create-...` | `expresspp init my-app` (`--template minimal` ya `starter`) |
| `npm install` | `expresspp install` (ya `expresspp i`) |
| `npm ci` | `expresspp ci` |
| `npm install axios` | `expresspp add axiospp` (ya `expresspp install axiospp`) |
| `npm install -D nodemon` | `expresspp add -D nodemonpp` |
| `npm uninstall axios` | `expresspp remove axiospp` |
| `npm update` | `expresspp update` |
| `npm outdated` | `expresspp outdated` |
| `npm ls` | `expresspp list` |
| `npm run build` / `npm start` / `npm test` | `expresspp build` / `start` / `test` (ya `expresspp run <script>`) |
| `npm run dev` | `expresspp dev` |
| `npm search` / `npm view axios` | `expresspp search` / `expresspp info axiospp` |
| `package.json` / `package-lock.json` | `expresspp.json` / `expresspp-lock.json` |
| `node_modules/` | `.expresspp/` (project me) + `~/.cache/expresspp/store` (sab projects ka) |

Galti se npm wala naam likha? `expresspp add express` bolega: *"The C++ version of express is 'expresspp'"*.

## Naya project

```bash
expresspp init my-app                       # chhota: Express++ hello world + nodemonpp
expresspp init shop --template starter      # poora backend (auth, posts, socket.io, queue, mail, Telegram)
expresspp init . --no-install               # isi folder me, packages baad me
```

`minimal` me ye banta hai:
```
my-app/
├── expresspp.json        # package.json
├── expresspp-lock.json   # package-lock.json (commit karo)
├── CMakeLists.txt        # .expresspp/deps.cmake include + `expresspp_deps` link
├── src/main.cc           # routes, fast route
├── .env  .env.example  .gitignore  README.md
└── .expresspp/           # node_modules jaisa (git me nahi jaata)
```

## Packages

```bash
expresspp add axiospp                 # newest version, "^0.2.2" likha jaata hai
expresspp add nevla@^0.5.0            # apni range
expresspp add "expresspp@~0.4.0"      # sirf 0.4.x
expresspp add -D nodemonpp            # devDependencies (tools apne aap dev me jaate hain)
expresspp remove axiospp
expresspp update                      # range ke andar sabse naya, lock file update
expresspp update axiospp              # sirf ek
expresspp outdated                    # Current / Wanted / Latest
expresspp list                        # tree
```

`add` fail ho jaaye (jaise koi version range match nahi karti) to `expresspp.json` waise ka waisa rehta hai.

Dependencies apne aap aati hain: `cpp-telegram-bot-api` laoge to `axiospp` bhi aa jayega. `nevla` laoge to MongoDB C++ driver system par dekha jaata hai, na mile to source se build hota hai.

## Files

**`expresspp.json`** (tum likhte ho):
```json
{
  "name": "my-app",
  "version": "0.1.0",
  "scripts": { "build": "...", "start": "./build/server", "dev": "nodemonpp" },
  "dependencies": { "expresspp": "^0.5.0", "nevla": "^0.5.0" },
  "devDependencies": { "nodemonpp": "^0.1.1" }
}
```

**`expresspp-lock.json`** (CLI likhta hai, **commit karo**): har package ka exact version aur **git commit**:
```json
"expresspp": {
  "version": "0.5.0",
  "resolved": "https://github.com/Araham7/expresspp.git#v0.5.0",
  "commit": "2a53cd2…"
}
```
- `expresspp install`: lock wale versions rakhta hai (agar range me fit hon), naye packages resolve karta hai, lock update karta hai.
- `expresspp ci`: **sirf** lock se, kuch nahi badalta. Lock purana ho to error deta hai. CI / server ke liye yahi chalao.
- Kisi ne GitHub par tag hata ke dusre commit par laga diya ho, to install ruk jaata hai (commit match nahi hota). Ye safety hai.

## CMake

`expresspp install` ek file banata hai: `.expresspp/deps.cmake`. Isme saare packages ke `find_package` hote hain, aur ek target `expresspp_deps` hota hai jo sab packages ko link kar deta hai:

```cmake
project(my_app CXX)
include(${CMAKE_SOURCE_DIR}/.expresspp/deps.cmake OPTIONAL)   # CLI ise khud jod deta hai
...
target_link_libraries(server PRIVATE expresspp_deps)        # ek line, sab packages
```

Purane projects (jaise starter) ke `find_package(expresspp CONFIG REQUIRED)` bhi waise hi chalte rehte hain: deps.cmake store wale versions ko CMake ke search path me sabse aage rakh deta hai.

## Cache

Har package version ek hi baar build hota hai, `~/.cache/expresspp/store/<naam>@<version>` me (dependencies ke versions bhi naam me hote hain). Dusre project me wahi version → **cached**, koi build nahi.

```bash
expresspp cache ls       # kya kya built hai
expresspp cache path
expresspp cache clean    # sab hatao (projects me phir expresspp install)
```

Build logs: `~/.cache/expresspp/logs/`. Build fail ho to log ki aakhri lines dikhti hain.

## doctor / setup

```
$ expresspp doctor
  ✔ C++20 compiler (g++)  g++ 13.3.0
  ✔ cmake  3.28
  ✔ Drogon
  ✘ libsodium  argon2 (express::hash)
  ...
Fix (Ubuntu / Debian):  expresspp setup
```
`expresspp setup` missing libraries `apt-get` se install karta hai (pehle command dikhata hai aur poochta hai; `--yes` se bina pooche). Project ke andar doctor ye bhi check karta hai ki lock file `expresspp.json` se match karti hai.

## Version ranges

npm wale hi rules:

| Range | Matlab |
|---|---|
| `^1.2.3` | `>=1.2.3 <2.0.0` |
| `^0.4.2` | `>=0.4.2 <0.5.0` (0.x me minor badalna = breaking) |
| `~1.2.3` | `>=1.2.3 <1.3.0` |
| `1.2.3` | sirf yahi |
| `>=1.2.0 <1.5.0` | dono shart |
| `^1.0.0 \|\| ^2.0.0` | koi bhi ek |
| `1.x`, `0.4.x` | us major / minor ka koi bhi |
| `*`, `latest` | sabse naya |

Pre-release (`1.1.0-beta`) tabhi milta hai jab range me khud pre-release likha ho.

## Settings

| Env | Kaam |
|---|---|
| `EXPRESSPP_HOME` | cache / store ka folder (default `~/.cache/expresspp`) |
| `EXPRESSPP_GITHUB` | packages kis GitHub account ke (default `Araham7`) |
| `EXPRESSPP_GIT_BASE` | koi aur git server / mirror (`https://gitlab.com/me`, `file:///srv/git`) |
| `EXPRESSPP_JOBS` / `-j N` | build me kitne parallel jobs |
| `EXPRESSPP_NO_SYSTEM=1` | system wale MongoDB driver ko ignore karke source se build |
| `EXPRESSPP_REGISTRY` | apni registry file (default `~/.config/expresspp/registry.json`) |
| `NO_COLOR=1` | bina rang ka output |

Apna package jodna: `~/.config/expresspp/registry.json`:
```json
{ "mylib": { "repo": "https://github.com/me/mylib.git", "cmakePackage": "mylib", "targets": ["mylib::mylib"] } }
```
Repo me `vX.Y.Z` tags hone chahiye aur `cmake --install` hona chahiye.

## Packages ki list

```
$ expresspp search
axiospp                 (npm: axios) axios-style HTTP client
bullmqpp                (npm: bullmq) BullMQ-style Redis job queue
cpp-telegram-bot-api    (npm: node-telegram-bot-api) Telegram Bot API
expresspp               (npm: express) Express.js for C++20 on Drogon
nevla                   (npm: mongoose) Mongoose-style MongoDB ODM
nodemailerpp            (npm: nodemailer) Nodemailer-style email
nodemonpp               (npm: nodemon) Rebuild + restart on every save
socketiopp              (npm: socket.io) Socket.IO v5 server
```

## Kaise test hua

- **Unit tests** (`ctest`): semver ranges (^, ~, x, ||, pre-release) aur JSON (unicode, key order, round trip).
- **Asli GitHub se:** `expresspp add expresspp cpp-telegram-bot-api` ne `Araham7/*` se clone, build aur lock kiya, aur app build hoke chal gaya.
- **Mirror ke saath:**
  - `init` (minimal): install, build, `dev`. Hot reload me file badli to naya jawab aaya.
  - `init --template starter`: 9 packages, nevla + MongoDB driver ke saath. Starter ke 24 tests pass.
  - `add` / `remove` / `update` / `outdated` / `list` / `ci` (offline, cache se) / lock mismatch error / galat naam / galat range sab check kiye.

**Limits (abhi):** sirf Linux. Ek waqt me ek hi `expresspp install` chalao (store pe locking nahi hai). Packages ki registry CLI ke andar hai, naya package aaye to CLI update karna padega (ya `registry.json`).
